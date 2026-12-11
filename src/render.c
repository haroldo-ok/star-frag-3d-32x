/* render.c - the 32X software renderer.
 *
 * A view is 152 px wide (split screen) or 304 px (one human against the CPU).
 * Rays are 2-px columns (high detail) or 4-px columns (low detail), written to
 * the framebuffer as one or two 16-bit words per row (the colour map is stored
 * with each entry doubled).  Rows are drawn at full vertical resolution.
 *
 * Work is split into jobs: a job is a range of a view's rays plus a scratch
 * slot.  The master runs the even jobs and the slave the odd ones; the
 * single-player view is two jobs, one half each.
 *
 *   walls    a Lodev-style DDA per column over the 32 x 32 map, with full
 *            64 x 64 textures (the MD edition could only mirror the top half)
 *   floors   row by row: one distance per row, the texel position steps
 *            linearly across the columns.  The eye is at half wall height, so
 *            the ceiling row mirrored about the horizon hits the very same
 *            (u, v): one texel walk feeds both planes.  Open-sky arenas sample
 *            a 512-column panorama by view angle instead of a ceiling.
 *   lighting every arena has a 32-level colour map (tools/build_assets.py)
 *            that fades towards its fog colour.  Walls and sprites pick a
 *            level from their distance, floors from their row; walls facing
 *            north/south are a little darker (this replaces the MD edition's
 *            separate dark textures).  The colour map is stored with each
 *            entry doubled (two pixels per word).
 *   sprites  stored once at their largest size and scaled here, clipped per
 *            column against the wall depth buffer.
 *
 * Views are independent: the master draws views 0 (and 2), the slave views 1
 * (and 3), straight into disjoint parts of the uncached framebuffer.
 */
#include "render.h"
#ifdef RENDER_DEBUG
#include <stdio.h>
#endif

#define TEX 64

RenderFrame rframe;
u8 *fb_base;

/* ---- arena data copied to SDRAM (cached, faster than the cartridge) */
static u8 tex_walls[7][TEX * TEX] __attribute__((aligned(16)));
static u8 tex_floor[TEX * TEX] __attribute__((aligned(16)));
static u8 tex_ceil[TEX * TEX] __attribute__((aligned(16)));
static u16 cmap16[32 * 256] __attribute__((aligned(16)));
static const u8 *sky;               /* ROM, SKY_W x SKY_H column-major, or 0 */
static u8 has_ceil;

/* ---- per job slot scratch, indexed by ray (a slot is used by one CPU only) */
static u32 zbuf[MAXPL][MAXRAYS];
static s16 halfh[MAXPL][MAXRAYS];
static const u8 *skyp[MAXPL][MAXRAYS];
static u32 rowdist[72];             /* Q16 distance of the floor row r below the horizon */
extern const s16 rayang8h[609];     /* tables.c: atan((i - 304) / 2 / FOCAL), 1/8192 turn */

static inline s32 fixmul(s32 a, s32 b)
{
#ifdef __sh__
    s32 lo, hi;
    __asm__("dmuls.l %2,%3\n\tsts mach,%1\n\tsts macl,%0\n\txtrct %1,%0"
            : "=r"(lo), "=&r"(hi) : "r"(a), "r"(b) : "mach", "macl");
    return lo;
#else
    return (s32)(((int64_t)a * b) >> 16);
#endif
}

static inline int light_level(u32 d)
{
    u32 l = (d * 3) >> 17;          /* 1.5 levels per cell */
    return l > 31 ? 31 : (int)l;
}

void render_level(u8 lvl)
{
    const ArenaGfx *A = &arena_tab[lvl];
    int i, k;
    for (k = 0; k < A->nwalls && k < 7; k++) {
        const u32 *s = (const u32 *)A->walls[k];
        u32 *d = (u32 *)tex_walls[k];
        for (i = 0; i < TEX * TEX / 4; i++) d[i] = s[i];
    }
    for (; k < 7; k++)
        for (i = 0; i < TEX * TEX; i++) tex_walls[k][i] = tex_walls[0][i];
    for (i = 0; i < TEX * TEX; i++) tex_floor[i] = A->floor[i];
    has_ceil = A->ceil != 0;
    if (has_ceil)
        for (i = 0; i < TEX * TEX; i++) tex_ceil[i] = A->ceil[i];
    sky = A->sky;
    for (i = 0; i < 32 * 256; i++) {
        u16 c = A->colormap[i];
        cmap16[i] = (u16)(c << 8 | c);
    }
    for (i = 0; i < 72; i++)
        rowdist[i] = ((u32)FOCAL << 16) / (u32)(2 * i + 1);
}

/* ------------------------------------------------------------------ geometry
 * Ray c of a view is centred x2 / 2 px right of the view centre, with
 * x2 = (2c + 1) * cw - w.  Its direction is dir + plane * x2 / (2 FOCAL). */
#define RAY_X2(V, c) ((2 * (s32)(c) + 1) * (V)->cw - (V)->w)

/* ------------------------------------------------------------------ walls */
static void cast_and_draw_walls(const Job *J, const ViewDef *V, s32 posx, s32 posy, s32 dirx, s32 diry)
{
    u16 *fbw = (u16 *)fb_base;
    s16 hz = V->y0 + (V->h >> 1);
    s16 ytop = V->y0, ybot = V->y0 + V->h;
    int c, wide = V->cw == 4;
    u32 *zb = zbuf[J->slot];
    s16 *hh = halfh[J->slot];
    for (c = J->c0; c < J->c1; c++) {
        s32 k = RAY_X2(V, c);
        s32 rdx = dirx - diry * k / (2 * FOCAL);
        s32 rdy = diry + dirx * k / (2 * FOCAL);
        s32 mx = posx >> 16, my = posy >> 16;
        u32 fx = ((u32)posx >> 8) & 255, fy = ((u32)posy >> 8) & 255;
        u32 ax = rdx < 0 ? -rdx : rdx, ay = rdy < 0 ? -rdy : rdy;
        u32 ddx, ddy, sdx, sdy, perp;
        s32 sx, sy;
        int side, m;
        if (ax < 0x200) ax = 0x200;
        if (ay < 0x200) ay = 0x200;
        ddx = 0xFFFFFFFFu / ax;
        ddy = 0xFFFFFFFFu / ay;
        if (rdx < 0) { sx = -1; sdx = (fx * ddx) >> 8; } else { sx = 1; sdx = ((256 - fx) * ddx) >> 8; }
        if (rdy < 0) { sy = -32; sdy = (fy * ddy) >> 8; } else { sy = 32; sdy = ((256 - fy) * ddy) >> 8; }
        {
            int cellidx = (my << 5) | mx;
            for (;;) {
                if (sdx < sdy) { cellidx += sx; sdx += ddx; side = 0; }
                else { cellidx += sy; sdy += ddy; side = 1; }
                cellidx &= 1023;
                m = map[cellidx];
                if (m) break;
            }
        }
        perp = side ? sdy - ddy : sdx - ddx;
        if (perp < 0x1000) perp = 0x1000;
        zb[c] = perp;
        {
            s32 h2 = (s32)(((u32)FOCAL << 15) / perp);      /* half wall height, px */
            s32 y0, y1, u, wx;
            u32 step, tv;
            const u8 *tex;
            const u16 *cm;
            u16 *dst;
            int lvl;
            hh[c] = (s16)(h2 > 200 ? 200 : h2);
            if (side == 0) {
                wx = posy + fixmul((s32)perp, rdy);
                u = ((u32)wx >> 10) & 63;
                if (rdx < 0) u = 63 - u;
            } else {
                wx = posx + fixmul((s32)perp, rdx);
                u = ((u32)wx >> 10) & 63;
                if (rdy > 0) u = 63 - u;
            }
            tex = tex_walls[(m >= 1 && m <= 7) ? m - 1 : 0] + (u << 6);
            lvl = light_level(perp) + (side ? 3 : 0);
            if (lvl > 31) lvl = 31;
            cm = cmap16 + (lvl << 8);
            step = (perp * 64) / FOCAL;                     /* texels per row, Q16 */
            y0 = hz - h2; y1 = hz + h2;
            if (y0 < ytop) y0 = ytop;
            if (y1 > ybot) y1 = ybot;
            /* texel row at the centre of screen row y: 32 + (y + 0.5 - hz) * step */
            tv = (u32)((32 << 16) + (s32)(2 * (y0 - hz) + 1) * (s32)(step >> 1));
            dst = fbw + y0 * (SCREEN_W / 2) + ((V->x0 + c * V->cw) >> 1);
            if (wide) {
                for (; y0 < y1; y0++) {
                    u16 w = cm[tex[(tv >> 16) & 63]];
                    dst[0] = w; dst[1] = w;
                    tv += step;
                    dst += SCREEN_W / 2;
                }
            } else {
                for (; y0 < y1; y0++) {
                    *dst = cm[tex[(tv >> 16) & 63]];
                    tv += step;
                    dst += SCREEN_W / 2;
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ floors, ceilings, sky */
static void draw_planes(const Job *J, const ViewDef *V, s32 posx, s32 posy, s32 dirx, s32 diry, u16 ang)
{
    u16 *fbw = (u16 *)fb_base;
    s16 hz = V->y0 + (V->h >> 1);
    int half = V->h >> 1, r, c, c0 = J->c0, c1 = J->c1, wide = V->cw == 4;
    s16 *hh = halfh[J->slot];
    int minh = 999;
    const u8 **sp = skyp[J->slot];
    /* the first ray of the job and the change per ray (Q16) */
    s32 k0 = RAY_X2(V, c0);
    s32 rdx0 = dirx - diry * k0 / (2 * FOCAL);
    s32 rdy0 = diry + dirx * k0 / (2 * FOCAL);
    s32 drdx = -diry * V->cw / FOCAL, drdy = dirx * V->cw / FOCAL;
    int xw = V->cw >> 1;                      /* words per ray */
    for (c = c0; c < c1; c++) if (hh[c] < minh) minh = hh[c];
    if (!has_ceil && sky) {
        /* sky column per ray, from the ray's angle (1/8192 turn units) */
        for (c = c0; c < c1; c++) {
            s32 a8 = (s32)ang * 8 + rayang8h[RAY_X2(V, c) + 304];
            u32 col = ((u32)a8 >> 4) & (SKY_W - 1);
            sp[c] = sky + col * SKY_H + (SKY_H - 1);
        }
    }
    for (r = minh; r < half; r++) {
        u32 rd = rowdist[r];
        s32 fxp = posx + fixmul((s32)rd, rdx0), fyp = posy + fixmul((s32)rd, rdy0);
        s32 dfx = fixmul((s32)rd, drdx), dfy = fixmul((s32)rd, drdy);
        const u16 *cm = cmap16 + (light_level(rd) << 8);
        u16 *fl = fbw + (hz + r) * (SCREEN_W / 2) + ((V->x0 + c0 * V->cw) >> 1);
        u16 *cl = fbw + (hz - 1 - r) * (SCREEN_W / 2) + ((V->x0 + c0 * V->cw) >> 1);
        /* unsigned: the SH-2 has no barrel shifter, and GCC turns signed
           shifts by 6..10 into library calls */
        u32 ux = (u32)fxp, uy = (u32)fyp, dux = (u32)dfx, duy = (u32)dfy;
        const s16 *h = hh + c0;
        const u8 **spc = sp + c0;
        int n = c1 - c0;
        if (has_ceil) {
            for (c = 0; c < n; c++) {
                if (h[c] <= r) {
                    u32 t = ((uy >> 4) & (63 << 6)) | ((ux >> 10) & 63);
                    u16 f = cm[tex_floor[t]], e = cm[tex_ceil[t]];
                    fl[0] = f; cl[0] = e;
                    if (wide) { fl[1] = f; cl[1] = e; }
                }
                fl += xw; cl += xw;
                ux += dux; uy += duy;
            }
        } else {
            const u16 *cs = cmap16;
            for (c = 0; c < n; c++) {
                if (h[c] <= r) {
                    u32 t = ((uy >> 4) & (63 << 6)) | ((ux >> 10) & 63);
                    u16 f = cm[tex_floor[t]], e = sky ? cs[spc[c][-r]] : 0;
                    fl[0] = f; cl[0] = e;
                    if (wide) { fl[1] = f; cl[1] = e; }
                }
                fl += xw; cl += xw;
                ux += dux; uy += duy;
            }
        }
    }
}

/* ------------------------------------------------------------------ sprites */
/* per object type: z lift in 1/64 of the half wall height (MD edition) */
static const u8 type_z[NOBJTYPES] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,   /* items */
                                      40, 8, 44, 30, 36,                          /* projectiles */
                                      10, 44, 44, 0, 50 };                        /* effects */
/* emissive things ignore distance lighting */
static const u8 type_bright[NOBJTYPES] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
                                           1, 0, 1, 1, 1,
                                           1, 0, 1, 1, 0 };

#define NVIS 24
typedef struct { const SprImg *img; s32 depth; s16 cx, bot; u32 scale, istep; u8 flip, bright; } Vis;
static Vis vis[MAXPL][NVIS];
static u8 nvis[MAXPL];

static void consider(u8 slot, const ViewDef *V, const Player *P, u16 va, s16 dx, s16 dy, u8 g, u8 z, u8 flip, u8 bright)
{
    s32 ca = sin14[(va + 256) & 1023], sa = sin14[va & 1023];
    /* camera space, Q16 cells (dx, dy are 8.8) */
    s32 depth = ((s32)dx * ca + (s32)dy * sa) / 64;
    s32 lat = ((s32)dy * ca - (s32)dx * sa) / 64;
    s32 sx, hq8, scale, istep, halfw;
    const SprImg *img = &spr_tab[g];
    Vis *e;
    int j, n;
    if (depth < 0x3000) return;
    sx = (lat * FOCAL) / depth;
    hq8 = (s32)(((u32)FOCAL << 23) / (u32)depth);
    scale = ((hq8 << 8) / img->refhh) << 8;
    istep = ((s32)img->refhh << 16) / hq8;
    if (!scale) return;
    halfw = (V->w >> 1) + ((img->w * scale) >> 16) + 8;
    if (sx > halfw || sx < -halfw) return;                     /* outside the view */
    n = nvis[slot];
    if (n == NVIS) {
        if (vis[slot][0].depth >= depth) return;          /* list is far to near: drop the farthest */
        for (j = 0; j < NVIS - 1; j++) vis[slot][j] = vis[slot][j + 1];
        n = NVIS - 1;
    } else nvis[slot]++;
    for (j = n; j > 0 && vis[slot][j - 1].depth < depth; j--) vis[slot][j] = vis[slot][j - 1];
    e = &vis[slot][j];
    e->img = img;
    e->depth = depth;
    e->cx = V->x0 + (V->w >> 1) + sx;
    {
        s32 hh = hq8 >> 8;
        s32 b = V->y0 + (V->h >> 1) + hh - ((z * hh) >> 6);
        e->bot = (s16)(b > 400 ? 400 : b);
    }
    e->scale = scale;
    e->istep = istep;
    e->flip = flip;
    e->bright = bright;
}

static u8 abs8(s16 v) { v = v < 0 ? -v : v; v >>= 4; return v > 255 ? 255 : (u8)v; }

/* which of the 8 Doom rotations of player o the viewer at (vx,vy) sees */
static u8 rotation(const Player *o, u16 vx, u16 vy)
{
    s16 f, r;
    u8 af, ar, s;
    project(o->a, vx - o->x, vy - o->y, &f, &r);
    af = abs8(f); ar = abs8(r);
    if ((u16)ar * 106 < (u16)af * 44) s = f >= 0 ? 0 : 4;
    else if ((u16)af * 106 < (u16)ar * 44) s = r >= 0 ? 2 : 6;
    else if (f >= 0) s = r >= 0 ? 1 : 7;
    else s = r >= 0 ? 3 : 5;
    return (8 - s) & 7;
}

u8 player_graphic(const Player *o, u8 rot, u8 *flip)
{
    u8 base = G_SKIN0 + o->skin * NSKINGFX;
    *flip = 0;
    if (o->dead) {
        u8 d = o->dead;
        return base + (d < 6 ? 12 : d < 12 ? 13 : d < 18 ? 14 : 15);
    }
    if (rot == 0 && o->attack_t) return base + 10;
    if (o->pain_t && (rot == 0 || rot == 1 || rot == 7)) return base + 11;
    if (rot > 4) { *flip = 1; rot = 8 - rot; }
    return base + rot + (((o->anim >> 3) & 1) ? 5 : 0);
}

static u8 obj_graphic(const Obj *o, u16 frame)
{
    switch (o->type) {
    case OT_PLASMA: return G_PLASMA;
    case OT_GRENADE: return G_GRENADE;
    case OT_ROCKET: return G_ROCKET;
    case OT_FLAME: return o->timer > 12 ? G_FLAME0 : G_FLAME1;
    case OT_BFGBALL: return G_BFGBALL;
    case OT_EXPLO: return o->timer > 12 ? G_EXPLO0 : o->timer > 6 ? G_EXPLO1 : G_EXPLO2;
    case OT_PUFF: return G_PUFF;
    case OT_SPARK: return G_SPARK;
    case OT_TFOG: return o->timer > 12 ? G_TFOG0 : G_TFOG1;
    case OT_BLOOD: return o->timer > 8 ? G_BLOOD0 : G_BLOOD1;
    case OT_POWER: return (frame & 16) ? G_MEGA1 : G_POWER;
    default: return o->type;      /* items 0..12 follow the object types */
    }
}

static void collect(u8 slot, const ViewDef *V, u16 va)
{
    const Player *P = &pl[V->player];
    const Obj *o;
    u8 q, k;
    nvis[slot] = 0;
    for (q = 0; q < nplayers; q++) {
        const Player *O = &pl[q];
        u8 flip, g;
        if (q == V->player) continue;
        if (shield[q] && (rframe.frame & 1)) continue;           /* spawn shield: flicker */
        if (O->dead && O->gib && O->dead > 4) continue;
        g = player_graphic(O, rotation(O, P->x, P->y), &flip);
        consider(slot, V, P, va, O->x - P->x, O->y - P->y, g, 0, flip, 0);
    }
    for (k = 0, o = objs; k < MAXOBJ; k++, o++) {
        u8 t = o->type;
        s16 dx, dy;
        if (t == OT_NONE || o->state) continue;
        dx = o->x - P->x; dy = o->y - P->y;
        if (dx > 0x0E00 || dx < -0x0E00 || dy > 0x0E00 || dy < -0x0E00) continue;
        consider(slot, V, P, va, dx, dy, obj_graphic(o, rframe.frame), type_z[t], 0, type_bright[t]);
    }
}

/* one scaled sprite in ray columns, clipped to the job's rays and the depth buffer */
static void draw_vis(const Job *J, const ViewDef *V, const Vis *e)
{
    const SprImg *s = e->img;
    u16 *fbw = (u16 *)fb_base;
    s32 left = e->cx + ((e->flip ? -(s->left + s->w) : s->left) * (s32)e->scale >> 16);
    s32 y0 = e->bot + (s->top * (s32)e->scale >> 16);
    s32 x1 = left + ((s->w * (s32)e->scale) >> 16);
    s32 cw = V->cw;
    s32 vx0 = V->x0 + J->c0 * cw, vx1 = V->x0 + J->c1 * cw, vy0 = V->y0, vy1 = V->y0 + V->h;
    s32 x, x0 = left;
    const u16 *cm = cmap16 + ((e->bright ? 0 : light_level((u32)e->depth)) << 8);
    const u8 *data = s->data;
    const u32 *zb = zbuf[J->slot];
    int wide = cw == 4;
    if (x0 < vx0) x0 = vx0;
    if (x1 > vx1) x1 = vx1;
    /* snap to the ray grid */
    x0 = V->x0 + ((x0 - V->x0) / cw) * cw;
    for (x = x0; x < x1; x += cw) {
        int c = (x - V->x0) / cw;
        s32 tc, ya, yb, top, len, y;
        u32 tv;
        const u8 *post;
        if (zb[c] < (u32)e->depth) continue;
        tc = (((x + (cw >> 1) - left) * e->istep) >> 16);
        if (tc < 0 || tc >= s->w) continue;
        if (e->flip) tc = s->w - 1 - tc;
        post = data + ((data[tc * 2] << 8) | data[tc * 2 + 1]);
        top = post[0]; len = post[1];
        if (!len) continue;
        ya = y0 + ((top * (s32)e->scale) >> 16);
        yb = y0 + (((top + len) * (s32)e->scale) >> 16);
        if (ya < vy0) ya = vy0;
        if (yb > vy1) yb = vy1;
        if (ya >= yb) continue;
        /* texel row of screen row ya, measured from the post's first texel */
        tv = (u32)(((ya - y0) * e->istep) + (e->istep >> 1)) - ((u32)top << 16);
        post += 2;
        {
            u16 *dst = fbw + ya * (SCREEN_W / 2) + (x >> 1);
            for (y = ya; y < yb; y++) {
                u32 t = tv >> 16;
                if (t < (u32)len) {
                    u8 p = post[t];
                    if (p) { u16 w = cm[p]; dst[0] = w; if (wide) dst[1] = w; }
                }
                tv += e->istep;
                dst += SCREEN_W / 2;
            }
        }
    }
}

/* full-resolution scaled sprite with no depth test: first-person weapons and
 * the menus.  (x, y) is where the image's (left, top) offset is measured from. */
void draw_sprite_1px(const SprImg *s, s16 x, s16 y, u32 scale, u8 flip, s16 cx0, s16 cy0, s16 cx1, s16 cy1)
{
    s32 X0 = x + ((flip ? -(s->left + s->w) : s->left) * (s32)scale >> 16);
    s32 Y0 = y + (s->top * (s32)scale >> 16);
    s32 X1 = X0 + ((s->w * (s32)scale) >> 16);
    u32 istep = (u32)(((u32)1 << 31) / (scale >> 1));
    s32 xx, sx0 = X0;
    const u8 *data = s->data;
    if (!scale) return;
    if (X0 < cx0) X0 = cx0;
    if (X1 > cx1) X1 = cx1;
    for (xx = X0; xx < X1; xx++) {
        s32 tc;
        const u8 *post;
        s32 top, len, ya, yb, yy;
        u32 tv;
        tc = (s32)(((u32)(xx - sx0) * istep + (istep >> 1)) >> 16);
        if (tc < 0 || tc >= s->w) continue;
        if (flip) tc = s->w - 1 - tc;
        post = data + ((data[tc * 2] << 8) | data[tc * 2 + 1]);
        top = post[0]; len = post[1];
        if (!len) continue;
        ya = Y0 + ((top * (s32)scale) >> 16);
        yb = Y0 + (((top + len) * (s32)scale) >> 16);
        if (ya < cy0) ya = cy0;
        if (yb > cy1) yb = cy1;
        if (ya >= yb) continue;
        tv = (u32)((ya - Y0) * istep + (istep >> 1)) - ((u32)top << 16);
        post += 2;
        {
            u8 *dst = fb_base + ya * SCREEN_W + xx;
            for (yy = ya; yy < yb; yy++) {
                u32 t = tv >> 16;
                if (t < (u32)len && post[t]) *dst = post[t];
                tv += istep;
                dst += SCREEN_W;
            }
        }
    }
}

/* ------------------------------------------------------------------ first-person weapon, hit arrows */
static void draw_hand(const ViewDef *V)
{
    const Player *P = &pl[V->player];
    const SprImg *w;
    s16 ox = V->x0 + (V->w >> 1), oy = V->y0 + V->h + P->bob * 2;
    u32 scale;
    u8 f = P->wframe;
    if (P->dead) return;
    if (f) { oy += 2; ox += (rframe.frame & 1); }
    w = &wpn_tab[P->weapon * 3 + f];
    /* the images are the MD's single-player (304 px view) frames, anchored at
       the view's bottom centre; split views use the MD's smaller split size */
    scale = V->w > VIEW_W ? 0x10000u : wpn_split_scale[P->weapon];
    if (V->h != 128) scale = (scale * (u32)V->h) >> 7;
    draw_sprite_1px(w, ox, oy, scale, 0, V->x0, V->y0, V->x0 + V->w, V->y0 + V->h);
}

extern void hud_tile(s16 x, s16 y, const u8 *tile, u8 opaque);

static void draw_arrows(const ViewDef *V)
{
    u8 p = V->player;
    s16 x, y;
    const u8 *t;
    if (!hit_t[p] || pl[p].dead || (hit_t[p] & 4) == 0) return;
    switch (hit_dir[p]) {
    case HIT_LEFT:  x = 2; y = (V->h >> 1) - 8; t = arrow_tiles; break;
    case HIT_RIGHT: x = V->w - 18; y = (V->h >> 1) - 8; t = arrow_tiles + 4 * 64; break;
    case HIT_FRONT: x = (V->w >> 1) - 8; y = 2; t = arrow_tiles + 8 * 64; break;
    default:        x = (V->w >> 1) - 8; y = V->h - 18; t = arrow_tiles + 12 * 64; break;
    }
    x += V->x0; y += V->y0;
    /* 2 x 2 hardware-sprite order: column-major */
    hud_tile(x, y, t, 0);
    hud_tile(x, y + 8, t + 64, 0);
    hud_tile(x + 8, y, t + 128, 0);
    hud_tile(x + 8, y + 8, t + 192, 0);
}

/* the view angle, with the camera shake of a hit or a nearby explosion */
static u16 view_angle(const ViewDef *V)
{
    const Player *P = &pl[V->player];
    u16 a = P->a;
    if (shake[V->player] && !P->dead) {
        s16 j = (shake[V->player] + 1) >> 1;
        a = (u16)((a + ((rframe.frame & 1) ? j : -j)) & 1023);
    }
    return a;
}

/* ------------------------------------------------------------------ jobs */
void render_overlay(u8 v)
{
    const ViewDef *V = &rframe.v[v];
    draw_hand(V);
    draw_arrows(V);
}

void render_job(u8 j)
{
    const Job *J = &rframe.job[j];
    const ViewDef *V = &rframe.v[J->view];
    const Player *P = &pl[V->player];
    u16 va = view_angle(V);
    s32 posx = (s32)P->x << 8, posy = (s32)P->y << 8;
    s32 dirx = (s32)sin14[(va + 256) & 1023] * 4, diry = (s32)sin14[va & 1023] * 4;
    int i;
    cast_and_draw_walls(J, V, posx, posy, dirx, diry);
    draw_planes(J, V, posx, posy, dirx, diry, va);
    collect(J->slot, V, va);
    for (i = 0; i < nvis[J->slot]; i++) draw_vis(J, V, &vis[J->slot][i]);
    if (J->overlay) render_overlay(J->view);
}
