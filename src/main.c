/* Star Frag 3D - Sega 32X edition.  A split-screen deathmatch for two to
 * four players (four with a Sega Team Player or an EA 4-Way Play).
 *
 * main.c: title, match setup (versus or campaign), the frame loop, pause and
 * results (the flow of the Mega Drive edition's main.c). */
#include "game.h"
#include "render.h"
#include "hud.h"
#include "hw.h"
#include "sound.h"
#include "save.h"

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
    u8 weapon[MAXPL];
    s8 lives[MAXPL];
    u8 rules, vmode, cw, campaign, stage, mode, pad2[2];
} Beacon;
Beacon g_beacon = { 0x53463344u, 0, 0, 0, 0, 0, 0, {0}, {0}, {0}, {0}, 0, 0, 0, 0, {0}, {0}, 0, 0, 0, 0, 0, 0, {0} };

enum { ST_TITLE, ST_MENU, ST_PLAY, ST_RESULTS, ST_PAUSED };
static u8 game_state;
static u16 frame_no, frames_drawn;

static const u8 limits[] = { 5, 10, 15, 20, 30 };
static const u8 time_mins[] = { 0, 3, 5, 10 };
/* one Brutal Doom track per arena (D_DM08 doubles as the title theme) */
static const u8 arena_song[NARENAS] = { MUS_DM05, MUS_DM06, MUS_DM07, MUS_TITLE, MUS_DM10,
                                        MUS_DM06, MUS_DM05, MUS_DM10, MUS_TITLE, MUS_DM07 };

static u8 stage;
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
        g_beacon.weapon[p] = pl[p].weapon;
        g_beacon.lives[p] = lives[p];
    }
    g_beacon.rules = rules;
    g_beacon.vmode = vmode;
    g_beacon.cw = rframe.v[0].cw;
    g_beacon.campaign = save.campaign;
    g_beacon.stage = stage;
    g_beacon.mode = save.mode;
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
/* menu lines: which exist depends on the mode (MD edition 2 + the 32X's four players) */
enum { M_MODE, M_PLAYERS, M_SKIN1, M_SKIN2, M_CPU2, M_SKIN3, M_CPU3, M_SKIN4, M_CPU4,
       M_SKILL, M_STYLE, M_ARENA, M_RULES, M_LIMIT, M_TIME, M_STAY, M_DETAIL, M_STAGE, M_START, M_N };
static const u8 versus_rows[] = { M_MODE, M_PLAYERS, M_SKIN1, M_SKIN2, M_CPU2, M_SKIN3, M_CPU3, M_SKIN4, M_CPU4,
                                  M_SKILL, M_STYLE, M_ARENA, M_RULES, M_LIMIT, M_TIME, M_STAY, M_DETAIL, M_START };
static const u8 campaign_rows[] = { M_MODE, M_SKIN1, M_STAGE, M_DETAIL, M_START };
static u8 nrows(void) { return save.mode ? sizeof(campaign_rows) : sizeof(versus_rows); }
static u8 row_id(u8 k) { return save.mode ? campaign_rows[k] : versus_rows[k]; }
static u8 menu_sel;

static const char * const cpu_names[] = { "HUMAN", "CPU" };
static const char * const skill_names[] = { "EASY", "NORMAL", "HARD" };
static const char * const time_names[] = { "NONE", "3 MIN", "5 MIN", "10 MIN" };
static const char * const style_names[] = { "BALANCED", "CAMPER", "RUSHER", "SNIPER" };
static const char * const rule_names[] = { "DEATHMATCH", "LAST MAN", "INSTAGIB", "PISTOLS" };
static const char * const onoff[] = { "OFF", "ON" };
static const char * const detail_names[] = { "HIGH", "LOW (FAST)" };
static const char * const mode_names[] = { "VERSUS", "CAMPAIGN" };

/* campaign ladder: arena = stage; opponent skin, style, skill, frags to win */
typedef struct { u8 skin, style, skill, frags; } Stage;
static const Stage stages[NARENAS] = {
    { 3, B_BALANCED, 0, 5 }, { 2, B_RUSHER, 0, 5 }, { 4, B_SNIPER, 0, 5 }, { 5, B_CAMPER, 1, 5 },
    { 11, B_RUSHER, 1, 7 }, { 6, B_BALANCED, 1, 7 }, { 8, B_CAMPER, 1, 7 }, { 7, B_SNIPER, 2, 7 },
    { 10, B_RUSHER, 2, 10 }, { 1, B_BALANCED, 2, 10 },
};

static u16 rd16(u8 hi, u8 lo) { return (u16)(hi << 8 | lo); }
static void wr16(u8 *hi, u8 *lo, u16 v) { *hi = (u8)(v >> 8); *lo = (u8)v; }

#define OPT_X 6

static void opt_line(int row, const char *label, const char *val, u8 sel, u8 enabled)
{
    char buf[18];
    int i = 0;
    text_at(OPT_X, row, sel ? ">" : " ", 1);
    text_pad(OPT_X + 1, row, label, 11, sel);
    buf[0] = enabled ? '<' : ' ';
    while (val[i] && i < 14) { buf[i + 1] = val[i]; i++; }
    while (i < 14) buf[++i] = ' ';
    buf[15] = enabled ? '>' : ' ';
    buf[16] = 0;
    text_at(OPT_X + 12, row, buf, 0);
}

static u8 is_cpu(u8 p) { return (save.cpu >> p) & 1; }

static u8 any_cpu(void)
{
    u8 p;
    for (p = 1; p < save.players; p++) if (is_cpu(p)) return 1;
    return 0;
}

static u8 menu_enabled(u8 id)
{
    if (id >= M_SKIN3 && id <= M_CPU3) return save.players >= 3;
    if (id >= M_SKIN4 && id <= M_CPU4) return save.players >= 4;
    return 1;
}

static void num2(char *b, u8 v) { b[0] = (char)(v >= 10 ? '0' + v / 10 : ' '); b[1] = (char)('0' + v % 10); b[2] = 0; }

static void menu_draw(void)
{
    u8 k, y;
    char num[3], st[18];
    u8 info = hw_input_info();
    for (y = 3; y <= 21; y++) text_pad(OPT_X, y, "", 28, 0);
    for (k = 0, y = 3; k < nrows(); k++) {
        u8 id = row_id(k), sel = menu_sel == k, on = menu_enabled(id);
        if (id == M_START) {
            y++;
            text_at(OPT_X, y, sel ? ">" : " ", 1);
            text_at(OPT_X + 1, y, save.mode ? "START STAGE" : "START MATCH", sel);
            break;
        }
        switch (id) {
        case M_MODE: opt_line(y, "MODE", mode_names[save.mode], sel, 1); break;
        case M_PLAYERS: num2(num, save.players); opt_line(y, "PLAYERS", num + 1, sel, 1); break;
        case M_SKIN1: opt_line(y, "P1 SKIN", skin_names[save.skin[0]], sel, 1); break;
        case M_SKIN2: case M_SKIN3: case M_SKIN4: {
            u8 p = (u8)((id - M_SKIN2) / 2 + 1);
            char lab[8] = "P? SKIN";
            lab[1] = (char)('1' + p);
            opt_line(y, lab, on ? skin_names[save.skin[p]] : "-", sel, on);
            break;
        }
        case M_CPU2: case M_CPU3: case M_CPU4: {
            u8 p = (u8)((id - M_CPU2) / 2 + 1);
            char lab[8] = "P? IS";
            lab[1] = (char)('1' + p);
            opt_line(y, lab, on ? cpu_names[is_cpu(p)] : "-", sel, on);
            break;
        }
        case M_SKILL: opt_line(y, "CPU SKILL", any_cpu() ? skill_names[save.skill] : "-", sel, 1); break;
        case M_STYLE: opt_line(y, "CPU STYLE", any_cpu() ? style_names[save.style] : "-", sel, 1); break;
        case M_ARENA: opt_line(y, "ARENA", arena_unlocked(save.arena) ? level_names[save.arena] : "LOCKED", sel, 1); break;
        case M_RULES: opt_line(y, "RULES", rule_names[save.rules], sel, 1); break;
        case M_LIMIT: num2(num, limits[save.lim_idx]); opt_line(y, save.rules == R_LMS ? "LIVES" : "FRAG LIMIT", num, sel, 1); break;
        case M_TIME: opt_line(y, "TIME LIMIT", time_names[save.time_idx], sel, 1); break;
        case M_STAY: opt_line(y, "WEAPON STAY", onoff[save.stay], sel, 1); break;
        case M_DETAIL: opt_line(y, "DETAIL", detail_names[save.detail], sel, 1); break;
        case M_STAGE: {
            const char *nm = level_names[stage];
            u8 j = 0, q;
            num2(num, (u8)(stage + 1));
            if (num[0] != ' ') st[j++] = num[0];
            st[j++] = num[1]; st[j++] = ' ';
            for (q = 0; nm[q] && j < 14; q++) st[j++] = nm[q];
            st[j] = 0;
            opt_line(y, "STAGE", st, sel, 1);
            break;
        }
        }
        y++;
    }
    text_pad(8, 24, save.mode ? "" : "  PADS 2-4: L/R TO JOIN", 24, 0);
    switch (info & 3) {
    case 1:  text_pad(8, 25, "   SEGA TEAM PLAYER", 24, 1); break;
    case 2:  text_pad(8, 25, "    EA 4-WAY PLAY", 24, 1); break;
    default: text_pad(8, 25, " TWO PADS (TAP FOR 4)", 24, 0); break;
    }
    {
        /* lifetime record (player 1) */
        char b[40], *p = b;
        u16 vals[4] = { rd16(save.won_hi, save.won_lo), rd16(save.played_hi, save.played_lo),
                        rd16(save.frags_hi, save.frags_lo), save.campaign };
        static const char * const lab[4] = { "WINS ", "/", "  FRAGS ", "  STAGES " };
        u8 q;
        for (q = 0; q < 4; q++) {
            const char *t = lab[q];
            char tmp[6];
            u8 n = 0;
            u16 v = vals[q];
            while (*t) *p++ = *t++;
            do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (n) *p++ = tmp[--n];
        }
        *p = 0;
        text_pad(1, 26, "", 38, 0);
        text_center(26, b, 0);
    }
}

static void sanitize(void)
{
    u8 p;
    for (p = 0; p < MAXPL; p++) if (save.skin[p] >= NSKINS) save.skin[p] = (u8)(p * 3);
    if (save.players < 2 || save.players > 4) save.players = 2;
    if (save.skill > 2) save.skill = 1;
    if (save.style >= NBOTSTYLES) save.style = 0;
    if (save.arena >= NARENAS || !arena_unlocked(save.arena)) save.arena = 0;
    if (save.lim_idx > 4) save.lim_idx = 1;
    if (save.time_idx > 3) save.time_idx = 0;
    if (save.rules >= NRULES) save.rules = 0;
    save.cpu &= 0x0E;
    /* a human needs a pad: players 3 and 4 only through an adapter */
    for (p = npads(); p < MAXPL; p++) save.cpu |= (u8)(1 << p);
    save.stay &= 1; save.detail &= 1; save.mode &= 1;
    if (save.campaign > NARENAS) save.campaign = 0;
    if (stage > save.campaign || stage >= NARENAS) stage = save.campaign >= NARENAS ? NARENAS - 1 : save.campaign;
    if (menu_sel >= nrows()) menu_sel = 0;
}

static void change(u8 id, u8 r)
{
    switch (id) {
    case M_MODE: save.mode ^= 1; menu_sel = 0; break;
    case M_PLAYERS: save.players = r ? (save.players == 4 ? 2 : save.players + 1) : (save.players == 2 ? 4 : save.players - 1); break;
    case M_SKIN1: case M_SKIN2: case M_SKIN3: case M_SKIN4: {
        u8 i = id == M_SKIN1 ? 0 : (u8)((id - M_SKIN2) / 2 + 1);
        save.skin[i] = r ? (save.skin[i] + 1) % NSKINS : (save.skin[i] + NSKINS - 1) % NSKINS;
        break;
    }
    case M_CPU2: case M_CPU3: case M_CPU4: {
        u8 p = (u8)((id - M_CPU2) / 2 + 1);
        if (is_cpu(p) == 0 || p < npads()) save.cpu ^= (u8)(1 << p);
        break;
    }
    case M_SKILL: save.skill = r ? (save.skill + 1) % 3 : (save.skill + 2) % 3; break;
    case M_STYLE: save.style = r ? (save.style + 1) % NBOTSTYLES : (save.style + NBOTSTYLES - 1) % NBOTSTYLES; break;
    case M_ARENA: {
        u8 k;
        for (k = 0; k < NARENAS; k++) {
            save.arena = r ? (save.arena + 1) % NARENAS : (save.arena + NARENAS - 1) % NARENAS;
            if (arena_unlocked(save.arena)) break;
        }
        break;
    }
    case M_RULES: save.rules = r ? (save.rules + 1) % NRULES : (save.rules + NRULES - 1) % NRULES; break;
    case M_LIMIT: save.lim_idx = r ? (save.lim_idx + 1) % 5 : (save.lim_idx + 4) % 5; break;
    case M_TIME:  save.time_idx = r ? (save.time_idx + 1) % 4 : (save.time_idx + 3) % 4; break;
    case M_STAY: save.stay ^= 1; break;
    case M_DETAIL: save.detail ^= 1; break;
    case M_STAGE: {
        u8 top = save.campaign >= NARENAS ? NARENAS - 1 : save.campaign;
        stage = r ? (stage >= top ? 0 : stage + 1) : (stage ? stage - 1 : top);
        break;
    }
    }
}

static void preview(const Player *tmp, u8 rot, s16 x, s16 y)
{
    u8 flip, g = player_graphic(tmp, rot, &flip);
    const SprImg *s = &spr_tab[g];
    u32 scale = 0x9000;                      /* fits the corners */
    draw_sprite_1px(s, x, y, scale, flip, 8, 8, SCREEN_W - 8, SCREEN_H - 8);
    hud_touch_rect(x - 32, y - 58, 64, 62);
}

static void menu_screen(void)
{
    u16 t = 0;
    u8 dirty = 1, p;
    game_state = ST_MENU;
    input_detect();
    sanitize();
    hud_layout(LAYOUT_TEXT);
    text_center(1, "STAR FRAG 3D - MATCH SETUP", 1);
    text_center(23, "UP/DOWN PICK  L/R CHANGE", 0);
    clear_press();
    for (;;) {
        u8 k, rot = (t >> 4) & 7, id;
        Player tmp;
        hw_wait_tick();
        hw_read_pads();
        if (dirty) { sanitize(); menu_draw(); dirty = 0; }
        hud_flush();
        {
            int i;
            u8 *b = (u8 *)&tmp;
            for (i = 0; i < (int)sizeof(tmp); i++) b[i] = 0;
        }
        id = row_id(menu_sel);
        tmp.skin = save.skin[0];
        preview(&tmp, rot, 28, 198);
        {
            /* right: the campaign opponent, or the player whose line is picked */
            u8 side = (id >= M_SKIN2 && id <= M_CPU4) ? (u8)((id - M_SKIN2) / 2 + 1) : 1;
            tmp.skin = save.mode ? stages[stage].skin : save.skin[side];
            preview(&tmp, (8 - rot) & 7, 292, 198);
        }
        present();
        t++;
        k = pad_press[0];
        if (k & K_UP) { do menu_sel = menu_sel ? menu_sel - 1 : nrows() - 1; while (!menu_enabled(row_id(menu_sel))); dirty = 1; }
        if (k & K_DOWN) { do menu_sel = menu_sel + 1 >= nrows() ? 0 : menu_sel + 1; while (!menu_enabled(row_id(menu_sel))); dirty = 1; }
        if (k & (K_LEFT | K_RIGHT)) { change(row_id(menu_sel), (k & K_RIGHT) != 0); dirty = 1; }
        /* the other pads join as humans (versus only) */
        for (p = 1; p < npads() && !save.mode; p++) {
            u8 kp = pad_press[p];
            if (kp & (K_LEFT | K_RIGHT)) {
                if (save.players < p + 1) save.players = p + 1;
                save.cpu &= (u8)~(1 << p);
                save.skin[p] = (kp & K_RIGHT) ? (save.skin[p] + 1) % NSKINS : (save.skin[p] + NSKINS - 1) % NSKINS;
                dirty = 1;
            }
        }
        if (dirty) sfx(SFX_MENU, 0);
        if (any_press() & K_START) break;
        if (k & (K_FIRE | K_NEXT)) {
            if (row_id(menu_sel) == M_START) break;
            do menu_sel++; while (!menu_enabled(row_id(menu_sel)));
            dirty = 1;
        }
        clear_press();
    }
    frag_limit = limits[save.lim_idx];
    time_limit = time_mins[save.time_idx];
    save_write();
    music_stop();
    sfx(SFX_RESPAWN, 0);
}

/* ------------------------------------------------------------ palette effects */
/* one human view only (the palette is shared): red flash on hits, gold on
   pickups, a red tint while Berserk lasts (MD edition) */
static u8 fx_level = 0xFF, fx_kind = 0xFF;

static void palette_fx(void)
{
    u8 kind = FLASH_NONE, amt = 0;
    u16 pal[64];
    int i, k;
    if (!vmode) return;
    if (flash_t) { kind = flash_kind; amt = flash_t > 8 ? 2 : 1; }
    else if (pl[0].power && !pl[0].dead) { kind = FLASH_HIT; amt = 1; }
    if (!flash_t) flash_kind = FLASH_NONE;
    if (amt == fx_level && kind == fx_kind) return;
    fx_level = amt; fx_kind = kind;
    for (k = 0; k < 224; k += 64) {
        for (i = 0; i < 64 && k + i < 224; i++) {
            u16 c = doom_cram[k + i];
            s16 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
            if (amt) {
                if (kind == FLASH_PICK) { r += 4 * amt; g += 4 * amt; }
                else { r += 5 * amt; if (amt > 1) { g -= 4; b -= 4; } }
                if (r > 31) r = 31;
                if (g > 31) g = 31;
                if (g < 0) g = 0;
                if (b < 0) b = 0;
            }
            pal[i] = (u16)((b << 10) | (g << 5) | r);
        }
        hw_set_cram(pal, k, i);
    }
}

/* ------------------------------------------------------------ playing */
static u8 detail_cw = 2;          /* ray column width: 2 high detail, 4 low */

/* views and the jobs that draw them: the master runs the even jobs, the slave
   the odd ones.  Against the CPU (vmode) the one wide view is split in two. */
static void setup_views(void)
{
    int p;
    RenderFrame *R = &rframe;
    if (vmode) {
        ViewDef *V = &R->v[0];
        u8 nr = (u8)(VIEW1_W / detail_cw);
        V->player = 0; V->x0 = 8; V->y0 = 0; V->w = VIEW1_W; V->h = 128; V->cw = detail_cw;
        R->nviews = 1;
        R->njobs = 2;
        R->job[0].view = 0; R->job[0].slot = 0; R->job[0].c0 = 0; R->job[0].c1 = nr / 2; R->job[0].overlay = 0;
        R->job[1].view = 0; R->job[1].slot = 1; R->job[1].c0 = nr / 2; R->job[1].c1 = nr; R->job[1].overlay = 0;
        return;
    }
    R->nviews = R->njobs = nplayers;
    for (p = 0; p < nplayers; p++) {
        ViewDef *V = &R->v[p];
        Job *J = &R->job[p];
        V->player = (u8)p;
        V->w = VIEW_W; V->cw = detail_cw;
        if (nplayers == 2) {
            V->x0 = p ? 168 : 0; V->y0 = 0; V->h = 128;
        } else {
            V->x0 = (p & 1) ? 168 : 0; V->y0 = (p >> 1) ? 112 : 0; V->h = 88;
        }
        J->view = (u8)p; J->slot = (u8)p; J->c0 = 0; J->c1 = (u8)(VIEW_W / detail_cw); J->overlay = 1;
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
#ifdef BENCH
    /* benchmark build: draw each frame 4 times before the flip, so the frame
       counter measures rendering work rather than whole VBlank periods */
    int rep;
    for (rep = 0; rep < 3; rep++) {
        rframe.frame = frame_no;
        hw_render_kick();
        render_job(0);
        if (rframe.njobs > 2) render_job(2);
        hud_game_update();
        hw_render_wait();
        if (vmode) render_overlay(0);
        frames_drawn++;
    }
#endif
    rframe.frame = frame_no;
    hw_render_kick();                  /* slave: the odd jobs */
    render_job(0);
    if (rframe.njobs > 2) render_job(2);
    hud_game_update();
    hw_render_wait();
    if (vmode) render_overlay(0);      /* the weapon spans both halves */
    present();
    frames_drawn++;
}

static void do_pause(void)
{
    u8 s = game_state;
    game_state = ST_PAUSED;
    music_pause();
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
    hud_pause(0);
    music_resume();
    game_state = s;
}

static void play_match(void)
{
    u16 last;
    u8 n, end_t = 0, p, pal = hw_is_pal(), pal_acc = 0;
    level = save.mode ? stage : save.arena;
    for (p = 0; p < MAXPL; p++) { pl[p].skin = save.skin[p]; pl[p].cpu = p ? is_cpu(p) : 0; }
    if (save.mode) {
        /* campaign: player 1 against the stage's opponent */
        const Stage *S = &stages[stage];
        nplayers = 2;
        rules = R_NORMAL; weapon_stay = 0;
        bot_skill = S->skill; bot_style = S->style;
        frag_limit = S->frags; time_limit = 0;
        pl[1].skin = S->skin == save.skin[0] ? (S->skin + 1) % NSKINS : S->skin;
        pl[1].cpu = 1;
    } else {
        nplayers = save.players;
        rules = save.rules; weapon_stay = save.stay;
        bot_skill = save.skill; bot_style = save.style;
    }
    vmode = nplayers == 2 && pl[1].cpu;       /* against the CPU: one wide view */
    detail_cw = save.detail ? 4 : 2;
    level_load(level);
    match_new();
#ifdef TESTWIN
    game_result = 1;                          /* test build: player 1 wins at once */
#endif
    render_level(level);
    setup_views();
    hud_game_begin();
    fx_level = fx_kind = 0xFF;
    game_state = ST_PLAY;
    music_play(arena_song[level]);
    clear_press();
    last = hw_ticks();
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
        if (pal) {
            /* 50 Hz: 6 game ticks per 5 VBlanks keeps the 60 Hz game speed */
            pal_acc += n;
            n += pal_acc / 5;
            pal_acc %= 5;
        }
        game_tick(n);
        if (game_result) {
            end_t += n;
            if (end_t > 100) break;
        }
        palette_fx();
        draw_frame();
    }
    music_stop();
    sfx_stop_all();
    hw_set_cram(doom_cram, 0, 224);           /* undo any flash */
    {
        /* lifetime record: player 1's */
        u16 played = rd16(save.played_hi, save.played_lo), won = rd16(save.won_hi, save.won_lo);
        u16 fr = rd16(save.frags_hi, save.frags_lo);
        if (played < 999) played++;
        if (game_result == 1 && won < 999) won++;
        if (pl[0].frags > 0) fr = fr + pl[0].frags > 9999 ? 9999 : fr + pl[0].frags;
        wr16(&save.played_hi, &save.played_lo, played);
        wr16(&save.won_hi, &save.won_lo, won);
        wr16(&save.frags_hi, &save.frags_lo, fr);
        if (save.mode && game_result == 1 && stage + 1 > save.campaign) save.campaign = stage + 1;
        save_write();
    }
}

/* returns 1 to play on (next stage / retry), 0 for the menu */
static u8 results_screen(void)
{
    u8 w = game_result ? game_result - 1 : 0, ready = 0, order[MAXPL], i, j, cont = 1;
    u16 t, start;
    char buf[24];
    game_state = ST_RESULTS;
    hud_layout(LAYOUT_TEXT);
    text_center(3, save.mode ? (w ? "STAGE FAILED" : (stage + 1 >= NARENAS ? "CAMPAIGN COMPLETE!" : "STAGE CLEAR!"))
                             : "MATCH OVER", 1);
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
        text_at(10, 9 + i * 2, lab, 1);
        text_pad(13, 9 + i * 2, skin_names[pl[q].skin], 8, 0);
        num_str(buf, pl[q].frags, 3, 1);
        text_at(22, 9 + i * 2, buf, 0);
        text_at(26, 9 + i * 2, "FRAGS", 1);
    }
    if (save.mode) {
        text_center(17, w ? "START: TRY AGAIN" : (stage + 1 >= NARENAS ? "START: MENU" : "START: NEXT STAGE"), 1);
        text_center(18, "C: MENU", 0);
    } else text_center(18, "PRESS START", 1);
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
        if (ready && save.mode && (pad_press[0] & K_NEXT)) { cont = 0; break; }
        if (ready && (u16)(vbl_count - start) > 1800) { cont = save.mode ? 0 : 1; break; }
        clear_press();
    }
    music_stop();
    if (!save.mode) return 0;
    if (!w) {
        if (stage + 1 >= NARENAS) return 0;
        stage++;
    }
    return cont;
}

int main(void)
{
    hw_init();
    hw_set_cram(doom_cram, 0, 256);
    hw_ticks();
    save_load();
    stage = save.campaign >= NARENAS ? NARENAS - 1 : save.campaign;
    title_screen();
    for (;;) {
        hw_set_cram(doom_cram, 224, 32);       /* the title borrowed 224..255 */
        menu_screen();
        do {
            play_match();
        } while (results_screen());
        music_play(MUS_TITLE);                 /* back to the setup screen with the title theme */
    }
    return 0;
}
