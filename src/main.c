/* Star Frag 3D - Sega 32X edition.  A split-screen deathmatch for two to
 * four players (four with a Sega Team Player or an EA 4-Way Play).
 *
 * main.c: title, match setup, the frame loop, pause and results (the flow of
 * the Mega Drive edition's main.c). */
#include "game.h"
#include "render.h"
#include "hud.h"
#include "hw.h"
#include "sound.h"

/* Test beacon: the PicoDrive harness finds it through the link map. */
typedef struct {
    u32 magic;              /* 'SF3D' */
    u16 frame, state;
    u16 nplayers, input;
    u16 level, result;
    s16 health[MAXPL], frags[MAXPL];
    u16 px[MAXPL], py[MAXPL];
    u16 frames_drawn, ticks;
    u16 snd_started, pad;
} Beacon;
Beacon g_beacon = { 0x53463344u, 0, 0, 0, 0, 0, 0, {0}, {0}, {0}, {0}, 0, 0, 0, 0 };

enum { ST_TITLE, ST_MENU, ST_PLAY, ST_RESULTS, ST_PAUSED };
static u8 game_state;
static u16 frame_no, frames_drawn;

static u8 opt_skin[MAXPL] = { 0, 3, 6, 9 };
static u8 opt_cpu[MAXPL] = { 0, 1, 1, 1 };
static u8 opt_players = 2;
static u8 time_idx, lim_idx = 1;
static const u8 limits[] = { 5, 10, 15, 20, 30 };
static const u8 time_mins[] = { 0, 3, 5, 10 };
/* one Brutal Doom track per arena (D_DM08 doubles as the title theme) */
static const u8 arena_song[NARENAS] = { MUS_DM05, MUS_DM06, MUS_DM07, MUS_TITLE, MUS_DM10,
                                        MUS_DM06, MUS_DM05, MUS_DM10, MUS_TITLE, MUS_DM07 };

static void beacon(void)
{
    int p;
    g_beacon.frame = frame_no;
    g_beacon.state = game_state;
    g_beacon.nplayers = nplayers;
    g_beacon.input = hw_input_info();
    g_beacon.level = level;
    g_beacon.result = game_result;
    for (p = 0; p < MAXPL; p++) {
        g_beacon.health[p] = pl[p].health;
        g_beacon.frags[p] = pl[p].frags;
        g_beacon.px[p] = pl[p].x;
        g_beacon.py[p] = pl[p].y;
    }
    g_beacon.frames_drawn = frames_drawn;
    g_beacon.ticks = vbl_count;
    g_beacon.snd_started = *(volatile u16 *)((uintptr_t)&g_snd_started | 0x20000000u);
}

static void present(void)
{
    beacon();
    hw_flip();
    frame_no++;
}

static void clear_press(void)
{
    int i;
    for (i = 0; i < MAXPL; i++) pad_press[i] = 0;
}

static u8 any_press(void)
{
    return pad_press[0] | pad_press[1] | pad_press[2] | pad_press[3];
}

/* pads that can join: the two ports, or all four through an adapter */
static u8 npads(void)
{
    return (hw_input_info() & 3) ? 4 : 2;
}

/* ------------------------------------------------------------ title */
static void title_screen(void)
{
    u16 t = 0, i;
    u16 pal[32];
    game_state = ST_TITLE;
    hud_layout(LAYOUT_TITLE);
    hw_set_cram(title_cram, 224, 32);
    text_center(16, "32X EDITION", 1);
    text_center(18, "WEAPONS AND SOUNDS FROM BRUTAL DOOM", 0);
    text_center(24, "2 TO 4 PLAYERS - SPLIT SCREEN", 0);
    music_play(MUS_TITLE);
    clear_press();
    for (;;) {
        hw_wait_tick();
        hw_read_pads();
        t++;
        if ((t & 3) == 0) {
            /* the logo's sheen: rotate the colours the MD edition cycled */
            u8 ph = (t >> 2) % 7;
            for (i = 0; i < 32; i++) pal[i] = title_cram[i];
            for (i = 0; i < 7; i++) pal[16 + 9 + i] = title_cram[16 + 9 + (i + ph) % 7];
            for (i = 0; i < 4; i++) pal[5 + i] = title_cram[5 + ((i + (t >> 3)) & 3)];
            hw_set_cram(pal, 224, 32);
        }
        text_at(15, 21, (t & 32) ? "           " : "PRESS START", 1);
        hud_flush();
        present();
        if (t > 30 && (any_press() & (K_START | K_FIRE | K_NEXT))) break;
        if (t > 1800) break;          /* attract: go to the menu anyway */
        clear_press();
    }
    sfx(SFX_RESPAWN, 0);
}

/* ------------------------------------------------------------ match setup */
enum { M_PLAYERS, M_SKIN1, M_SKIN2, M_CPU2, M_SKIN3, M_CPU3, M_SKIN4, M_CPU4,
       M_SKILL, M_ARENA, M_LIMIT, M_TIME, M_START, M_N };
static const u8 menu_row[M_N] = { 4, 6, 7, 8, 9, 10, 11, 12, 14, 15, 16, 17, 19 };
static u8 menu_sel = M_START;

static void opt_line(int row, const char *label, const char *val, u8 sel, u8 enabled)
{
    char buf[18];
    int i = 0;
    text_at(8, row, sel ? ">" : " ", 1);
    text_pad(10, row, label, 12, sel);
    buf[0] = enabled ? '<' : ' ';
    while (val[i] && i < 14) { buf[i + 1] = val[i]; i++; }
    while (i < 14) buf[++i] = ' ';
    buf[15] = enabled ? '>' : ' ';
    buf[16] = 0;
    text_at(22, row, buf, 0);
}

static const char * const cpu_names[] = { "HUMAN", "CPU" };
static const char * const skill_names[] = { "EASY", "NORMAL", "HARD" };
static const char * const time_names[] = { "NONE", "3 MIN", "5 MIN", "10 MIN" };

static u8 any_cpu(void)
{
    u8 p;
    for (p = 1; p < opt_players; p++) if (opt_cpu[p]) return 1;
    return 0;
}

static void menu_draw(void)
{
    char num[3], np[2];
    int p;
    u8 info = hw_input_info();
    num[0] = (char)('0' + limits[lim_idx] / 10); num[1] = (char)('0' + limits[lim_idx] % 10); num[2] = 0;
    np[0] = (char)('0' + opt_players); np[1] = 0;
    opt_line(menu_row[M_PLAYERS], "PLAYERS", np, menu_sel == M_PLAYERS, 1);
    opt_line(menu_row[M_SKIN1], "P1 SKIN", skin_names[opt_skin[0]], menu_sel == M_SKIN1, 1);
    for (p = 1; p < MAXPL; p++) {
        u8 on = p < opt_players;
        {
            char l1[12] = "P? SKIN", l2[12] = "P? IS";
            l1[1] = l2[1] = (char)('1' + p);
            opt_line(menu_row[M_SKIN2 + (p - 1) * 2], l1, on ? skin_names[opt_skin[p]] : "-", menu_sel == M_SKIN2 + (p - 1) * 2, on);
            opt_line(menu_row[M_CPU2 + (p - 1) * 2], l2, on ? cpu_names[opt_cpu[p]] : "-", menu_sel == M_CPU2 + (p - 1) * 2, on);
        }
    }
    opt_line(menu_row[M_SKILL], "CPU SKILL", any_cpu() ? skill_names[bot_skill] : "-", menu_sel == M_SKILL, 1);
    opt_line(menu_row[M_ARENA], "ARENA", level_names[level], menu_sel == M_ARENA, 1);
    opt_line(menu_row[M_LIMIT], "FRAG LIMIT", num, menu_sel == M_LIMIT, 1);
    opt_line(menu_row[M_TIME], "TIME LIMIT", time_names[time_idx], menu_sel == M_TIME, 1);
    text_at(8, menu_row[M_START], menu_sel == M_START ? ">" : " ", 1);
    text_at(10, menu_row[M_START], "START MATCH", menu_sel == M_START);
    switch (info & 3) {
    case 1:  text_pad(7, 26, "   SEGA TEAM PLAYER", 26, 1); break;
    case 2:  text_pad(7, 26, "    EA 4-WAY PLAY", 26, 1); break;
    default: text_pad(7, 26, "2 PADS - TAP FOR 4 HUMANS", 26, 0); break;
    }
}

static u8 menu_enabled(u8 s)
{
    if (s >= M_SKIN2 && s <= M_CPU4) return (u8)(((s - M_SKIN2) >> 1) + 1 < opt_players);
    return 1;
}

static void menu_change(u8 s, u8 right)
{
    u8 p;
    switch (s) {
    case M_PLAYERS:
        opt_players = right ? (opt_players == 4 ? 2 : opt_players + 1) : (opt_players == 2 ? 4 : opt_players - 1);
        for (p = opt_players; p < MAXPL; p++) opt_cpu[p] = 1;
        break;
    case M_SKIN1: case M_SKIN2: case M_SKIN3: case M_SKIN4:
        p = s == M_SKIN1 ? 0 : (u8)((s - M_SKIN2) / 2 + 1);
        opt_skin[p] = right ? (opt_skin[p] + 1) % NSKINS : (opt_skin[p] + NSKINS - 1) % NSKINS;
        break;
    case M_CPU2: case M_CPU3: case M_CPU4:
        p = (u8)((s - M_CPU2) / 2 + 1);
        /* a human needs a pad: P3 and P4 only through an adapter */
        if (opt_cpu[p] == 0 || p < npads()) opt_cpu[p] ^= 1;
        break;
    case M_SKILL: bot_skill = right ? (bot_skill + 1) % 3 : (bot_skill + 2) % 3; break;
    case M_ARENA: level = right ? (level + 1) % NARENAS : (level + NARENAS - 1) % NARENAS; break;
    case M_LIMIT: lim_idx = right ? (lim_idx + 1) % 5 : (lim_idx + 4) % 5; break;
    case M_TIME:  time_idx = right ? (time_idx + 1) % 4 : (time_idx + 3) % 4; break;
    }
}

static void preview(const Player *tmp, u8 rot, s16 x, s16 y)
{
    u8 flip, g = player_graphic(tmp, rot, &flip);
    const SprImg *s = &spr_tab[g];
    u32 scale = 0xB000;                      /* 0.69: fits the margins */
    draw_sprite_1px(s, x, y, scale, flip, 8, 8, SCREEN_W - 8, SCREEN_H - 8);
    hud_touch_rect(x - 40, y - 72, 80, 76);
}

static void menu_screen(void)
{
    u16 t = 0;
    u8 dirty = 1, p;
    game_state = ST_MENU;
    input_detect();
    hud_layout(LAYOUT_TEXT);
    text_center(2, "STAR FRAG 3D - MATCH SETUP", 1);
    text_center(21, "UP/DOWN: PICK", 0);
    text_center(22, "LEFT/RIGHT: CHANGE", 0);
    text_center(23, "START: FIGHT!", 1);
    text_center(24, "PADS 2-4: L/R TO JOIN", 0);
    clear_press();
    for (;;) {
        u8 k, rot = (t >> 4) & 7;
        Player tmp;
        u8 side = menu_sel >= M_SKIN2 && menu_sel <= M_CPU4 ? (u8)((menu_sel - M_SKIN2) / 2 + 1) : 1;
        hw_wait_tick();
        hw_read_pads();
        if (dirty) { menu_draw(); dirty = 0; }
        hud_flush();
        {
            int i;
            u8 *b = (u8 *)&tmp;
            for (i = 0; i < (int)sizeof(tmp); i++) b[i] = 0;
        }
        tmp.skin = opt_skin[0];
        preview(&tmp, rot, 30, 196);
        tmp.skin = opt_skin[side < opt_players ? side : 1];
        preview(&tmp, (8 - rot) & 7, 290, 196);
        {
            char lab[3] = { 'P', (char)('1' + (side < opt_players ? side : 1)), 0 };
            text_at(3, 25, "P1", 1);
            text_at(35, 25, lab, 1);
        }
        present();
        t++;
        k = pad_press[0];
        if (k & K_UP) { do menu_sel = menu_sel ? menu_sel - 1 : M_START; while (!menu_enabled(menu_sel)); dirty = 1; }
        if (k & K_DOWN) { do menu_sel = menu_sel == M_START ? 0 : menu_sel + 1; while (!menu_enabled(menu_sel)); dirty = 1; }
        if (k & (K_LEFT | K_RIGHT)) { menu_change(menu_sel, (k & K_RIGHT) != 0); dirty = 1; }
        /* the other pads join as humans */
        for (p = 1; p < npads(); p++) {
            u8 kp = pad_press[p];
            if (kp & (K_LEFT | K_RIGHT)) {
                if (opt_players < p + 1) opt_players = p + 1;
                opt_cpu[p] = 0;
                opt_skin[p] = (kp & K_RIGHT) ? (opt_skin[p] + 1) % NSKINS : (opt_skin[p] + NSKINS - 1) % NSKINS;
                dirty = 1;
            }
        }
        if (dirty) sfx(SFX_MENU, 0);
        if (any_press() & K_START) break;
        if (k & (K_FIRE | K_NEXT)) {
            if (menu_sel == M_START) break;
            do menu_sel++; while (!menu_enabled(menu_sel));
            dirty = 1;
        }
        clear_press();
    }
    frag_limit = limits[lim_idx];
    time_limit = time_mins[time_idx];
    music_stop();
    sfx(SFX_RESPAWN, 0);
}

/* ------------------------------------------------------------ playing */
static void setup_views(void)
{
    int p;
    rframe.nviews = nplayers;
    for (p = 0; p < nplayers; p++) {
        ViewDef *V = &rframe.v[p];
        V->player = (u8)p;
        if (nplayers == 2) {
            V->x0 = p ? 168 : 0; V->y0 = 0; V->h = 128;
        } else {
            V->x0 = (p & 1) ? 168 : 0; V->y0 = (p >> 1) ? 112 : 0; V->h = 88;
        }
    }
}

static u8 humans_start(void)
{
    u8 p, k = 0;
    for (p = 0; p < nplayers; p++)
        if (!pl[p].cpu) { k |= pad_press[p] & K_START; pad_press[p] &= ~K_START; }
    return k;
}

static void draw_frame(void)
{
    rframe.frame = frame_no;
    hw_render_kick();                  /* slave: views 1 (and 3) */
    render_view(0);
    if (rframe.nviews > 2) render_view(2);
    hud_game_update();
    hw_render_wait();
    present();
    frames_drawn++;
}

static void do_pause(void)
{
    u8 s = game_state;
    game_state = ST_PAUSED;
    music_stop();
    sfx_stop_all();
    hud_pause(1);
    /* the same scene into both framebuffers, then just wait */
    draw_frame();
    draw_frame();
    clear_press();
    for (;;) {
        u8 p, k = 0;
        hw_wait_tick();
        hw_read_pads();
        beacon();
        for (p = 0; p < nplayers; p++) if (!pl[p].cpu) k |= pad_press[p];
        if (k & K_START) break;
        clear_press();
    }
    clear_press();
<<<<<<< HEAD
    hud_pause(0);
    music_play(arena_song[level % 5]);
=======
    hud_row_text(17, "      ");
    music_play(arena_song[level]);
>>>>>>> remotes/genesis/main
    game_state = s;
}

static void play_match(void)
{
    u16 last;
    u8 n, end_t = 0, p;
    nplayers = opt_players;
    level_load(level);
    for (p = 0; p < MAXPL; p++) {
        pl[p].skin = opt_skin[p];
        pl[p].cpu = p == 0 ? 0 : opt_cpu[p];
    }
    match_new();
<<<<<<< HEAD
    render_level(level);
    setup_views();
    hud_game_begin();
    game_state = ST_PLAY;
    music_play(arena_song[level % 5]);
    clear_press();
    last = hw_ticks();
=======
    game_screen();
    game_state = 2;
    music_play(arena_song[level]);
    last = vbl_count;
>>>>>>> remotes/genesis/main
    for (;;) {
        u16 now;
        hw_read_pads();
        now = vbl_count;
        n = (u8)((u16)(now - last) > 12 ? 12 : (u16)(now - last));
        if (humans_start()) {
            do_pause();
            last = hw_ticks();
            continue;
        }
        if (!n) { hw_wait_tick(); continue; }
        last = now;
        game_tick(n);
        if (game_result) {
            end_t += n;
            if (end_t > 100) break;
        }
        draw_frame();
    }
    music_stop();
    sfx_stop_all();
}

static void results_screen(void)
{
    u8 w = game_result ? game_result - 1 : 0, ready = 0, order[MAXPL], i, j;
    u16 t, start;
    char buf[24];
    game_state = ST_RESULTS;
    for (i = 0; i < MAXPL; i++) opt_skin[i] = pl[i].skin;
    hud_layout(LAYOUT_TEXT);
    text_center(3, "MATCH OVER", 1);
    {
        char wb[18] = "PLAYER ? WINS!";
        wb[7] = (char)('1' + w);
        text_center(5, wb, 0);
    }
    text_center(7, level_names[level], 1);
    for (i = 0; i < nplayers; i++) order[i] = i;
    for (i = 1; i < nplayers; i++)
        for (j = i; j > 0 && pl[order[j]].frags > pl[order[j - 1]].frags; j--) {
            u8 x = order[j]; order[j] = order[j - 1]; order[j - 1] = x;
        }
    for (i = 0; i < nplayers; i++) {
        u8 q = order[i];
        char lab[3] = { 'P', (char)('1' + q), 0 };
        text_at(10, 10 + i * 2, lab, 1);
        text_pad(13, 10 + i * 2, skin_names[pl[q].skin], 8, 0);
        num_str(buf, pl[q].frags, 3, 1);
        text_at(22, 10 + i * 2, buf, 0);
        text_at(26, 10 + i * 2, "FRAGS", 1);
    }
    text_center(18, "PRESS START", 1);
    music_play(MUS_WIN);
    clear_press();
    start = hw_ticks();
    for (t = 0; ; t++) {
        Player tmp;
        u8 flip, g;
        int k;
        hw_wait_tick();
        hw_read_pads();
        hud_flush();
        for (k = 0; k < (int)sizeof(tmp); k++) ((u8 *)&tmp)[k] = 0;
        tmp.skin = pl[w].skin;
        if (t & 32) { tmp.attack_t = 1; g = player_graphic(&tmp, 0, &flip); }
        else g = player_graphic(&tmp, (t >> 3) & 7, &flip);
        draw_sprite_1px(&spr_tab[g], 160, 214, 0xB000, flip, 8, 8, SCREEN_W - 8, SCREEN_H - 8);
        hud_touch_rect(116, 144, 88, 72);
        present();
        if (!ready && (u16)(vbl_count - start) > 60) ready = 1;
        if (ready && (any_press() & (K_START | K_FIRE))) break;
        if (ready && (u16)(vbl_count - start) > 1800) break;
        clear_press();
    }
}

int main(void)
{
    hw_init();
    hw_set_cram(doom_cram, 0, 256);
    hw_ticks();
    title_screen();
    for (;;) {
        hw_set_cram(doom_cram, 224, 32);       /* the title borrowed 224..255 */
        menu_screen();
        play_match();
        results_screen();
        music_play(MUS_TITLE);       /* back to the setup screen with the title theme */
    }
    return 0;
}
