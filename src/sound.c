/* sound.c - sampled sound effects and DAC drums through the 32X PWM.
 *
 * The slave SH-2 mixes five voices - one per player for the Brutal Doom
 * effects, plus the music's drum channel - and streams them to the PWM by DMA
 * from two ping-pong buffers (the Doom 32X Resurrection recipe, via the
 * noudar-32x port): the PWM raises DREQ1 while its FIFO has room, DMA channel
 * 1 copies 32-bit words (left + right) into it, and the transfer-end
 * interrupt restarts the DMA on the other buffer and refills the one just
 * played.  Between interrupts the slave renders its half of the views.
 *
 * Everything runs at the samples' own 13,300 Hz (PWM cycle 1730 on NTSC).
 *
 * Master -> slave: g_sreq[voice] = (sequence << 8) | effect, written through
 * the cache-through mirror; the slave starts a voice when its word changes.
 * 68000 -> slave: COMM4 = (sequence << 8) | drum, from the music player.
 * Music itself is FM + PSG on the Mega Drive side (md/m68k_crt1.s).
 */
#include <stdint.h>
#include "game.h"
#include "sound.h"
#include "32x.h"

#define PWM_FULL      0x8000
#define CYCLE_NTSC    1730            /* 23.01 MHz / 13,300 Hz */
#define CYCLE_PAL     1714            /* 22.80 MHz / 13,300 Hz */
#define DMA_VECTOR    31
#define BUF_SAMPLES   256
#define NVOICE        5               /* 0..3 players, 4 drums */
#define CHCR1_RUN     0x18E5

#define UNCACHED(p) ((__typeof__(p))((uintptr_t)(p) | 0x20000000u))

volatile u16 g_sreq[NVOICE];          /* master -> slave requests */
volatile u16 g_snd_started;           /* slave: effects started (telemetry) */
static u8 s_mute;

/* ------------------------------------------------------------ master side */
static u8 ch_prio[4];
static u16 ch_until[4];
static u8 s_seq[NVOICE];

/* higher wins while a voice is still busy (from the MD edition) */
static const u8 prio[NSFX] = {
    0,
    6, 7, 8, 6, 5, 6, 7, 6, 5, 8, 9,     /* weapons */
    10,                                  /* explode */
    4, 5, 9, 12, 7, 9, 3, 2, 2, 5, 12, 3, 3
};

static void post(int v, int id)
{
    s_seq[v] = (u8)((s_seq[v] + 1) & 0x7F);
    *UNCACHED(&g_sreq[v]) = (u16)((s_seq[v] << 8) | (id & 0xFF));
}

/* a player's effects go to its own voice; when that one is busy with
   something more important, any other quieter voice is borrowed */
void sfx(u8 id, u8 player)
{
    u16 now = vbl_count;
    u8 c = player & 3, k;
    if (s_mute || !id || id >= NSFX) return;
    if ((s16)(ch_until[c] - now) > 0 && prio[id] < ch_prio[c]) {
        for (k = 0; k < 4; k++) {
            if ((s16)(ch_until[k] - now) <= 0) { c = k; break; }
        }
        if (k == 4) return;
    }
    ch_prio[c] = prio[id];
    ch_until[c] = now + (u16)(sfx_tab[id].len / 222);     /* 13300 Hz / 60 */
    post(c, id);
}

void sfx_stop_all(void)
{
    int v;
    for (v = 0; v < 4; v++) { post(v, 0); ch_until[v] = vbl_count; }
}

void sound_mute(u8 on) { s_mute = on; if (on) sfx_stop_all(); }

/* ------------------------------------------------------------- slave side */
static uint32_t s_buf[2][BUF_SAMPLES] __attribute__((aligned(16)));
static int s_playing;
static int s_centre;
static u16 s_last[NVOICE];
static u16 s_lastdrum;
static const s8 *v_pcm[NVOICE];
static u32 v_left[NVOICE];

static void poll_requests(void)
{
    int v;
    u16 d;
    for (v = 0; v < 4; v++) {
        u16 cmd = *UNCACHED(&g_sreq[v]);
        if (cmd != s_last[v]) {
            u8 id = cmd & 0xFF;
            s_last[v] = cmd;
            if (id && id < NSFX && sfx_tab[id].len) {
                v_pcm[v] = (const s8 *)sfx_tab[id].pcm;
                v_left[v] = sfx_tab[id].len;
                *UNCACHED(&g_snd_started) = (u16)(*UNCACHED(&g_snd_started) + 1);
            } else v_left[v] = 0;
        }
    }
    d = MARS_SYS_COMM4;
    if (d != s_lastdrum) {
        u8 id = d & 0xFF;
        s_lastdrum = d;
        if (id < NDRUMS) {
            v_pcm[4] = (const s8 *)drum_tab[id].pcm;
            v_left[4] = drum_tab[id].len;
        }
    }
}

static void fill(int which)
{
    uint32_t *dst = UNCACHED(&s_buf[which][0]);
    int n, v, c = s_centre;
    int lim = c - 8;
    poll_requests();
    for (n = 0; n < BUF_SAMPLES; n++) {
        int s = 0;
        uint32_t o;
        for (v = 0; v < NVOICE; v++) {
            if (v_left[v]) {
                s += *v_pcm[v]++;
                v_left[v]--;
            }
        }
        s *= 2;
        if (s > lim) s = lim;
        if (s < -lim) s = -lim;
        o = (uint32_t)(c + s);
        *dst++ = (o << 16) | o;
    }
}

static void start_dma(int which)
{
    (void)SH2_DMA_CHCR1;               /* read TE before clearing it */
    SH2_DMA_CHCR1 = 0;
    SH2_DMA_SAR1 = (uint32_t)UNCACHED(&s_buf[which][0]);
    SH2_DMA_DAR1 = 0x20004034;         /* long write: left + right */
    SH2_DMA_TCR1 = BUF_SAMPLES;
    SH2_DMA_CHCR1 = CHCR1_RUN;
}

/* DMA channel 1 transfer end (called from slav_dma1 in sh2_crt0.s) */
void S_DmaIrq(void)
{
    int done = s_playing;
    s_playing ^= 1;
    start_dma(s_playing);
    fill(done);
}

void sound_slave_init(void)
{
    unsigned cycle, v;
    int i;
    cycle = (MARS_VDP_DISPMODE & MARS_NTSC_FORMAT) ? CYCLE_NTSC : CYCLE_PAL;
    s_centre = (int)(cycle >> 1);

    /* polled ramp from the bottom to the centre first (no DREQ yet) */
    MARS_PWM_CTRL = 0x0105;
    MARS_PWM_CYCLE = (unsigned short)cycle;
    for (v = 1; v < (unsigned)s_centre; v++) {
        while (MARS_PWM_MONO & PWM_FULL)
            ;
        MARS_PWM_MONO = (unsigned short)v;
    }
    for (i = 0; i < NVOICE; i++) { s_last[i] = *UNCACHED(&g_sreq[i]); v_left[i] = 0; }
    s_lastdrum = MARS_SYS_COMM4;
    fill(0);
    fill(1);

    /* DMAC channel 1 -> PWM, end interrupt on vector 31, priority 6 */
    SH2_DMA_CHCR1 = 0;
    SH2_DMA_DRCR1 = 0;
    SH2_DMA_DMAOR = 1;
    SH2_DMA_VCR1 = DMA_VECTOR;
    SH2_INT_IPRA = (uint16_t)((SH2_INT_IPRA & 0xF0FF) | 0x0600);

    MARS_PWM_CTRL = 0x0185;            /* RTP: PWM raises DREQ1 */
    s_playing = 0;
    start_dma(0);
}

/* ------------------------------------------------------------ 68000 requests */
static void md_request(u16 cmd)
{
    u32 n;
    for (n = 0; n < 2000000 && MARS_SYS_COMM0; n++) ;
    MARS_SYS_COMM0 = cmd;
    for (n = 0; n < 2000000 && MARS_SYS_COMM0; n++) ;
}

void music_play(u8 song)
{
    uintptr_t off;
    if (song >= NSONGS) return;
    off = ((uintptr_t)music_tab[song]) & 0x003FFFFF;      /* ROM offset, 256-aligned */
    md_request((u16)(0x8000 | (off >> 8)));
}

void music_stop(void) { md_request(0x0200); }
void music_pause(void) { md_request(0x0400); }
void music_resume(void) { md_request(0x0500); }
void input_detect(void) { md_request(0x0300); }

/* battery save RAM, through the 68000 (it owns the cartridge mapper) */
void sram_read(u8 addr, u8 *dst, u8 n)
{
    u32 t;
    md_request((u16)(0x4100 | addr));
    while (n--) {
        for (t = 0; t < 2000000 && MARS_SYS_COMM0; t++) ;
        MARS_SYS_COMM0 = 0x4300;
        for (t = 0; t < 2000000 && (MARS_SYS_COMM0 & 0xFF00) != 0xFF00; t++) ;
        *dst++ = (u8)MARS_SYS_COMM0;
        MARS_SYS_COMM0 = 0;
    }
}

void sram_write(u8 addr, const u8 *src, u8 n)
{
    md_request((u16)(0x4100 | addr));
    while (n--) md_request((u16)(0x4200 | *src++));
}
