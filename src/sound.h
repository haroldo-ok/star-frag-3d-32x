/* sound.h - PWM effects (slave SH-2 mixer) and Mega Drive music requests. */
#ifndef SOUND_H
#define SOUND_H
#include "game.h"

void sfx(u8 id, u8 player);          /* also declared in game.h */
void sfx_stop_all(void);
void sound_mute(u8 on);
void sound_slave_init(void);         /* slave: PWM + DMA ping-pong, then IRQ driven */
void S_DmaIrq(void);
void music_play(u8 song);            /* 68000: FM + PSG, drums come back to the mixer */
void music_stop(void);
void music_pause(void);              /* keeps the position */
void music_resume(void);
void sram_read(u8 addr, u8 *dst, u8 n);
void sram_write(u8 addr, const u8 *src, u8 n);
void input_detect(void);             /* 68000: look for a Team Player / 4-Way Play */
extern volatile u16 g_snd_started;

#endif
