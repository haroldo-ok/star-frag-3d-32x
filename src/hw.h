/* hw.h - the 32X hardware layer: video, pads, frame clock, the slave's
 * render job. */
#ifndef HW_H
#define HW_H
#include "game.h"

void hw_init(void);
void hw_set_cram(const u16 *words, int first, int n);
void hw_flip(void);                  /* show the back buffer (waits for the swap) */
void hw_clear_back(void);
u16 hw_ticks(void);                  /* VBlank counter from the 68000 */
void hw_wait_tick(void);
void hw_read_pads(void);             /* updates pad_held / pad_press (game keys) */
u8 hw_pad_raw(int i);
u8 hw_is_pal(void);
u8 hw_input_info(void);              /* bits 0-1 adapter (1 Team Player, 2 4-Way), 4-7 pads present */
void hw_render_kick(void);           /* slave: draw the odd views of rframe */
void hw_render_wait(void);
void slave(void);

#endif
