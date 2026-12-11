/* render.h - the software renderer (runs on both SH-2s). */
#ifndef RENDER_H
#define RENDER_H
#include "game.h"

#define VIEW_W   152         /* split-screen view */
#define VIEW1_W  304         /* one human against the CPU: one wide view */
#define MAXRAYS  152
#define FOCAL    143         /* px per cell at distance 1 */
#define SCREEN_W 320
#define SCREEN_H 224

typedef struct {
    s16 x0, y0, w, h;        /* screen rectangle */
    u8 player;
    u8 cw;                   /* ray column width: 2 (high detail) or 4 (low) */
} ViewDef;

typedef struct {
    u8 view, slot;           /* slot: scratch buffers, one per concurrent job */
    u8 c0, c1;               /* rays [c0, c1) of the view */
    u8 overlay;              /* also draw the weapon and hit arrows */
    u8 pad;
} Job;

typedef struct {
    u8 nviews, njobs;
    u16 frame;               /* animation clock */
    ViewDef v[MAXPL];
    Job job[MAXPL];          /* even jobs: master, odd: slave */
} RenderFrame;

extern RenderFrame rframe;   /* written by the master before each frame */
extern u8 *fb_base;          /* first pixel of the back buffer (byte 0x200 of the framebuffer) */

void render_level(u8 lvl);              /* copy the arena's textures and colour map to SDRAM */
void render_job(u8 j);                  /* draw job j of rframe (either CPU) */
void render_overlay(u8 v);              /* weapon + hit arrows of view v */
void draw_sprite_1px(const SprImg *s, s16 x, s16 y, u32 scale, u8 flip, s16 cx0, s16 cy0, s16 cx1, s16 cy1);

/* player sprite selection, shared with the menus */
u8 player_graphic(const Player *o, u8 rot, u8 *flip);

#endif
