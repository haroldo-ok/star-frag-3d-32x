/* save.c - battery-backed save RAM: settings, campaign progress (which also
 * unlocks arenas 5-10 for versus play) and player 1's lifetime record.
 * (From the Mega Drive edition; the 32X version keeps four players' setup.)
 *
 * The 68000 owns the cartridge mapper, so the bytes travel through COMM0
 * requests (sound.c: sram_read / sram_write; md/m68k_crt1.s). */
#include "game.h"
#include "save.h"
#include "sound.h"

SaveData save;

static u8 checksum(const SaveData *d)
{
    const u8 *b = (const u8 *)d;
    u8 s = 0x5A;
    u16 i;
    for (i = 0; i < __builtin_offsetof(SaveData, sum); i++) s = (u8)(((s << 1) | (s >> 7)) ^ b[i]);
    return s;
}

static void defaults(void)
{
    u8 *b = (u8 *)&save;
    u16 i;
    for (i = 0; i < sizeof(save); i++) b[i] = 0;
    save.magic[0] = 'S'; save.magic[1] = '3';
    save.skin[0] = 0; save.skin[1] = 3; save.skin[2] = 6; save.skin[3] = 9;
    save.cpu = 0x0E;                 /* players 2-4 are CPU */
    save.players = 2;
    save.skill = 1; save.lim_idx = 1;
}

void save_load(void)
{
    sram_read(0, (u8 *)&save, sizeof(SaveData));
    if (save.magic[0] != 'S' || save.magic[1] != '3' || save.sum != checksum(&save)) defaults();
}

void save_write(void)
{
    save.magic[0] = 'S'; save.magic[1] = '3';
    save.sum = checksum(&save);
    sram_write(0, (const u8 *)&save, sizeof(SaveData));
}

/* arenas 1-4 are always open; arena n (5..10) opens once the campaign reaches it */
u8 arena_unlocked(u8 a)
{
    return a < 4 || save.campaign >= a;
}
