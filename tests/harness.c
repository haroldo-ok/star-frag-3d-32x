/*
 * harness.c - headless libretro front end for the Star Frag 3D 32X tests.
 *
 *   harness <core.so> <rom> <frames> <outdir> <script>
 *
 * Script lines (frame numbers are emulated frames):
 *   at F press P BTN[,BTN]      hold buttons on pad P (0..3) from frame F
 *   at F release P BTN[,BTN]
 *   at F hold P DUR BTN[,BTN]   press for DUR frames
 *   at F snap NAME              write NAME.ppm and a beacon line
 *   option KEY VALUE            core option (e.g. picodrive_input1 team player)
 * Buttons: up down left right a b c start x y z.
 *
 * Environment: SF_BEACON=<SDRAM address of g_beacon> (from the link map),
 *              SF_AUDIO=<file> captures the PCM output (s16 stereo),
 *              SF_SRAM=<file> keeps the battery save RAM across runs.
 * Needs the pd_get_sdram hook (see tests/README.md) for beacons.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "libretro.h"

typedef void (*fn_void)(void);
typedef void (*fn_env)(retro_environment_t);
typedef void (*fn_video)(retro_video_refresh_t);
typedef void (*fn_audio)(retro_audio_sample_t);
typedef void (*fn_audiob)(retro_audio_sample_batch_t);
typedef void (*fn_poll)(retro_input_poll_t);
typedef void (*fn_state)(retro_input_state_t);
typedef bool (*fn_load)(const struct retro_game_info *);
typedef void (*fn_avinfo)(struct retro_system_av_info *);
typedef void *(*fn_sdram)(unsigned *);
typedef unsigned short (*fn_comm)(unsigned);
typedef void *(*fn_memdata)(unsigned);
typedef size_t (*fn_memsize)(unsigned);

#define MAXW 1024
#define MAXH 512
static uint32_t g_frame[MAXW * MAXH];
static unsigned g_fw, g_fh;
static enum retro_pixel_format g_fmt = RETRO_PIXEL_FORMAT_0RGB1555;
static unsigned g_pad[4];
static FILE *g_audio;
static fn_sdram p_sdram;
static fn_comm p_comm;
static unsigned long g_beacon;

#define MAXEV 1024
typedef struct { unsigned long f; int type, port; unsigned mask; unsigned long until; char name[64]; } Ev;
static Ev ev[MAXEV];
static int nev;
static struct { char k[64], v[64]; } opts[8];
static int nopts;

static unsigned btn(const char *n)
{
    if (!strcasecmp(n, "up")) return 1u << RETRO_DEVICE_ID_JOYPAD_UP;
    if (!strcasecmp(n, "down")) return 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
    if (!strcasecmp(n, "left")) return 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
    if (!strcasecmp(n, "right")) return 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
    if (!strcasecmp(n, "b")) return 1u << RETRO_DEVICE_ID_JOYPAD_B;      /* MD B */
    if (!strcasecmp(n, "c")) return 1u << RETRO_DEVICE_ID_JOYPAD_A;      /* MD C */
    if (!strcasecmp(n, "a")) return 1u << RETRO_DEVICE_ID_JOYPAD_Y;      /* MD A */
    if (!strcasecmp(n, "start")) return 1u << RETRO_DEVICE_ID_JOYPAD_START;
    if (!strcasecmp(n, "x")) return 1u << RETRO_DEVICE_ID_JOYPAD_L;      /* MD X */
    if (!strcasecmp(n, "y")) return 1u << RETRO_DEVICE_ID_JOYPAD_X;      /* MD Y */
    if (!strcasecmp(n, "z")) return 1u << RETRO_DEVICE_ID_JOYPAD_R;      /* MD Z */
    return 0;
}

static unsigned btns(const char *s)
{
    char b[128], *t, *sv;
    unsigned m = 0;
    snprintf(b, sizeof b, "%s", s);
    for (t = strtok_r(b, ",", &sv); t; t = strtok_r(0, ",", &sv)) m |= btn(t);
    return m;
}

static void load_script(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    if (!f) { fprintf(stderr, "no script %s\n", path); exit(2); }
    while (fgets(line, sizeof line, f)) {
        unsigned long fr, d;
        int p;
        char a[128], k[64], v[64];
        Ev *e = &ev[nev];
        if (line[0] == '#' || line[0] == '\n') continue;
        if (sscanf(line, "option %63s %63[^\n]", k, v) == 2) {
            snprintf(opts[nopts].k, 64, "%s", k); snprintf(opts[nopts].v, 64, "%s", v); nopts++;
            continue;
        }
        if (nev >= MAXEV) break;
        memset(e, 0, sizeof *e);
        if (sscanf(line, "at %lu hold %d %lu %127s", &fr, &p, &d, a) == 4) {
            e->f = fr; e->type = 0; e->port = p; e->mask = btns(a); e->until = fr + d; nev++;
        } else if (sscanf(line, "at %lu press %d %127s", &fr, &p, a) == 3) {
            e->f = fr; e->type = 0; e->port = p; e->mask = btns(a); nev++;
        } else if (sscanf(line, "at %lu release %d %127s", &fr, &p, a) == 3) {
            e->f = fr; e->type = 1; e->port = p; e->mask = btns(a); nev++;
        } else if (sscanf(line, "at %lu snap %63s", &fr, e->name) == 2) {
            e->f = fr; e->type = 2; nev++;
        }
    }
    fclose(f);
}

static bool env_cb(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        g_fmt = *(enum retro_pixel_format *)data;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        int i;
        for (i = 0; i < nopts; i++)
            if (!strcmp(v->key, opts[i].k)) { v->value = opts[i].v; return true; }
        v->value = NULL;
        return false;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool *)data = true;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *(const char **)data = "/tmp";
        return true;
    default:
        return false;
    }
}

static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
    unsigned x, y;
    if (!data || w > MAXW || h > MAXH) return;
    g_fw = w; g_fh = h;
    for (y = 0; y < h; y++) {
        const uint8_t *row = (const uint8_t *)data + y * pitch;
        for (x = 0; x < w; x++) {
            uint32_t o;
            if (g_fmt == RETRO_PIXEL_FORMAT_XRGB8888) o = ((const uint32_t *)row)[x] & 0xFFFFFF;
            else if (g_fmt == RETRO_PIXEL_FORMAT_RGB565) {
                uint16_t p = ((const uint16_t *)row)[x];
                o = (((p >> 11) & 31) << 19) | (((p >> 5) & 63) << 10) | ((p & 31) << 3);
            } else {
                uint16_t p = ((const uint16_t *)row)[x];
                o = (((p >> 10) & 31) << 19) | (((p >> 5) & 31) << 11) | ((p & 31) << 3);
            }
            g_frame[y * MAXW + x] = o;
        }
    }
}

static void audio_cb(int16_t l, int16_t r) { int16_t s[2] = { l, r }; if (g_audio) fwrite(s, 4, 1, g_audio); }
static size_t audio_batch_cb(const int16_t *d, size_t n) { if (g_audio) fwrite(d, 4, n, g_audio); return n; }
static void poll_cb(void) { }
static int16_t state_cb(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
    (void)idx;
    if (port > 3 || dev != RETRO_DEVICE_JOYPAD) return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)g_pad[port];
    return (g_pad[port] >> id) & 1;
}

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    unsigned x, y;
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", g_fw, g_fh);
    for (y = 0; y < g_fh; y++)
        for (x = 0; x < g_fw; x++) {
            uint32_t p = g_frame[y * MAXW + x];
            unsigned char c[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
            fwrite(c, 1, 3, f);
        }
    fclose(f);
}

/* PicoDrive keeps SDRAM byte-swapped (16-bit units) on little-endian hosts */
static unsigned rd8(const uint8_t *p, unsigned long o) { return p[(o ^ 1) & 0x3FFFF]; }
static unsigned rd16(const uint8_t *p, unsigned long o) { return rd8(p, o) << 8 | rd8(p, o + 1); }
static unsigned rd32(const uint8_t *p, unsigned long o) { return rd16(p, o) << 16 | rd16(p, o + 2); }

static void beacon_line(FILE *out, const char *name, unsigned long frame)
{
    const uint8_t *sd;
    unsigned sz, b = (unsigned)g_beacon, i;
    fprintf(out, "{\"name\": \"%s\", \"emu_frame\": %lu", name, frame);
    if (p_comm) {
        fprintf(out, ", \"comm\": [");
        for (i = 0; i < 8; i++) fprintf(out, "%s%u", i ? ", " : "", p_comm(i));
        fprintf(out, "]");
    }
    if (p_sdram && g_beacon && (sd = p_sdram(&sz))) {
        fprintf(out, ", \"magic\": %u, \"frame\": %u, \"state\": %u, \"nplayers\": %u, \"input\": %u, "
                     "\"level\": %u, \"result\": %u",
                rd32(sd, b), rd16(sd, b + 4), rd16(sd, b + 6), rd16(sd, b + 8), rd16(sd, b + 10),
                rd16(sd, b + 12), rd16(sd, b + 14));
        fprintf(out, ", \"health\": [%d, %d, %d, %d]", (int16_t)rd16(sd, b + 16), (int16_t)rd16(sd, b + 18),
                (int16_t)rd16(sd, b + 20), (int16_t)rd16(sd, b + 22));
        fprintf(out, ", \"frags\": [%d, %d, %d, %d]", (int16_t)rd16(sd, b + 24), (int16_t)rd16(sd, b + 26),
                (int16_t)rd16(sd, b + 28), (int16_t)rd16(sd, b + 30));
        fprintf(out, ", \"px\": [%u, %u, %u, %u]", rd16(sd, b + 32), rd16(sd, b + 34), rd16(sd, b + 36), rd16(sd, b + 38));
        fprintf(out, ", \"py\": [%u, %u, %u, %u]", rd16(sd, b + 40), rd16(sd, b + 42), rd16(sd, b + 44), rd16(sd, b + 46));
        fprintf(out, ", \"frames_drawn\": %u, \"ticks\": %u, \"snd_started\": %u",
                rd16(sd, b + 48), rd16(sd, b + 50), rd16(sd, b + 52));
        fprintf(out, ", \"weapon\": [%u, %u, %u, %u], \"lives\": [%d, %d, %d, %d]",
                rd8(sd, b + 56), rd8(sd, b + 57), rd8(sd, b + 58), rd8(sd, b + 59),
                (int8_t)rd8(sd, b + 60), (int8_t)rd8(sd, b + 61), (int8_t)rd8(sd, b + 62), (int8_t)rd8(sd, b + 63));
        fprintf(out, ", \"rules\": %u, \"vmode\": %u, \"cw\": %u, \"campaign\": %u, \"stage\": %u, \"mode\": %u",
                rd8(sd, b + 64), rd8(sd, b + 65), rd8(sd, b + 66), rd8(sd, b + 67), rd8(sd, b + 68), rd8(sd, b + 69));
    }
    fprintf(out, "}\n");
}

int main(int argc, char **argv)
{
    void *lib;
    fn_void p_init, p_run, p_deinit, p_unload;
    fn_env p_env; fn_video p_video; fn_audio p_audio; fn_audiob p_audiob;
    fn_poll p_poll; fn_state p_state; fn_load p_load; fn_avinfo p_av;
    fn_memdata p_memdata; fn_memsize p_memsize;
    const char *sram_path = getenv("SF_SRAM");
    struct retro_game_info gi;
    unsigned long frames, i;
    FILE *f, *bl;
    long sz;
    void *rom;
    char path[1024];
    struct { unsigned long at; int port; unsigned mask; } rel[MAXEV];
    int nrel = 0, k;

    if (argc < 6) { fprintf(stderr, "usage: harness core rom frames outdir script\n"); return 2; }
    frames = strtoul(argv[3], 0, 10);
    load_script(argv[5]);
    if (getenv("SF_BEACON")) g_beacon = strtoul(getenv("SF_BEACON"), 0, 0) & 0x3FFFF;
    if (getenv("SF_AUDIO")) g_audio = fopen(getenv("SF_AUDIO"), "wb");

    lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
#define S(v, n) *(void **)&v = dlsym(lib, n); if (!v) { fprintf(stderr, "missing %s\n", n); return 2; }
    S(p_init, "retro_init"); S(p_run, "retro_run"); S(p_deinit, "retro_deinit"); S(p_unload, "retro_unload_game");
    S(p_env, "retro_set_environment"); S(p_video, "retro_set_video_refresh");
    S(p_audio, "retro_set_audio_sample"); S(p_audiob, "retro_set_audio_sample_batch");
    S(p_poll, "retro_set_input_poll"); S(p_state, "retro_set_input_state");
    S(p_load, "retro_load_game"); S(p_av, "retro_get_system_av_info");
#undef S
    *(void **)&p_memdata = dlsym(lib, "retro_get_memory_data");
    *(void **)&p_memsize = dlsym(lib, "retro_get_memory_size");
    *(void **)&p_sdram = dlsym(lib, "pd_get_sdram");
    *(void **)&p_comm = dlsym(lib, "pd_get_comm");

    p_env(env_cb); p_video(video_cb); p_audio(audio_cb); p_audiob(audio_batch_cb);
    p_poll(poll_cb); p_state(state_cb);
    p_init();
    f = fopen(argv[2], "rb");
    if (!f) { fprintf(stderr, "no rom\n"); return 2; }
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    rom = malloc(sz);
    if (fread(rom, 1, sz, f) != (size_t)sz) return 2;
    fclose(f);
    memset(&gi, 0, sizeof gi);
    gi.path = argv[2]; gi.data = rom; gi.size = sz;
    if (!p_load(&gi)) { fprintf(stderr, "load failed\n"); return 3; }
    if (sram_path) {
        void *m = p_memdata ? p_memdata(RETRO_MEMORY_SAVE_RAM) : 0;
        size_t n = p_memsize ? p_memsize(RETRO_MEMORY_SAVE_RAM) : 0;
        FILE *sf = fopen(sram_path, "rb");
        if (sf && m && n && fread(m, 1, n, sf) == 0) fprintf(stderr, "empty save RAM file\n");
        if (sf) fclose(sf);
    }

    snprintf(path, sizeof path, "%s/beacons.jsonl", argv[4]);
    bl = fopen(path, "w");
    for (i = 0; i < frames; i++) {
        for (k = 0; k < nev; k++) {
            Ev *e = &ev[k];
            if (e->f != i) continue;
            if (e->type == 0) {
                g_pad[e->port & 3] |= e->mask;
                if (e->until) { rel[nrel].at = e->until; rel[nrel].port = e->port; rel[nrel].mask = e->mask; nrel++; }
            } else if (e->type == 1) g_pad[e->port & 3] &= ~e->mask;
        }
        for (k = 0; k < nrel; k++)
            if (rel[k].at == i) { g_pad[rel[k].port & 3] &= ~rel[k].mask; rel[k] = rel[--nrel]; k--; }
        p_run();
        for (k = 0; k < nev; k++)
            if (ev[k].f == i && ev[k].type == 2) {
                snprintf(path, sizeof path, "%s/%s.ppm", argv[4], ev[k].name);
                write_ppm(path);
                if (bl) beacon_line(bl, ev[k].name, i);
            }
    }
    snprintf(path, sizeof path, "%s/final.ppm", argv[4]);
    write_ppm(path);
    if (bl) { beacon_line(bl, "final", frames); fclose(bl); }
    if (g_audio) fclose(g_audio);
    if (sram_path) {
        void *m = p_memdata ? p_memdata(RETRO_MEMORY_SAVE_RAM) : 0;
        size_t n = p_memsize ? p_memsize(RETRO_MEMORY_SAVE_RAM) : 0;
        FILE *sf = fopen(sram_path, "wb");
        if (sf && m && n) fwrite(m, 1, n, sf);
        if (sf) fclose(sf);
        fprintf(stderr, "save RAM: %u bytes\n", (unsigned)n);
    }
    p_unload();
    p_deinit();
    return 0;
}
