/* hud.h - tile-based HUDs, text screens and the title (hud.c). */
#ifndef HUD_H
#define HUD_H
#include "game.h"

enum { LAYOUT_TEXT, LAYOUT_TITLE, LAYOUT_GAME2, LAYOUT_GAME3, LAYOUT_GAME4, LAYOUT_GAME1 };

extern u8 hud_backbuf;                      /* framebuffer being drawn (0/1) */

void hud_layout(u8 layout);                 /* clears the cell map, everything dirty */
void hud_flush(void);                       /* redraw the cells this buffer hasn't shown yet */
void hud_touch(int tx, int ty);
void hud_touch_rect(s16 x, s16 y, s16 w, s16 h);
void hud_tile(s16 x, s16 y, const u8 *tile, u8 opaque);
void text_at(int x, int y, const char *s, u8 yellow);
void text_pad(int x, int y, const char *s, int w, u8 yellow);
void text_center(int y, const char *s, u8 yellow);
void num_str(char *buf, int v, int digits, int blank);

void hud_game_begin(void);
void hud_game_update(void);                 /* also flushes */
void hud_pause(u8 on);

#endif
