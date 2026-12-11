/* game.c - deathmatch rules: Brutal Doom weapons, projectiles, items and frags.
 *
 * Ported from the Mega Drive edition and generalised from two players to up
 * to four.  The arithmetic is unchanged (8.8 positions, 1/1024 turns), so the
 * weapons, movement and pickups feel exactly as they do there.  Hardware-free:
 * tests/host_game.c runs it on the desktop. */
#include "game.h"

u8 map[1024];
Obj objs[MAXOBJ];
Player pl[MAXPL];
u8 nplayers = 2;
u8 level, frag_limit = 10, game_result;
u8 shield[MAXPL], hit_t[MAXPL], hit_dir[MAXPL];
u16 time_left;
u8 time_limit, sudden_death, bot_skill = 1;
u8 pad_held[MAXPL], pad_press[MAXPL], pad_grp[MAXPL];
u8 rules, weapon_stay, bot_style;
s8 lives[MAXPL];
u8 shake[MAXPL];
u8 flash_t, flash_kind;
u8 vmode;
static u8 deaths[MAXPL];
static u16 dmg_sx, dmg_sy;
static u8 dmg_explosive;
#define SHIELD_TICKS 90
static u8 tn;
static u8 tickno;
static u8 spawns[12];
static u8 mover = 0xFF;
static u16 rng = 0x1234;

#define PRAD 0x50
#define PICK_R 0xB0

/*                           PIST SHOT SSG RIFLE MINI GREN ROCK PLAS FLAME RAIL BFG */
static const u8 w_cool[]  = { 14,  38,  56,  7,    3,   36,  42,  9,   4,    70,  80 };
static const u8 w_dmg[]   = { 12,  7,   7,   10,   7,   90,  100, 15,  6,    80,  160 };
static const u8 w_pell[]  = { 1,   7,   14,  1,    1,   0,   0,   0,   0,    1,   0 };
static const u8 w_spread[]= { 0,   20,  34,  0,    6,   0,   0,   0,   0,    0,   0 };
static const u8 w_use[]   = { 0,   1,   2,   1,    1,   1,   1,   1,   1,    1,   10 };
static const u8 w_max[]   = { 0,   50,  50,  200,  250, 30,  30,  150, 200,  25,  60 };
static const u8 w_pick[]  = { 0,   16,  16,  60,   80,  8,   8,   40,  60,   10,  40 };
static const u8 w_box[]   = { 0,   8,   8,   30,   40,  4,   4,   20,  30,   5,   20 };
static const u8 w_sfx[]   = { SFX_PISTOL, SFX_SHOTGUN, SFX_SSG, SFX_RIFLE, SFX_MINIGUN, SFX_GREN,
                              SFX_ROCKET, SFX_PLASMA, SFX_FLAME, SFX_RAIL, SFX_BFG };
static const u8 w_pref[]  = { W_BFG, W_RAIL, W_ROCKET, W_SSG, W_PLASMA, W_MINIGUN, W_RIFLE,
                              W_SHOTGUN, W_FLAME, W_GREN, W_PISTOL };

u8 rand8(void)
{
    rng = rng * 109 + 89;
    return (u8)(rng >> 8);
}

static u8 dec_sat(u8 v, u8 n) { return v > n ? v - n : 0; }

static inline u8 cell(u16 x, u16 y) { return map[(((y >> 8) & 31) << 5) | ((x >> 8) & 31)]; }

static Obj *new_obj(void)
{
    u8 i;
    for (i = 0; i < MAXOBJ; i++)
        if (objs[i].type == OT_NONE) {
            objs[i].state = 0; objs[i].timer = 0; objs[i].anim = 0;
            objs[i].vx = objs[i].vy = 0;
            return &objs[i];
        }
    return 0;
}

static void effect(u8 type, u16 x, u16 y, u8 t)
{
    Obj *o = new_obj();
    if (!o) return;
    o->type = type; o->x = x; o->y = y; o->timer = t;
}

u16 approx_dist(s16 dx, s16 dy)
{
    u16 ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    return ax > ay ? ax + (ay >> 1) - (ay >> 3) : ay + (ax >> 1) - (ax >> 3);
}

u8 los(u16 x0, u16 y0, u16 x1, u16 y1)
{
    s16 dx = (s16)(x1 - x0), dy = (s16)(y1 - y0);
    u16 d = approx_dist(dx, dy);
    u8 n = (u8)(d >> 6) + 1, i;
    s16 sx = dx / n, sy = dy / n;
    for (i = 1; i < n; i++) {
        x0 += sx; y0 += sy;
        if (cell(x0, y0)) return 0;
    }
    return 1;
}

/* (dx,dy) 8.8 world offset -> depth ahead and lateral offset (right +), 8.8 */
void project(u16 a, s16 dx, s16 dy, s16 *depth, s16 *lat)
{
    s32 ca = sin14[(a + 256) & 1023], sa = sin14[a & 1023];
    *depth = (s16)((dx * ca + dy * sa) >> 14);
    *lat = (s16)((dy * ca - dx * sa) >> 14);
}

/* distance (8.8) from (x,y) to the first wall along angle a: the MD edition
 * read this from its z-buffer; here the renderer may be on the other CPU. */
u16 wall_dist(u16 x, u16 y, u16 a)
{
    s16 ca = sin14[(a + 256) & 1023], sa = sin14[a & 1023];
    u16 d;
    for (d = 0x20; d < 0x2000; d += 0x20) {
        u16 px = x + (s16)(((s32)ca * d) >> 14), py = y + (s16)(((s32)sa * d) >> 14);
        if (cell(px, py)) return d;
    }
    return 0x2000;
}

static u8 blocked(u16 x, u16 y, u16 r)
{
    u8 q;
    if (cell(x - r, y - r) || cell(x + r, y - r) || cell(x - r, y + r) || cell(x + r, y + r)) return 1;
    if (mover < MAXPL) {
        for (q = 0; q < nplayers; q++) {
            Player *O = &pl[q];
            s16 dx, dy;
            if (q == mover || O->dead) continue;
            dx = (s16)(x - O->x); dy = (s16)(y - O->y);
            if (dx > -0x90 && dx < 0x90 && dy > -0x90 && dy < 0x90) return 1;
        }
    }
    return 0;
}

static u8 try_move(u16 *x, u16 *y, s16 mx, s16 my, u16 r)
{
    u8 bumped = 0;
    if (mx) { if (!blocked(*x + mx, *y, r)) *x += mx; else bumped = 1; }
    if (my) { if (!blocked(*x, *y + my, r)) *y += my; else bumped |= 2; }
    return bumped;
}

/* ------------------------------------------------------------ level / players */
static void spawn_player(u8 p, u8 avoid_other)
{
    Player *P = &pl[p];
    u8 i, best = 0, k, q;
    u16 bd = 0;
    k = rand8() % 6;
    for (i = 0; i < 6; i++, k = k == 5 ? 0 : k + 1) {
        u16 x = ((u16)spawns[k * 2] << 8) | 0x80, y = ((u16)spawns[k * 2 + 1] << 8) | 0x80;
        u16 d = 0x7FFF - i;
        if (avoid_other) {
            /* the spawn spot farthest from the nearest opponent */
            d = 0xFFFF;
            for (q = 0; q < nplayers; q++) {
                u16 e;
                if (q == p || !pl[q].active) continue;
                e = approx_dist((s16)(x - pl[q].x), (s16)(y - pl[q].y));
                if (e < d) d = e;
            }
        }
        if (d > bd) { bd = d; best = k; }
    }
    P->x = ((u16)spawns[best * 2] << 8) | 0x80;
    P->y = ((u16)spawns[best * 2 + 1] << 8) | 0x80;
    {
        static const s8 step[4] = { 1, 32, -1, -32 };
        u16 c0 = ((P->y >> 8) << 5) | (P->x >> 8);
        u8 dir, len, bl = 0;
        P->a = 0;
        for (dir = 0; dir < 4; dir++) {
            u16 c = c0;
            for (len = 0; len < 12; len++) {
                c = (c + step[dir]) & 1023;
                if (map[c]) break;
            }
            if (len > bl) { bl = len; P->a = dir * 256; }
        }
    }
    P->health = 100; P->armor = 0;
    P->weapon = W_PISTOL; P->owned = 1;
    for (i = 0; i < NWEAPONS; i++) P->ammo[i] = 0;
    if (rules == R_INSTAGIB) { P->weapon = W_RAIL; P->owned = 1 << W_RAIL; P->ammo[W_RAIL] = 99; }
#ifdef TESTARMS
    P->owned = 0x7FF;
    for (i = 1; i < NWEAPONS; i++) P->ammo[i] = 50;
#endif
    P->power = 0; P->dead = 0; P->gib = 0;
    shield[p] = SHIELD_TICKS;
    hit_t[p] = 0;
    P->cool = 10; P->wframe = 0; P->bob = 0;
    P->ouch = P->grin = P->attack_t = P->pain_t = 0;
    effect(OT_TFOG, P->x, P->y, 24);
}

void level_load(u8 lvl)
{
    const u8 *m = arena_tab[lvl].map, *ob = arena_tab[lvl].objs, *sp = arena_tab[lvl].spawns;
    u16 i;
    for (i = 0; i < 1024; i++) map[i] = m[i];
    for (i = 0; i < 12; i++) spawns[i] = sp[i];
    for (i = 0; i < MAXOBJ; i++) objs[i].type = OT_NONE;
    while (*ob != 0xFF) {
        Obj *o;
        u8 t = ob[0];
        /* Instagib: no items at all; Pistols only: no weapons or ammo */
        if (rules == R_INSTAGIB || (rules == R_PISTOLS && t >= OT_AMMO && t <= OT_W_BFG)) { ob += 3; continue; }
        o = new_obj();
        if (!o) break;
        o->type = ob[0];
        o->x = ((u16)ob[1] << 8) | 0x80;
        o->y = ((u16)ob[2] << 8) | 0x80;
        ob += 3;
    }
    game_result = 0;
}

void match_new(void)
{
    u8 p;
    rng ^= vbl_count;
    for (p = 0; p < MAXPL; p++) {
        pl[p].active = p < nplayers;
        pl[p].frags = 0;
        pl[p].msg = MSG_NONE; pl[p].msg_t = 0;
        pl[p].prev = 0xFF;
        pl[p].anim = 0;
        pl[p].x = pl[p].y = 0;
        pl[p].dead = 0;
        pad_press[p] = 0;
    }
    for (p = 0; p < nplayers; p++) spawn_player(p, p != 0);
    for (p = 0; p < MAXOBJ; p++) if (objs[p].type == OT_TFOG) objs[p].type = OT_NONE;
    for (p = 0; p < MAXPL; p++) { lives[p] = (s8)frag_limit; deaths[p] = 0; shake[p] = 0; pad_grp[p] = 0; }
    flash_t = 0;
    time_left = (u16)time_limit * 3600;
    sudden_death = 0;
    bot_reset();
}

static void message(u8 p, u8 m, u8 arg)
{
    pl[p].msg = m;
    pl[p].msg_arg = arg;
    pl[p].msg_t = 150;
}

/* ------------------------------------------------------------ damage */
static void kill(u8 q, u8 a)
{
    Player *Q = &pl[q];
    Q->dead = 1;
    Q->health = 0;
    Q->gib = dmg_explosive;
    if (deaths[q] < 255) deaths[q]++;
    if (rules == R_LMS) {
        /* out of lives: out of the match; the last one standing wins */
        u8 k, left = 0, who = 0;
        if (lives[q] > 0) lives[q]--;
        for (k = 0; k < nplayers; k++) if (lives[k] > 0) { left++; who = k; }
        if (left <= 1 && !game_result) game_result = (left ? who : (a == q ? q : a)) + 1;
    }
    sfx(dmg_explosive ? SFX_GIB : SFX_DIE, q);
    if (dmg_explosive) {
        effect(OT_BLOOD, Q->x, Q->y, 16);
        effect(OT_BLOOD, Q->x + 0x30, Q->y - 0x20, 14);
        effect(OT_BLOOD, Q->x - 0x28, Q->y + 0x20, 12);
    }
    if (a == q) {
        Q->frags--;
        message(q, MSG_SUICIDE, q);
    } else {
        pl[a].frags++;
        pl[a].grin = 70;
        message(a, MSG_FRAGGED, q);
        message(q, MSG_FRAGGEDBY, a);
        if (rules != R_LMS && (pl[a].frags >= (s8)frag_limit || sudden_death) && !game_result) game_result = a + 1;
    }
}

static void damage(u8 q, u8 a, u8 dmg)
{
    Player *Q = &pl[q];
    if (Q->dead || !dmg || shield[q]) return;
    if (pl[a].power && a != q) dmg = dmg > 127 ? 255 : dmg * 2;
    {
        s16 dep, lat;
        project(Q->a, dmg_sx - Q->x, dmg_sy - Q->y, &dep, &lat);
        if ((lat < 0 ? -lat : lat) > (dep < 0 ? -dep : dep)) hit_dir[q] = lat > 0 ? HIT_RIGHT : HIT_LEFT;
        else hit_dir[q] = dep >= 0 ? HIT_FRONT : HIT_BACK;
        hit_t[q] = 60;
    }
    if (Q->armor) {
        u8 save = dmg - dmg / 3;
        if (save > Q->armor) save = Q->armor;
        Q->armor -= save;
        dmg -= save;
    }
    Q->health = Q->health > dmg ? Q->health - dmg : 0;
    Q->ouch = 20;
    Q->pain_t = 10;
    shake[q] = dmg > 40 ? 14 : 8;
    if (vmode && q == 0) { flash_t = dmg > 40 ? 14 : 8; flash_kind = FLASH_HIT; }
    if (Q->health == 0) kill(q, a);
    else sfx(SFX_HURT, q);
}

static void explode(Obj *o, u16 radius)
{
    u8 q;
    for (q = 0; q < nplayers; q++) {
        Player *Q = &pl[q];
        u16 d;
        if (Q->dead) continue;
        d = approx_dist((s16)(Q->x - o->x), (s16)(Q->y - o->y));
        if (d < radius && los(o->x, o->y, Q->x, Q->y)) {
            u8 dmg = (u8)(((u32)o->dmg * (radius - d)) / radius);
            if (q == o->owner) dmg >>= 1;
            dmg_sx = o->x; dmg_sy = o->y;
            dmg_explosive = 1;
            damage(q, o->owner, dmg);
            dmg_explosive = 0;
        }
    }
    for (q = 0; q < nplayers; q++)
        if (approx_dist((s16)(pl[q].x - o->x), (s16)(pl[q].y - o->y)) < radius * 2 && shake[q] < 12) shake[q] = 12;
    o->type = OT_EXPLO;
    o->timer = 18;
    sfx(SFX_EXPLODE, o->owner);
}

/* ------------------------------------------------------------ weapons */
u8 weapon_ammo_ok(Player *P, u8 w)
{
    return (P->owned & (1 << w)) && (w == W_PISTOL || P->ammo[w] >= w_use[w]);
}

void select_weapon_pref(u8 p, const u8 *pref)
{
    Player *P = &pl[p];
    u8 i;
    if (rules == R_INSTAGIB) return;
    for (i = 0; i < NWEAPONS; i++)
        if (weapon_ammo_ok(P, pref[i])) break;
    if (i == NWEAPONS) i = NWEAPONS - 1;
    if (P->weapon != pref[i]) {
        P->weapon = pref[i];
        P->cool = 8;
    }
}

void select_best_weapon(u8 p) { select_weapon_pref(p, w_pref); }

static void set_weapon(u8 p, u8 w)
{
    Player *P = &pl[p];
    if (P->weapon != w) { P->weapon = w; P->cool = 8; }
}

static void next_weapon(u8 p)
{
    Player *P = &pl[p];
    u8 w = P->weapon, i;
    for (i = 0; i < NWEAPONS; i++) {
        w = w == NWEAPONS - 1 ? 0 : w + 1;
        if (weapon_ammo_ok(P, w)) break;
    }
    set_weapon(p, w);
    sfx(SFX_SELECT, p);
}

/* hitscan with pellets: each pellet is an angle offset; it hits the nearest
   visible opponent whose lateral offset at its depth is within reach (a little
   auto-aim, as in the MD edition, which only had one opponent to test) */
static void hitscan(u8 p, u8 w)
{
    Player *P = &pl[p];
    u16 wall = wall_dist(P->x, P->y, P->a);
    u16 hitd = wall > 0x30 ? wall - 0x30 : 0x10;
    s16 ca = sin8[(P->a + 256) & 1023], sa = sin8[P->a & 1023];
    u8 k, n = w_pell[w], q, nc = 0;
    u8 cq[MAXPL], hits[MAXPL];
    s16 cdep[MAXPL], clat[MAXPL];
    u16 nearest = 0xFFFF;
    for (q = 0; q < nplayers; q++) {
        Player *Q = &pl[q];
        s16 depth, lat;
        u8 j;
        if (q == p || Q->dead) continue;
        project(P->a, Q->x - P->x, Q->y - P->y, &depth, &lat);
        if (!(depth > 0x30 && (u16)depth < wall + 0x60 && los(P->x, P->y, Q->x, Q->y))) continue;
        /* keep the candidates sorted near to far */
        for (j = nc; j > 0 && cdep[j - 1] > depth; j--) {
            cq[j] = cq[j - 1]; cdep[j] = cdep[j - 1]; clat[j] = clat[j - 1];
        }
        cq[j] = q; cdep[j] = depth; clat[j] = lat;
        nc++;
    }
    for (k = 0; k < nc; k++) hits[k] = 0;
    for (k = 0; k < n; k++) {
        s16 off = w_spread[w] ? (s16)(rand8() % (2 * w_spread[w] + 1)) - w_spread[w] : 0;   /* 1/1024 turns */
        u8 j;
        for (j = 0; j < nc; j++) {
            /* lateral miss at the target's depth: depth * tan(off) ~ depth * off * 6 / 1024 */
            s16 l = clat[j] - (s16)(((s32)cdep[j] * off * 6) >> 10);
            if (l < 0) l = -l;
            if ((u16)l < 0x38 + ((u16)cdep[j] >> 3)) { hits[j]++; break; }
        }
    }
    for (k = 0; k < nc; k++) {
        if (hits[k]) {
            u16 dmg = rules == R_INSTAGIB ? 255 : (u16)w_dmg[w] * hits[k];
            Player *Q = &pl[cq[k]];
            if ((u16)cdep[k] < nearest) nearest = cdep[k];
            dmg_sx = P->x; dmg_sy = P->y;
            damage(cq[k], p, dmg > 255 ? 255 : dmg);
            effect(OT_BLOOD, Q->x, Q->y, 12);
        }
    }
    if (nearest != 0xFFFF) hitd = nearest;
    if (w == W_RAIL) {
        u16 d = 0x100;
        u8 m = 0;
        while (d < hitd && m < 6) {
            effect(OT_SPARK, P->x + (s16)((ca * (s16)(d >> 4)) >> 4), P->y + (s16)((sa * (s16)(d >> 4)) >> 4), 20 + m * 3);
            d += 0x100; m++;
        }
    }
    if (nearest == 0xFFFF) {
        effect(OT_PUFF, P->x + (s16)((ca * (s16)(hitd >> 4)) >> 4), P->y + (s16)((sa * (s16)(hitd >> 4)) >> 4), 10);
        if ((rand8() & 3) == 0) sfx(SFX_PUFF, p);
    }
}

static void launch(u8 p, u8 type, u8 speed, u8 life)
{
    Player *P = &pl[p];
    Obj *o = new_obj();
    u16 a = P->a;
    s16 ca, sa;
    if (!o) return;
    if (type == OT_FLAME) a = (a + (rand8() & 15) - 8) & 1023;
    ca = sin8[(a + 256) & 1023]; sa = sin8[a & 1023];
    o->type = type;
    o->owner = p;
    o->dmg = w_dmg[P->weapon];
    o->timer = life;
    o->vx = (ca * speed) >> 8;
    o->vy = (sa * speed) >> 8;
    o->x = P->x + (ca >> 2);
    o->y = P->y + (sa >> 2);
    if (cell(o->x, o->y)) {
        o->x = P->x; o->y = P->y;
        if (type == OT_ROCKET || type == OT_GRENADE || type == OT_BFGBALL) explode(o, type == OT_BFGBALL ? 0x300 : 0x200);
        else o->type = OT_NONE;
    }
}

static void fire(u8 p)
{
    Player *P = &pl[p];
    u8 w = P->weapon;
    if (w != W_PISTOL && rules != R_INSTAGIB) {
        if (P->ammo[w] < w_use[w]) { sfx(SFX_EMPTY, p); select_best_weapon(p); return; }
        P->ammo[w] -= w_use[w];
    }
    P->cool = rules == R_INSTAGIB ? 45 : w_cool[w];
    if (shield[p]) shield[p] = 0;
    P->wframe = 1;
    P->attack_t = 8;
    sfx(w_sfx[w], p);
    switch (w) {
    case W_PLASMA:  launch(p, OT_PLASMA, 0x30, 70); break;
    case W_GREN:    launch(p, OT_GRENADE, 0x1A, 80); break;
    case W_ROCKET:  launch(p, OT_ROCKET, 0x2C, 120); break;
    case W_FLAME:   launch(p, OT_FLAME, 0x1C, 22); break;
    case W_BFG:     launch(p, OT_BFGBALL, 0x22, 150); break;
    default:        hitscan(p, w); break;
    }
    if (w != W_PISTOL && rules != R_INSTAGIB && P->ammo[w] < w_use[w]) select_best_weapon(p);
}

/* 6-button pads: X = close range (pistol, shotguns, flamer), Y = automatic
   (rifle, minigun, plasma), Z = heavy (grenades, rockets, rail, BFG); each press
   cycles through the owned weapons of that group */
static const u8 grp_w[3][4] = { { W_PISTOL, W_SHOTGUN, W_SSG, W_FLAME },
                                { W_RIFLE, W_MINIGUN, W_PLASMA, 0xFF },
                                { W_GREN, W_ROCKET, W_RAIL, W_BFG } };

static void group_weapon(u8 p, u8 g)
{
    Player *P = &pl[p];
    u8 k, start = 0, n;
    for (k = 0; k < 4; k++) if (grp_w[g][k] == P->weapon) start = k + 1;
    for (n = 0; n < 4; n++) {
        u8 w = grp_w[g][(start + n) & 3];
        if (w != 0xFF && weapon_ammo_ok(P, w)) {
            if (w != P->weapon) { set_weapon(p, w); sfx(SFX_SELECT, p); }
            return;
        }
    }
}

/* ------------------------------------------------------------ objects */
static void projectile_tick(Obj *o)
{
    u8 t, q;
    for (t = 0; t < tn; t++) {
        u16 nx = o->x + o->vx, ny = o->y + o->vy;
        u8 big = o->type == OT_ROCKET || o->type == OT_GRENADE || o->type == OT_BFGBALL;
        u16 rad = o->type == OT_BFGBALL ? 0x300 : 0x200;
        if (o->type == OT_GRENADE) {
            u8 b = 0;
            if (cell(nx, o->y)) { o->vx = -o->vx + (o->vx >> 2); b = 1; } else o->x = nx;
            if (cell(o->x, ny)) { o->vy = -o->vy + (o->vy >> 2); b = 1; } else o->y = ny;
            if (b) sfx(SFX_BOUNCE, o->owner);
            if ((o->timer & 7) == 0) { o->vx -= o->vx >> 3; o->vy -= o->vy >> 3; }
        } else if (cell(nx, ny)) {
            if (big) explode(o, rad);
            else if (o->type == OT_PLASMA) { o->type = OT_SPARK; o->timer = 10; }
            else o->type = OT_NONE;
            return;
        } else {
            o->x = nx; o->y = ny;
        }
        o->anim++;
        for (q = 0; q < nplayers; q++) {
            Player *Q = &pl[q];
            s16 dx, dy;
            if (Q->dead || (q == o->owner && o->anim < 12)) continue;
            dx = (s16)(Q->x - o->x); dy = (s16)(Q->y - o->y);
            if (dx > -0x48 && dx < 0x48 && dy > -0x48 && dy < 0x48) {
                dmg_sx = o->x - o->vx * 4; dmg_sy = o->y - o->vy * 4;
                if (big) {
                    damage(q, o->owner, o->dmg >> 2);
                    explode(o, rad);
                } else {
                    damage(q, o->owner, o->dmg);
                    if (o->type == OT_PLASMA) { o->type = OT_SPARK; o->timer = 10; }
                    else o->type = OT_NONE;
                }
                return;
            }
        }
        if (--o->timer == 0) {
            if (o->type == OT_GRENADE) explode(o, rad);
            else o->type = OT_NONE;
            return;
        }
    }
}

static void pickup(Player *P, u8 p, Obj *o)
{
    u8 t = o->type, took = 0;
    if (t == OT_MEDKIT) {
        if (P->health < 100) { P->health = P->health > 75 ? 100 : P->health + 25; took = 1; }
    } else if (t == OT_ARMOR) {
        if (P->armor < 100) { P->armor = P->armor > 50 ? 100 : P->armor + 50; took = 4; }
    } else if (t == OT_AMMO) {
        u8 w;
        for (w = 1; w < NWEAPONS; w++)
            if ((P->owned & (1 << w)) && P->ammo[w] < w_max[w]) {
                u16 v = P->ammo[w] + w_box[w];
                P->ammo[w] = v > w_max[w] ? w_max[w] : v;
                took = 1;
            }
    } else if (t <= OT_W_BFG) {
        u8 w = t - OT_W_SHOTGUN + W_SHOTGUN;
        u16 mask = 1 << w;
        if (weapon_stay && (P->owned & mask)) return;      /* stays for the others */
        if (!(P->owned & mask) || P->ammo[w] < w_max[w]) {
            u16 v = P->ammo[w] + ((P->owned & mask) ? w_pick[w] >> 1 : w_pick[w]);
            P->ammo[w] = v > w_max[w] ? w_max[w] : v;
            if (!(P->owned & mask)) {
                P->owned |= mask;
                set_weapon(p, w);
                message(p, MSG_GOT, w);
            }
            took = 2;
        }
    } else {
        P->power = 1200;
        message(p, MSG_POWER, 0);
        took = 3;
        sfx(SFX_POWER, p);
    }
    if (!took) return;
    if (took != 3) sfx(took == 2 ? SFX_WEAPON : took == 4 ? SFX_ARMOR : SFX_PICK, p);
    if (vmode && p == 0 && flash_kind != FLASH_HIT) { flash_t = 6; flash_kind = FLASH_PICK; }
    if (took == 2 && weapon_stay) return;
    o->state = 1;
    o->timer = t == OT_POWER ? 2400 : (t >= OT_W_SHOTGUN ? 900 : 600);
}

static u8 pcx[MAXPL], pcy[MAXPL];

static void item_tick(Obj *o)
{
    u8 p, ox, oy;
    if (o->state) {
        if (o->timer > tn) o->timer -= tn;
        else { o->state = 0; effect(OT_TFOG, o->x, o->y, 16); }
        return;
    }
    ox = o->x >> 8; oy = o->y >> 8;
    for (p = 0; p < nplayers; p++) {
        Player *P;
        s16 dx, dy;
        if ((u8)(pcx[p] - ox + 1) > 2 || (u8)(pcy[p] - oy + 1) > 2) continue;
        P = &pl[p];
        dx = (s16)(P->x - o->x); dy = (s16)(P->y - o->y);
        if (dx > -PICK_R && dx < PICK_R && dy > -PICK_R && dy < PICK_R) {
            pickup(P, p, o);
            if (o->state) return;
        }
    }
}

/* ------------------------------------------------------------ players */
static void player_tick(u8 p)
{
    Player *P = &pl[p];
    u8 keys, press, n = tn;
    s16 ca, sa;
    if (P->cpu) {
        keys = bot_keys(p);
        press = keys & ~P->prev;
    } else {
        keys = pad_held[p];
        press = pad_press[p];
        pad_press[p] = 0;
        keys |= press & K_FIRE;
    }
    P->prev = keys;
    P->keys = keys;
    if (P->msg_t) { P->msg_t = dec_sat(P->msg_t, n); if (!P->msg_t) P->msg = MSG_NONE; }
    P->attack_t = dec_sat(P->attack_t, n);
    P->pain_t = dec_sat(P->pain_t, n);
    P->ouch = dec_sat(P->ouch, n);
    P->grin = dec_sat(P->grin, n);
    if (P->power) P->power = P->power > n ? P->power - n : 0;
    if (P->dead) {
        u16 d = (u16)P->dead + n;
        P->dead = d > 250 ? 250 : (u8)d;
        if (rules == R_LMS && lives[p] <= 0) return;       /* out of the match */
        if ((P->dead > 45 && (press & K_FIRE)) || P->dead >= 240) {
            spawn_player(p, 1);
            sfx(SFX_RESPAWN, p);
            message(p, MSG_RESPAWN, 0);
            P->msg_t = 60;
        }
        return;
    }
    if (P->cool) {
        P->cool = dec_sat(P->cool, n);
        {
            u8 e = w_cool[P->weapon] - P->cool;
            if (w_cool[P->weapon] < 8) P->wframe = P->cool ? 1 + (tickno >> 1 & 1) : 0;
            else P->wframe = e < 4 ? 1 : e < 8 ? 2 : 0;
        }
    }
    if (press & K_NEXT) {
        if (!P->cpu && rules != R_INSTAGIB) next_weapon(p);
    }
    if (!P->cpu && pad_grp[p] && rules != R_INSTAGIB) {
        u8 g = pad_grp[p];
        pad_grp[p] = 0;
        group_weapon(p, (g & 1) ? 0 : (g & 2) ? 1 : 2);
    }
    mover = p;
    if (keys & K_STRAFE) {
        s16 rx = (sin8[(P->a + 512) & 1023] * 3) >> 6;
        s16 ry = (sin8[(P->a + 256) & 1023] * 3) >> 6;
        rx *= n; ry *= n;
        if (keys & K_LEFT) try_move(&P->x, &P->y, -rx, -ry, PRAD);
        if (keys & K_RIGHT) try_move(&P->x, &P->y, rx, ry, PRAD);
    } else {
        if (keys & K_LEFT) P->a = (P->a - 7 * n) & 1023;
        if (keys & K_RIGHT) P->a = (P->a + 7 * n) & 1023;
    }
    ca = sin8[(P->a + 256) & 1023];
    sa = sin8[P->a & 1023];
    if (keys & (K_UP | K_DOWN)) {
        s16 mx = ((ca * 3) >> 6) * n, my = ((sa * 3) >> 6) * n;
        if (keys & K_DOWN) { mx = -mx; my = -my; }
        try_move(&P->x, &P->y, mx, my, PRAD);
    }
    if (keys & (K_UP | K_DOWN | K_LEFT | K_RIGHT)) {
        P->anim += n;
        P->bob = (tickno >> 2) & 3;
        if (P->bob == 3) P->bob = 1;
    }
    mover = 0xFF;
    if ((keys & K_FIRE) && !P->cool) fire(p);
}

void game_tick(u8 n)
{
    u8 i;
    Obj *o;
    tn = n;
    tickno += n;
    for (i = 0; i < nplayers; i++) {
        shield[i] = dec_sat(shield[i], n);
        hit_t[i] = dec_sat(hit_t[i], n);
        shake[i] = dec_sat(shake[i], n);
    }
    flash_t = dec_sat(flash_t, n);
    if (time_left && !game_result) {
        if (time_left > n) time_left -= n;
        else {
            /* time up: the single highest score wins, a tie goes to sudden death */
            s8 best = -128;
            u8 nbest = 0, who = 0;
            time_left = 0;
            for (i = 0; i < nplayers; i++) {
                if (pl[i].frags > best) { best = pl[i].frags; nbest = 1; who = i; }
                else if (pl[i].frags == best) nbest++;
            }
            if (nbest == 1) game_result = who + 1;
            else {
                sudden_death = 1;
                for (i = 0; i < nplayers; i++) message(i, MSG_SUDDEN, 0);
                sfx(SFX_POWER, 0);
            }
        }
    }
    for (i = 0; i < nplayers; i++) player_tick(i);
    for (i = 0; i < nplayers; i++) {
        pcx[i] = pl[i].dead ? 0x80 : pl[i].x >> 8;
        pcy[i] = pl[i].dead ? 0x80 : pl[i].y >> 8;
    }
    for (i = 0, o = objs; i < MAXOBJ; i++, o++) {
        u8 t = o->type;
        if (t == OT_NONE) continue;
        if (t <= OT_LAST_ITEM) item_tick(o);
        else if (t <= OT_LAST_PROJ) projectile_tick(o);
        else {
            if (o->timer > n) o->timer -= n;
            else o->type = OT_NONE;
        }
    }
}
