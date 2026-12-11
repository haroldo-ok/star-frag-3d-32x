/* bot.c - the CPU opponents.  A bot produces pad bits, so it moves, turns and
 * fires under exactly the same rules as a human player.  Ported from the MD
 * edition; with up to four players each bot keeps its own state and hunts the
 * nearest live opponent (the one it can see, if any). */
#include "game.h"

typedef struct {
    u16 last_x, last_y;
    u8 stuck_t, turn_t, turn_dir, strafe_t, think, vis, seen;
    u8 target;
    u16 seen_at;
    u16 bfs_target;
    u8 bfs_age;
    u16 camp_cell;          /* camper: where its big gun lies */
    u8 look_t;
    u8 dist[1024];
} Bot;

static Bot bots[MAXPL];
static u16 bfs_q[1024];

/*                                 EASY NORMAL HARD */
static const u8 skill_react[3] = { 50,  22,    8 };
static const u8 skill_cone[3]  = { 0x14, 0x30, 0x48 };
static const u8 skill_strafe[3] = { 0, 1, 1 };

/* personalities (MD edition): weapon preference, items to fetch first */
static const u8 style_pref[NBOTSTYLES][NWEAPONS] = {
    { W_BFG, W_RAIL, W_ROCKET, W_SSG, W_PLASMA, W_MINIGUN, W_RIFLE, W_SHOTGUN, W_FLAME, W_GREN, W_PISTOL },
    { W_BFG, W_ROCKET, W_RAIL, W_GREN, W_PLASMA, W_MINIGUN, W_RIFLE, W_SSG, W_SHOTGUN, W_FLAME, W_PISTOL },
    { W_SSG, W_SHOTGUN, W_FLAME, W_MINIGUN, W_PLASMA, W_ROCKET, W_BFG, W_RIFLE, W_GREN, W_RAIL, W_PISTOL },
    { W_RAIL, W_RIFLE, W_PLASMA, W_ROCKET, W_MINIGUN, W_BFG, W_SSG, W_SHOTGUN, W_GREN, W_FLAME, W_PISTOL },
};
static const u8 style_seek[NBOTSTYLES][3] = {
    { 0xFF, 0xFF, 0xFF },
    { OT_W_BFG, OT_W_ROCKET, OT_W_RAIL },        /* camper: grab the big gun, then guard its spot */
    { OT_W_SSG, OT_W_SHOTGUN, OT_W_FLAME },      /* rusher: close-range guns */
    { OT_W_RAIL, OT_W_RIFLE, OT_W_PLASMA },      /* sniper: long-range guns */
};

void bot_reset(void)
{
    u8 p;
    for (p = 0; p < MAXPL; p++) {
        Bot *B = &bots[p];
        B->bfs_target = 0xFFFF;
        B->seen = 0; B->turn_t = 0; B->stuck_t = 0;
        B->think = p;               /* spread the line-of-sight checks over frames */
        B->target = p == 0 ? 1 : 0;
        B->camp_cell = 0xFFFF;
        B->look_t = 0;
    }
}

static void bfs(Bot *B, u16 t)
{
    u16 i, head = 0, tail = 0;
    u8 *dist = B->dist;
    for (i = 0; i < 1024; i++) dist[i] = 0xFF;
    B->bfs_target = t;
    B->bfs_age = 0;
    if (map[t]) return;
    dist[t] = 0;
    bfs_q[tail++] = t;
    while (head != tail) {
        u16 c = bfs_q[head++];
        u8 d = dist[c] + 1;
        if (d == 0xFF) d = 0xFE;
        if (!map[c - 1] && dist[c - 1] == 0xFF) { dist[c - 1] = d; bfs_q[tail++] = c - 1; }
        if (!map[c + 1] && dist[c + 1] == 0xFF) { dist[c + 1] = d; bfs_q[tail++] = c + 1; }
        if (c >= 32 && !map[c - 32] && dist[c - 32] == 0xFF) { dist[c - 32] = d; bfs_q[tail++] = c - 32; }
        if (c + 32 < 1024 && !map[c + 32] && dist[c + 32] == 0xFF) { dist[c + 32] = d; bfs_q[tail++] = c + 32; }
    }
}

static u16 cell_of(u16 x, u16 y) { return (((y >> 8) & 31) << 5) | ((x >> 8) & 31); }

/* nearest wanted item still lying around (weapon not owned yet); for a camper
   the spot of its big gun once it has it */
static u16 goal_cell(Bot *B, Player *P)
{
    u8 k, j;
    u16 best = 0xFFFF, bd = 0xFFFF;
    const u8 *want = style_seek[bot_style];
    if (want[0] == 0xFF || rules == R_INSTAGIB || rules == R_PISTOLS) return 0xFFFF;
    for (k = 0; k < MAXOBJ; k++) {
        Obj *o = &objs[k];
        for (j = 0; j < 3; j++)
            if (o->type == want[j]) {
                u8 w = o->type - OT_W_SHOTGUN + W_SHOTGUN;
                u16 d;
                if (P->owned & (1 << w)) {
                    if (bot_style == B_CAMPER && B->camp_cell == 0xFFFF) B->camp_cell = cell_of(o->x, o->y);
                    continue;
                }
                if (o->state) continue;
                d = approx_dist((s16)(o->x - P->x), (s16)(o->y - P->y));
                if (d < bd) { bd = d; best = cell_of(o->x, o->y); }
            }
    }
    if (best == 0xFFFF && bot_style == B_CAMPER) return B->camp_cell;
    return best;
}

static void next_step(Bot *B, Player *P, u16 *gx, u16 *gy)
{
    u8 *dist = B->dist;
    u16 c = cell_of(P->x, P->y), best = c;
    u8 bd = dist[c];
    if (dist[c - 1] < bd) { bd = dist[c - 1]; best = c - 1; }
    if (dist[c + 1] < bd) { bd = dist[c + 1]; best = c + 1; }
    if (c >= 32 && dist[c - 32] < bd) { bd = dist[c - 32]; best = c - 32; }
    if (c + 32 < 1024 && dist[c + 32] < bd) { bd = dist[c + 32]; best = c + 32; }
    *gx = ((best & 31) << 8) | 0x80;
    *gy = ((best >> 5) << 8) | 0x80;
}

static u8 steer(Player *P, u16 x, u16 y, u8 *ahead)
{
    s16 depth, lat;
    project(P->a, x - P->x, y - P->y, &depth, &lat);
    *ahead = depth > 0 && (lat < 0 ? -lat : lat) < skill_cone[bot_skill] + (depth >> 3);
    if (depth <= 0) return lat >= 0 ? K_RIGHT : K_LEFT;
    if (lat > (depth >> 4) + 8) return K_RIGHT;
    if (lat < -(depth >> 4) - 8) return K_LEFT;
    return 0;
}

/* nearest live opponent, preferring one in line of sight */
static void pick_target(u8 p, Bot *B)
{
    Player *P = &pl[p];
    u8 q, best = B->target, bvis = 0;
    u16 bd = 0xFFFF;
    for (q = 0; q < nplayers; q++) {
        Player *O = &pl[q];
        u16 d;
        u8 v;
        if (q == p || O->dead) continue;
        d = approx_dist((s16)(O->x - P->x), (s16)(O->y - P->y));
        v = los(P->x, P->y, O->x, O->y);
        if ((v && !bvis) || (v == bvis && d < bd)) { bd = d; best = q; bvis = v; }
    }
    B->target = best;
    B->vis = bvis && !pl[best].dead;
}

u8 bot_keys(u8 p)
{
    Player *P = &pl[p], *O;
    Bot *B = &bots[p];
    u8 keys = 0, ahead;
    u16 d, gx, gy;
    if (P->dead) { B->bfs_target = 0xFFFF; return (P->dead > 70 && (P->dead & 8)) ? K_FIRE : 0; }
    if (B->bfs_age < 255) B->bfs_age++;
    if (++B->think >= 4) {
        B->think = 0;
        pick_target(p, B);
        select_weapon_pref(p, style_pref[bot_style]);
    }
    O = &pl[B->target];
    if (O->dead) B->vis = 0;
    d = approx_dist((s16)(O->x - P->x), (s16)(O->y - P->y));
    if (B->vis) {
        keys = steer(P, O->x, O->y, &ahead);
        if (!B->seen) { B->seen = 1; B->seen_at = vbl_count; }
        if (B->seen == 1 && (u16)(vbl_count - B->seen_at) > skill_react[bot_skill]) B->seen = 2;
        if (ahead && B->seen == 2) keys |= K_FIRE;
        switch (bot_style) {
        case B_RUSHER:                    /* always closes in */
            if (d > 0x100) keys |= K_UP;
            break;
        case B_SNIPER:                    /* keeps its distance */
            if (d < 0x500) keys |= K_DOWN;
            else if (d > 0x900) keys |= K_UP;
            break;
        case B_CAMPER:                    /* holds its ground */
            if (d < 0x200) keys |= K_DOWN;
            break;
        default:
            if (d > 0x380) keys |= K_UP;
            else if (d < 0x180 && P->weapon != W_FLAME && P->weapon != W_SSG && P->weapon != W_SHOTGUN) keys |= K_DOWN;
            else if (P->weapon == W_FLAME || P->weapon == W_SSG) keys |= K_UP;
        }
        if (++B->strafe_t > 90) B->strafe_t = 0;
        if (skill_strafe[bot_skill] && ahead && B->strafe_t > 50)
            keys = (keys & ~(K_LEFT | K_RIGHT)) | K_STRAFE | (B->strafe_t > 70 ? K_LEFT : K_RIGHT);
    } else {
        u16 t;
        B->seen = 0;
        t = cell_of(O->x, O->y);
        if (O->dead && B->bfs_target != 0xFFFF) t = B->bfs_target;
        {
            u16 g = goal_cell(B, P);
            if (g != 0xFFFF) {
                t = g;
                /* a camper at its spot looks around instead of walking */
                if (bot_style == B_CAMPER && g == B->camp_cell && cell_of(P->x, P->y) == g) {
                    if (++B->look_t > 40) B->look_t = 0;
                    B->last_x = P->x; B->last_y = P->y;
                    return B->look_t < 20 ? K_RIGHT : 0;
                }
            }
        }
        if (B->bfs_target == 0xFFFF || (t != B->bfs_target && (B->bfs_age > 20 || !B->dist[cell_of(P->x, P->y)]))) bfs(B, t);
        next_step(B, P, &gx, &gy);
        keys = steer(P, gx, gy, &ahead);
        if (ahead || !(keys & (K_LEFT | K_RIGHT))) keys |= K_UP;
        if (B->turn_t) {
            B->turn_t--;
            keys = (keys & ~(K_LEFT | K_RIGHT | K_UP)) | B->turn_dir | K_DOWN;
        }
    }
    if ((keys & K_UP) && approx_dist((s16)(P->x - B->last_x), (s16)(P->y - B->last_y)) < 2) {
        if (++B->stuck_t > 6) {
            B->stuck_t = 0;
            B->turn_t = 12 + (rand8() & 31);
            B->turn_dir = (rand8() & 1) ? K_LEFT : K_RIGHT;
        }
    } else B->stuck_t = 0;
    B->last_x = P->x; B->last_y = P->y;
    return keys;
}
