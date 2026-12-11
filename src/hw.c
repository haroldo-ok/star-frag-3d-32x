/* hw.c - 32X video, input and the master/slave render handshake.
 *
 * Video: 8bpp packed pixels, 320x224.  The framebuffer starts with a 256-word
 * line table; every line points at its natural place, so the pixels form a
 * plain 320 x 224 byte array at 0x24000200 (fb_base).  Both buffers get the
 * table.  (Video set-up and flipping follow the noudar-32x port.) */
#include <stdint.h>
#include "hw.h"
#include "render.h"
#include "hud.h"
#include "sound.h"
#include "32x.h"

static u16 s_fb;                     /* buffer being displayed */
static u8 raw[MAXPL], rawprev[MAXPL];
static u16 xyzprev;
volatile u16 vbl_count;

static void init_line_table(void)
{
    volatile unsigned short *fb = &MARS_FRAMEBUFFER;
    int i;
    for (i = 0; i < 224; i++) fb[i] = (unsigned short)(i * 160 + 0x100);
    for (; i < 256; i++) fb[i] = (unsigned short)(224 * 160 + 0x100);
}

void hw_clear_back(void)
{
    volatile uint32_t *fb = (volatile uint32_t *)(0x24000200);
    int i;
    for (i = 0; i < 320 * 225 / 4; i++) fb[i] = 0;
}

void hw_init(void)
{
    volatile unsigned short *cram = &MARS_CRAM;
    int i;
    while ((MARS_SYS_INTMSK & MARS_SH2_ACCESS_VDP) == 0) ;
    MARS_VDP_DISPMODE = MARS_224_LINES | MARS_VDP_MODE_256;
    for (i = 0; i < 256; i++) cram[i] = 0;
    for (i = 0; i < 2; i++) {
        init_line_table();
        hw_clear_back();
        s_fb ^= 1;
        MARS_VDP_FBCTL = s_fb;
        while ((MARS_VDP_FBCTL & MARS_VDP_FS) != s_fb) ;
    }
    fb_base = (u8 *)0x24000200;
    hud_backbuf = s_fb ^ 1;
}

void hw_set_cram(const u16 *words, int first, int n)
{
    volatile unsigned short *cram = &MARS_CRAM;
    int i;
    for (i = 0; i < n; i++) cram[first + i] = words[i];
}

void hw_flip(void)
{
    s_fb ^= 1;
    MARS_VDP_FBCTL = s_fb;
    while ((MARS_VDP_FBCTL & MARS_VDP_FS) != s_fb) ;
    init_line_table();
    hud_backbuf = s_fb ^ 1;
}

u16 hw_ticks(void)
{
    vbl_count = MARS_SYS_COMM12;
    return vbl_count;
}

void hw_wait_tick(void)
{
    u16 t = MARS_SYS_COMM12;
    u32 n;
    for (n = 0; n < 3000000 && MARS_SYS_COMM12 == t; n++) ;
    hw_ticks();
}

static u8 to_keys(u8 b)
{
    /* pad: 0 U, 1 D, 2 L, 3 R, 4 B, 5 C, 6 A, 7 Start */
    return (u8)((b & 0x1F) | ((b & 0x20) ? K_NEXT : 0) | ((b & 0x40) ? K_STRAFE : 0) | (b & 0x80));
}

void hw_read_pads(void)
{
    u16 a = MARS_SYS_COMM8, b = MARS_SYS_COMM10;
    int i;
    raw[0] = (u8)(a >> 8); raw[1] = (u8)a; raw[2] = (u8)(b >> 8); raw[3] = (u8)b;
    for (i = 0; i < MAXPL; i++) {
        u8 k = to_keys(raw[i]), kp = to_keys(rawprev[i]);
        pad_held[i] = k;
        pad_press[i] |= (u8)(k & ~kp);
        rawprev[i] = raw[i];
    }
    {
        /* 6-button X/Y/Z: the 68000 packs 3 bits per pad (X 4, Y 2, Z 1);
           the game wants presses as X=1, Y=2, Z=4 */
        u16 xyz = MARS_SYS_COMM2, nw = (u16)(xyz & ~xyzprev);
        xyzprev = xyz;
        for (i = 0; i < MAXPL; i++) {
            u8 b = (u8)((nw >> (3 * i)) & 7);
            pad_grp[i] |= (u8)(((b & 4) ? 1 : 0) | (b & 2) | ((b & 1) ? 4 : 0));
        }
    }
    hw_ticks();
}

u8 hw_is_pal(void) { return (MARS_VDP_DISPMODE & MARS_NTSC_FORMAT) == 0; }

u8 hw_pad_raw(int i) { return raw[i & 3]; }
u8 hw_input_info(void) { return (u8)MARS_SYS_COMM14; }

/* ---------------------------------------------------------------- slave */
void hw_render_kick(void)
{
    MARS_SYS_COMM6 = 1;
}

void hw_render_wait(void)
{
    u32 n;
    for (n = 0; n < 4000000 && MARS_SYS_COMM6; n++) ;
}

extern void CacheControl(int mode);

void slave(void)
{
    sound_slave_init();
    for (;;) {
        u8 v;
        while (MARS_SYS_COMM6 != 1) ;
        CacheControl(0);             /* purge: see the master's fresh frame */
        CacheControl(0x11);
        for (v = 1; v < rframe.njobs; v += 2) render_job(v);
        MARS_SYS_COMM6 = 0;
    }
}
