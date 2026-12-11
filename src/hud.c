/* hud.c - everything drawn from 8x8 tiles: the HUDs, text screens and title.
 *
 * The Mega Drive edition built its HUD and text screens from VDP tiles on two
 * planes.  Here the same tiles (converted to 8bpp, tools/build_assets.py) are
 * kept in a 40 x 28 cell map; a cell is redrawn into the back framebuffer only
 * when it changed since that buffer last showed it (one dirty bit per
 * framebuffer), so a steady HUD costs nothing. */
#include "hud.h"
#include "render.h"

#define COLS 40
#define ROWS 28

/* cell codes */
#define C_FONT   1          /* +0..63 white ASCII 32..95, +64.. yellow */
#define C_BIG    129        /* +0..25 big digits */
#define C_RADAR  160        /* +p*16+i */
#define C_FACE   224        /* +p*12+i */

static u16 cmap[ROWS][COLS];
static u8 dirty[ROWS][COLS];
static u8 layout;
static u8 radar_buf[MAXPL][16 * 64];
static u8 cur_face[MAXPL];

u8 hud_backbuf;             /* which framebuffer is being drawn (0/1) */

/* ------------------------------------------------------------ tile primitives */
void hud_tile(s16 x, s16 y, const u8 *t, u8 opaque)
{
    int yy, xx;
    if (x < 0 || y < 0 || x > SCREEN_W - 8 || y > SCREEN_H - 8) return;
    for (yy = 0; yy < 8; yy++) {
        u8 *d = fb_base + (y + yy) * SCREEN_W + x;
        if (opaque) {
            for (xx = 0; xx < 8; xx++) d[xx] = t[xx];
        } else {
            for (xx = 0; xx < 8; xx++) if (t[xx]) d[xx] = t[xx];
        }
        t += 8;
    }
}

static int is_view_cell(int tx, int ty)
{
    if (layout == LAYOUT_GAME1) return ty < 16 && tx >= 1 && tx <= 38;   /* one 304-px view */
    if (tx == 19 || tx == 20) return 0;
    switch (layout) {
    case LAYOUT_GAME2: return ty < 16;
    case LAYOUT_GAME4: return (ty < 11) || (ty >= 14 && ty < 25);
    case LAYOUT_GAME3: return ((ty < 11) || (ty >= 14 && ty < 25)) && !(tx >= 21 && ty >= 14);
    default: return 0;
    }
}

static const u8 *panel(int i) { return panel_tiles + i * 64; }

static const u8 *bg_tile(int tx, int ty, u8 *tmp)
{
    switch (layout) {
    case LAYOUT_TITLE: {
        int y;
        const u8 *s = title_img + ty * 8 * SCREEN_W + tx * 8;
        for (y = 0; y < 8; y++) {
            int x;
            for (x = 0; x < 8; x++) tmp[y * 8 + x] = s[y * SCREEN_W + x];
        }
        return tmp;
    }
    case LAYOUT_TEXT:
        if (ty == 0) return panel(2);
        if (ty == 27) return panel(3);
        if (tx == 0 || tx == 39) return panel(6 + (tx == 39));
        return panel((tx + ty) & 1);
    case LAYOUT_GAME1:
        if (ty < 16) return panel(6 + (tx == 39));
        /* the HUD below is the two-player one */
        __attribute__((fallthrough));
    case LAYOUT_GAME2:
        if (tx == 19 || tx == 20) return panel(6 + (tx - 19));
        if (ty == 16) return panel(2);
        if (ty == 27) return panel(3);
        return panel((tx + ty) & 1);
    default:   /* 3 or 4 players: quadrants */
        if (tx == 19 || tx == 20) return panel(6 + (tx - 19));
        return panel((tx + ty) & 1);
    }
}

static const u8 *code_tile(u16 c)
{
    if (c >= C_FACE) {
        int p = (c - C_FACE) / 12, i = (c - C_FACE) % 12;
        return face_tiles[pl[p].skin] + (cur_face[p] * 12 + i) * 64;
    }
    if (c >= C_RADAR) return radar_buf[(c - C_RADAR) >> 4] + ((c - C_RADAR) & 15) * 64;
    if (c >= C_BIG) return bigdig_tiles + (c - C_BIG) * 64;
    return font_tiles + (c - C_FONT) * 64;
}

static void draw_cell(int tx, int ty)
{
    u8 tmp[64], comp[64];
    const u8 *bg = bg_tile(tx, ty, tmp);
    u16 c = cmap[ty][tx];
    int i, y;
    for (i = 0; i < 64; i++) comp[i] = bg[i];
    if (c) {
        const u8 *o = code_tile(c);
        for (i = 0; i < 64; i++) if (o[i]) comp[i] = o[i];
    }
    for (y = 0; y < 8; y++) {
        u16 *d = (u16 *)(fb_base + (ty * 8 + y) * SCREEN_W + tx * 8);
        const u8 *s = comp + y * 8;
        d[0] = (u16)(s[0] << 8 | s[1]);
        d[1] = (u16)(s[2] << 8 | s[3]);
        d[2] = (u16)(s[4] << 8 | s[5]);
        d[3] = (u16)(s[6] << 8 | s[7]);
    }
}

static void set_cell(int tx, int ty, u16 c)
{
    if ((unsigned)tx >= COLS || (unsigned)ty >= ROWS) return;
    if (cmap[ty][tx] != c) {
        cmap[ty][tx] = c;
        dirty[ty][tx] = 3;
    }
}

void hud_touch(int tx, int ty)
{
    if ((unsigned)tx < COLS && (unsigned)ty < ROWS) dirty[ty][tx] = 3;
}

void hud_touch_rect(s16 x, s16 y, s16 w, s16 h)
{
    int tx, ty;
    for (ty = y >> 3; ty <= (y + h - 1) >> 3; ty++)
        for (tx = x >> 3; tx <= (x + w - 1) >> 3; tx++)
            hud_touch(tx, ty);
}

void hud_flush(void)
{
    u8 bit = 1 << hud_backbuf;
    int tx, ty;
    for (ty = 0; ty < ROWS; ty++)
        for (tx = 0; tx < COLS; tx++)
            if (dirty[ty][tx] & bit) {
                dirty[ty][tx] &= ~bit;
                if (!is_view_cell(tx, ty)) draw_cell(tx, ty);
            }
}

void hud_layout(u8 l)
{
    int tx, ty;
    layout = l;
    for (ty = 0; ty < ROWS; ty++)
        for (tx = 0; tx < COLS; tx++) {
            cmap[ty][tx] = 0;
            dirty[ty][tx] = 3;
        }
}

/* ------------------------------------------------------------ text */
void text_at(int x, int y, const char *s, u8 yellow)
{
    while (*s && x < COLS) {
        u8 c = (u8)*s++;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 32 || c > 95) c = 32;
        set_cell(x++, y, c == ' ' ? 0 : (u16)(C_FONT + (yellow ? 64 : 0) + c - 32));
    }
}

void text_pad(int x, int y, const char *s, int w, u8 yellow)
{
    char buf[42];
    int i = 0;
    while (s[i] && i < w && i < 41) { buf[i] = s[i]; i++; }
    while (i < w && i < 41) buf[i++] = ' ';
    buf[i] = 0;
    text_at(x, y, buf, yellow);
}

void text_center(int y, const char *s, u8 yellow)
{
    int n = 0;
    while (s[n]) n++;
    text_at((COLS - n) >> 1, y, s, yellow);
}

void num_str(char *buf, int v, int digits, int blank)
{
    int i = digits, neg = v < 0;
    if (neg) v = -v;
    buf[digits] = 0;
    while (i) {
        i--;
        if (blank && v == 0 && i != digits - 1) buf[i] = ' ';
        else buf[i] = (char)('0' + v % 10);
        v /= 10;
    }
    if (neg) buf[0] = '-';
}

/* big digits: glyphs 0-9, 10 '%', 11 '-', 12 blank; 2 tiles high */
static void big_glyph(int x, int y, int g)
{
    set_cell(x, y, (u16)(C_BIG + g * 2));
    set_cell(x, y + 1, (u16)(C_BIG + g * 2 + 1));
}

static void big_num(int x, int y, int v, int digits, int pct)
{
    char buf[6];
    int i;
    num_str(buf, v, digits, 1);
    for (i = 0; i < digits; i++) big_glyph(x + i, y, buf[i] == ' ' ? 12 : buf[i] == '-' ? 11 : buf[i] - '0');
    if (pct) big_glyph(x + digits, y, 10);
}

/* ------------------------------------------------------------ the game HUDs */
static s8 dot_x[MAXPL][MAXPL], dot_y[MAXPL][MAXPL];
static u8 radar_turn;

static u8 face_of(const Player *P)
{
    if (P->dead) return 7;
    if (P->ouch) return 5;
    if (P->grin) return 6;
    if (P->health > 80) return 0;
    if (P->health > 60) return 1;
    if (P->health > 40) return 2;
    if (P->health > 20) return 3;
    return 4;
}

static void msg_text(u8 p, char *out, int w)
{
    const Player *P = &pl[p];
    const char *s = "";
    char tmp[24];
    int i = 0;
    switch (P->msg) {
    case MSG_FRAGGED:   s = "FRAGGED P?!"; break;
    case MSG_FRAGGEDBY: s = "FRAGGED BY P?"; break;
    case MSG_SUICIDE:   s = "SUICIDE!"; break;
    case MSG_RESPAWN:   s = "RESPAWNED"; break;
    case MSG_POWER:     s = "BERSERK!"; break;
    case MSG_SUDDEN:    s = "SUDDEN DEATH!"; break;
    case MSG_GOT: {
        const char *wn = weapon_names[P->msg_arg < NWEAPONS ? P->msg_arg : 0];
        int j = 0;
        tmp[0] = 'G'; tmp[1] = 'O'; tmp[2] = 'T'; tmp[3] = ' ';
        while (wn[j] && j < 12) { tmp[4 + j] = wn[j]; j++; }
        tmp[4 + j] = 0;
        s = tmp;
        break;
    }
    }
    if (P->dead > 45 && P->msg == MSG_NONE) s = P->cpu ? "" : "PRESS B";
    while (s[i] && i < w) {
        out[i] = s[i] == '?' ? (char)('1' + P->msg_arg) : s[i];
        i++;
    }
    out[i] = 0;
}

static void radar(u8 p, int tx, int ty)
{
    const Player *P = &pl[p];
    u8 q, changed = 0;
    s8 nx[MAXPL], ny[MAXPL];
    for (q = 0; q < nplayers; q++) {
        const Player *O = &pl[q];
        nx[q] = ny[q] = -1;
        if (q == p) { nx[q] = 15; ny[q] = 15; }
        else if (!O->dead) {
            s16 dep, lat;
            project(P->a, O->x - P->x, O->y - P->y, &dep, &lat);
            dep >>= 7; lat >>= 7;
            if (lat > 13) lat = 13;
            if (lat < -13) lat = -13;
            if (dep > 13) dep = 13;
            if (dep < -13) dep = -13;
            nx[q] = (s8)(15 + lat); ny[q] = (s8)(15 - dep);
        }
        if (nx[q] != dot_x[p][q] || ny[q] != dot_y[p][q]) changed = 1;
        dot_x[p][q] = nx[q]; dot_y[p][q] = ny[q];
    }
    if (!changed) return;
    {
        int i;
        for (i = 0; i < 16 * 64; i++) radar_buf[p][i] = radar_tiles[i];
    }
    for (q = 0; q < nplayers; q++) {
        int xx, yy;
        u8 col = q == p ? 4 : skin_color[pl[q].skin];
        if (nx[q] < 0) continue;
        for (yy = ny[q]; yy < ny[q] + 2; yy++)
            for (xx = nx[q]; xx < nx[q] + 2; xx++)
                radar_buf[p][((yy >> 3) * 4 + (xx >> 3)) * 64 + (yy & 7) * 8 + (xx & 7)] = col;
    }
    {
        int x, y;
        for (y = 0; y < 4; y++)
            for (x = 0; x < 4; x++) {
                set_cell(tx + x, ty + y, (u16)(C_RADAR + p * 16 + y * 4 + x));
                hud_touch(tx + x, ty + y);
            }
    }
}

static void hud2_static(u8 p)
{
    int c = p * 21, x, y;
    text_at(c + 1, 17, p ? "P2" : "P1", 1);
    text_pad(c + 4, 17, skin_names[pl[p].skin], 8, 0);
    text_at(c + 13, 17, "FR", 1);
    text_at(c + 5, 20, "HLTH", 1);
    text_at(c + 10, 20, "ARMR", 1);
    text_at(c + 15, 20, "AMMO", 1);
    text_at(c + 1, 25, "ARMS", 1);
    for (y = 0; y < 4; y++)
        for (x = 0; x < 3; x++)
            set_cell(c + 1 + x, 18 + y, (u16)(C_FACE + p * 12 + y * 3 + x));
}

static void hud4_static(u8 p)
{
    int qx = (p & 1) * 21, qy = (p >> 1) * 14 + 11;
    char lab[4] = { 'P', (char)('1' + p), 0, 0 };
    text_at(qx, qy, lab, 1);
    text_pad(qx + 3, qy, skin_names[pl[p].skin], 8, 0);
    text_at(qx + 12, qy, "FR", 1);
    text_at(qx, qy + 1, "HP", 1);
    text_at(qx + 6, qy + 1, "AR", 1);
    text_at(qx + 12, qy + 1, "AM", 1);
}

void hud_game_begin(void)
{
    u8 p, q;
    hud_layout(vmode ? LAYOUT_GAME1 : nplayers == 2 ? LAYOUT_GAME2 : nplayers == 3 ? LAYOUT_GAME3 : LAYOUT_GAME4);
    for (p = 0; p < MAXPL; p++) {
        cur_face[p] = 0xFF;
        for (q = 0; q < MAXPL; q++) dot_x[p][q] = dot_y[p][q] = -2;
    }
    for (p = 0; p < nplayers; p++) {
        if (nplayers == 2) hud2_static(p);
        else hud4_static(p);
    }
    if (nplayers == 3) {
        text_at(24, 15, "SCORES", 1);
    }
}

static void weapon_cells(u8 p, int x, int y, int big)
{
    const Player *P = &pl[p];
    if (big) {
        if (P->weapon == W_PISTOL) { big_glyph(x, y, 11); big_glyph(x + 1, y, 11); big_glyph(x + 2, y, 11); }
        else big_num(x, y, P->ammo[P->weapon], 3, 0);
    } else {
        char b[4];
        if (P->weapon == W_PISTOL) text_at(x, y, "---", 0);
        else { num_str(b, P->ammo[P->weapon], 3, 1); text_at(x, y, b, 0); }
    }
}

static void arms(u8 p, int c)
{
    static const char keys[] = "1234567890B";
    const Player *P = &pl[p];
    u8 w;
    for (w = 0; w < NWEAPONS; w++) {
        u8 ch = (u8)keys[w];
        if (!(P->owned & (1 << w))) set_cell(c + w, 26, (u16)(C_FONT + '.' - 32));
        else set_cell(c + w, 26, (u16)(C_FONT + (w == P->weapon ? 64 : 0) + ch - 32));
    }
}

static void clock_text(char *buf);

/* immediate mode: everything is rewritten every frame; set_cell only marks
   the cells whose contents really changed */
static void hud_player(u8 p)
{
    const Player *P = &pl[p];
    u8 face = face_of(P);
    char buf[24];
    int four = nplayers > 2;
    int c = p * 21, qx = (p & 1) * 21, qy = (p >> 1) * 14 + 11;
    if (four) {
        num_str(buf, P->health, 3, 1); text_at(qx + 2, qy + 1, buf, 0);
        num_str(buf, P->armor, 3, 1); text_at(qx + 8, qy + 1, buf, 0);
        weapon_cells(p, qx + 14, qy + 1, 0);
        num_str(buf, P->frags, 3, 1); text_at(qx + 15, qy, buf, 0);
        msg_text(p, buf, 19);
        if (buf[0]) text_pad(qx, qy + 2, buf, 19, 1);
        else if (shield[p]) text_pad(qx, qy + 2, "SHIELD", 19, 0);
        else if (P->power) {
            char b2[20] = "BERSERK ";
            num_str(b2 + 8, P->power / 60, 2, 0);
            text_pad(qx, qy + 2, b2, 19, 0);
        } else {
            text_pad(qx, qy + 2, weapon_names[P->weapon], 19, 0);
            if (time_limit) {
                char t[12];
                clock_text(t);
                text_at(qx + 14, qy + 2, t + 5, 0);
            }
        }
        return;
    }
    big_num(c + 5, 18, P->health, 3, 1);
    big_num(c + 10, 18, P->armor, 3, 1);
    weapon_cells(p, c + 15, 18, 1);
    text_pad(c + 5, 21, weapon_names[P->weapon], 10, 0);
    arms(p, c + 1);
    num_str(buf, P->frags, 3, 1);
    text_at(c + 16, 17, buf, 0);
    msg_text(p, buf, 13);
    text_pad(c + 1, 22, buf, 13, 1);
    if (shield[p]) text_pad(c + 1, 23, "SHIELD", 13, 0);
    else if (P->power) {
        char b2[16] = "BERSERK  ";
        num_str(b2 + 8, P->power / 60, 2, 0);
        text_pad(c + 1, 23, b2, 13, 0);
    } else text_pad(c + 1, 23, "", 13, 0);
    if (time_limit) {
        clock_text(buf);
        text_at(c + 1, 24, buf, 0);
    }
    if (cur_face[p] != face) {
        int x, y;
        cur_face[p] = face;
        for (y = 0; y < 4; y++)
            for (x = 0; x < 3; x++) hud_touch(c + 1 + x, 18 + y);
    }
}

static void clock_text(char *buf)
{
    u16 sec = (time_left + 59) / 60;
    buf[0] = 'T'; buf[1] = 'I'; buf[2] = 'M'; buf[3] = 'E'; buf[4] = ' ';
    buf[5] = (char)('0' + sec / 600); buf[6] = (char)('0' + (sec / 60) % 10); buf[7] = ':';
    buf[8] = (char)('0' + (sec % 60) / 10); buf[9] = (char)('0' + sec % 10); buf[10] = 0;
}

static void scoreboard(void)
{
    /* 3 players: the bottom-right quadrant lists the scores */
    u8 p;
    char buf[24];
    for (p = 0; p < nplayers; p++) {
        int i = 0, j;
        buf[i++] = 'P'; buf[i++] = (char)('1' + p); buf[i++] = ' ';
        for (j = 0; skin_names[pl[p].skin][j] && j < 8; j++) buf[i++] = skin_names[pl[p].skin][j];
        while (i < 13) buf[i++] = ' ';
        num_str(buf + i, pl[p].frags, 3, 1);
        text_at(23, 17 + p * 2, buf, game_result == p + 1);
    }
    text_pad(23, 24, level_names[level], 16, 0);
}

void hud_game_update(void)
{
    u8 p;
    for (p = 0; p < nplayers; p++) hud_player(p);
    if (nplayers == 2) {
        radar_turn ^= 1;
        radar(radar_turn, radar_turn * 21 + 15, 22);
    }
    if (nplayers == 3) {
        scoreboard();
        if (time_limit) {
            char buf[12];
            clock_text(buf);
            text_at(23, 26, buf, 0);
        }
    }
    hud_flush();
}

void hud_pause(u8 on)
{
    if (nplayers == 2) text_at(17, 16, on ? "PAUSED" : "      ", 1);
    else text_at(17, 12, on ? "PAUSED" : "      ", 1);
    if (!on && nplayers > 2) {
        /* the banner covered parts of two HUD rows: rebuild them */
        u8 p;
        for (p = 0; p < nplayers; p++) hud4_static(p);
    }
}
