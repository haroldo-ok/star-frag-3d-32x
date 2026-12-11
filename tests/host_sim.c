/* host_sim.c - the game rules and the renderer on the desktop.
 *
 *   obj/host_sim <blob.bin> <outdir> [players] [arena] [ticks]
 *
 * Every player is a bot; the views are rendered into a 320 x 224 8bpp buffer
 * with the real render.c / hud.c and written as PPM every 60 ticks.  Used to
 * debug the renderer without an emulator and as a long-run rules soak test
 * (address/UB sanitizers on). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "render.h"
#include "hud.h"

unsigned char asset_blob[4 << 20];
volatile u16 vbl_count;
static u8 fb[2][320 * 230];
static int nsfx;

void sfx(u8 id, u8 player) { (void)player; if (id) nsfx++; }

static void write_ppm(const char *path, const u8 *b)
{
    FILE *f = fopen(path, "wb");
    int i;
    fprintf(f, "P6\n320 224\n255\n");
    for (i = 0; i < 320 * 224; i++) {
        u16 w = doom_cram[b[i]];
        unsigned char c[3] = { (unsigned char)((w & 31) << 3), (unsigned char)(((w >> 5) & 31) << 3), (unsigned char)(((w >> 10) & 31) << 3) };
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    FILE *f;
    int p, t, ticks, fr = 0;
    char path[512];
    if (argc < 3) { fprintf(stderr, "usage: host_sim blob outdir [players] [arena] [ticks]\n"); return 2; }
    f = fopen(argv[1], "rb");
    if (!f || fread(asset_blob, 1, sizeof asset_blob, f) == 0) { fprintf(stderr, "no blob\n"); return 2; }
    fclose(f);
    nplayers = argc > 3 ? atoi(argv[3]) : 2;
    level = argc > 4 ? atoi(argv[4]) : 0;
    ticks = argc > 5 ? atoi(argv[5]) : 1200;
    frag_limit = 50;
    for (p = 0; p < MAXPL; p++) { pl[p].skin = (u8)(p * 3); pl[p].cpu = 1; }
    level_load(level);
    match_new();
    render_level(level);
    {
        /* argv[6]: 1 = one wide view (player 1 vs the CPU); argv[7]: column width 2 or 4 */
        int cw = argc > 7 ? atoi(argv[7]) : 2;
        vmode = argc > 6 ? (u8)atoi(argv[6]) : 0;
        if (vmode) {
            ViewDef *V = &rframe.v[0];
            V->player = 0; V->x0 = 8; V->y0 = 0; V->w = VIEW1_W; V->h = 128; V->cw = (u8)cw;
            rframe.nviews = 1; rframe.njobs = 2;
            rframe.job[0] = (Job){ 0, 0, 0, (u8)(VIEW1_W / cw / 2), 0, 0 };
            rframe.job[1] = (Job){ 0, 1, (u8)(VIEW1_W / cw / 2), (u8)(VIEW1_W / cw), 0, 0 };
        } else {
            rframe.nviews = rframe.njobs = nplayers;
            for (p = 0; p < nplayers; p++) {
                ViewDef *V = &rframe.v[p];
                V->player = (u8)p; V->w = VIEW_W; V->cw = (u8)cw;
                if (nplayers == 2) { V->x0 = p ? 168 : 0; V->y0 = 0; V->h = 128; }
                else { V->x0 = (p & 1) ? 168 : 0; V->y0 = (p >> 1) ? 112 : 0; V->h = 88; }
                rframe.job[p] = (Job){ (u8)p, (u8)p, 0, (u8)(VIEW_W / cw), 1, 0 };
            }
        }
    }
    hud_game_begin();
    for (t = 0; t < ticks; t += 3) {
        vbl_count += 3;
        game_tick(3);
        hud_backbuf = (u8)(fr & 1);
        fb_base = fb[fr & 1];
        rframe.frame = (u16)fr;
        for (p = 0; p < rframe.njobs; p++) render_job((u8)p);
        if (vmode) render_overlay(0);
        hud_game_update();
        if (t % 60 == 0) {
            snprintf(path, sizeof path, "%s/f%05d.ppm", argv[2], t);
            write_ppm(path, fb_base);
        }
        fr++;
    }
    printf("ticks %d frames %d sfx %d frags", ticks, fr, nsfx);
    for (p = 0; p < nplayers; p++) printf(" %d", pl[p].frags);
    printf(" result %d\n", game_result);
    return 0;
}
