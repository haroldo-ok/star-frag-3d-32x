/* render.h - the software renderer (runs on both SH-2s). */
#ifndef RENDER_H
#define RENDER_H
#include "game.h"

#define NRAYS    76          /* 2-px columns per view */
#define VIEW_W   152
#define FOCAL    143         /* px per cell at distance 1 */
#define SCREEN_W 320
#define SCREEN_H 224

typedef struct {
    s16 x0, y0, h;           /* screen rectangle (width VIEW_W) */
    u8 player;
    u8 pad;
} ViewDef;

typedef struct {
    u8 nviews;
    u8 pad;
    u16 frame;               /* animation clock */
    ViewDef v[MAXPL];
} RenderFrame;

extern RenderFrame rframe;   /* written by the master before each frame */
extern u8 *fb_base;          /* first pixel of the back buffer (byte 0x200 of the framebuffer) */

void render_level(u8 lvl);              /* copy the arena's textures and colour map to SDRAM */
void render_view(u8 v);                 /* draw view v of rframe (either CPU) */
void draw_sprite_1px(const SprImg *s, s16 x, s16 y, u32 scale, u8 flip, s16 cx0, s16 cy0, s16 cx1, s16 cy1);

/* player sprite selection, shared with the menus */
u8 player_graphic(const Player *o, u8 rot, u8 *flip);

#endif
