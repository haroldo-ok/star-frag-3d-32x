/* save.h - battery save RAM (save.c). */
#ifndef SAVE_H
#define SAVE_H
#include "game.h"

typedef struct {
    u8 magic[2];
    u8 skin[MAXPL];
    u8 cpu;                          /* bit p: player p is a CPU */
    u8 players;                      /* 2..4 */
    u8 skill, style, arena, lim_idx, time_idx, rules, stay, detail, mode;
    u8 campaign;                     /* campaign stages beaten (0..10) */
    u8 played_hi, played_lo, won_hi, won_lo, frags_hi, frags_lo;   /* big-endian u16s */
    u8 sum;
} SaveData;

extern SaveData save;
void save_load(void);
void save_write(void);
u8 arena_unlocked(u8 a);

#endif
