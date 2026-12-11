/* Host tool: compiles the Mega Drive edition's generated data (src/gen) and
 * dumps it as JSON so tools/build_assets.py can rebuild it for the 32X. */
#include <stdio.h>
#include "genesis.h"
#include "gfxdefs.h"
#include "assets.h"
extern const GfxImg * const gfx_tab[];
extern const u32 * const face_data[];
extern const u16 skin_pals[], gen_pal[16], title_map[], title_pal[], lvl_pals[];
extern const char * const skin_names[], * const weapon_names[], * const level_names[];
extern const WpnFrame wpn_frames[], wpn1_frames[];
extern const u32 font_tiles[], bigdig_tiles[], panel_tiles[], arrow_tiles[], radar_tiles[], title_tiles[];
extern const u8 * const lvl_maps[], * const lvl_objs[], * const lvl_spawns[];
extern const u8 * const * const lvl_tex[];

static void u32s(const char *k, const u32 *p, int n) {
    printf("\"%s\":[", k);
    for (int i = 0; i < n; i++) printf("%s%u", i ? "," : "", p[i]);
    printf("],\n");
}
static void u16s(const char *k, const u16 *p, int n) {
    printf("\"%s\":[", k);
    for (int i = 0; i < n; i++) printf("%s%u", i ? "," : "", p[i]);
    printf("],\n");
}
static void strs(const char *k, const char * const *p, int n) {
    printf("\"%s\":[", k);
    for (int i = 0; i < n; i++) printf("%s\"%s\"", i ? "," : "", p[i]);
    printf("],\n");
}
int main(void) {
    printf("{\n");
    printf("\"gfx\":[\n");
    for (int g = 0; g < NGFX; g++) {
        /* largest non-empty level */
        int l = NLEVELS_SZ - 1;
        while (l > 0 && !gfx_tab[g][l].ntiles) l--;
        const GfxImg *im = &gfx_tab[g][l];
        printf("%s{\"level\":%d,\"left\":%d,\"top\":%d,\"ncols\":%d,\"strips\":[", g ? "," : "", l, im->left, im->top, im->ncols);
        for (int c = 0; c < im->ncols * 2; c++) printf("%s%u", c ? "," : "", im->strips[c]);
        printf("],\"tiles\":[");
        for (int t = 0; t < im->ntiles * 8; t++) printf("%s%u", t ? "," : "", im->tiles[t]);
        printf("]}\n");
    }
    printf("],\n\"wpn\":[\n");
    for (int w = 0; w < NWEAPONS * 3; w++) {
        const WpnFrame *f = &wpn_frames[w];
        printf("%s{\"pieces\":[", w ? "," : "");
        for (int i = 0; i < f->npieces * 5; i++) printf("%s%d", i ? "," : "", f->pieces[i]);
        printf("],\"tiles\":[");
        for (int t = 0; t < f->ntiles * 8; t++) printf("%s%u", t ? "," : "", f->tiles[t]);
        printf("]}\n");
    }
    printf("],\n\"wpn1\":[\n");
    for (int w = 0; w < NWEAPONS * 3; w++) {
        const WpnFrame *f = &wpn1_frames[w];
        printf("%s{\"pieces\":[", w ? "," : "");
        for (int i = 0; i < f->npieces * 5; i++) printf("%s%d", i ? "," : "", f->pieces[i]);
        printf("],\"tiles\":[");
        for (int t = 0; t < f->ntiles * 8; t++) printf("%s%u", t ? "," : "", f->tiles[t]);
        printf("]}\n");
    }
    printf("],\n\"faces\":[\n");
    for (int s = 0; s < NSKINS; s++) {
        printf("%s[", s ? "," : "");
        for (int i = 0; i < 8 * 96; i++) printf("%s%u", i ? "," : "", face_data[s][i]);
        printf("]\n");
    }
    printf("],\n\"arenas\":[\n");
    for (int a = 0; a < NARENAS; a++) {
        printf("%s{\"map\":[", a ? "," : "");
        for (int i = 0; i < 1024; i++) printf("%s%u", i ? "," : "", lvl_maps[a][i]);
        printf("],\"objs\":[");
        const u8 *o = lvl_objs[a]; int first = 1;
        while (*o != 0xFF) { printf("%s%u,%u,%u", first ? "" : ",", o[0], o[1], o[2]); o += 3; first = 0; }
        printf("],\"spawns\":[");
        for (int i = 0; i < 12; i++) printf("%s%u", i ? "," : "", lvl_spawns[a][i]);
        printf("],\"tex\":[");
        for (int t = 2; t < 16; t++) {
            const u8 *tp = lvl_tex[a][t];
            printf("%s[", t > 2 ? "," : "");
            if (tp) for (int i = 0; i < 64 * 32; i++) printf("%s%u", i ? "," : "", tp[i] & 15);
            printf("]");
        }
        printf("]}\n");
    }
    printf("],\n");
    u16s("lvl_pals", lvl_pals, NARENAS * 16);
    u16s("skin_pals", skin_pals, NSKINS * 16);
    u16s("gen_pal", gen_pal, 16);
    u16s("title_map", title_map, 28 * 40);
    u16s("title_pal", title_pal, 32);
    u32s("font_tiles", font_tiles, 1024);
    u32s("bigdig_tiles", bigdig_tiles, 26 * 8);
    u32s("panel_tiles", panel_tiles, NPANEL_TILES * 8);
    u32s("arrow_tiles", arrow_tiles, 128);
    u32s("radar_tiles", radar_tiles, 128);
    u32s("title_tiles", title_tiles, NTITLE_TILES * 8);
    strs("skin_names", skin_names, NSKINS);
    strs("weapon_names", weapon_names, NWEAPONS);
    strs("level_names", level_names, NARENAS);
    printf("\"G_SKIN0\":%d,\"NSKINGFX\":%d,\"NSKINS\":%d,\"NARENAS\":%d,\"NWEAPONS\":%d\n}\n",
           G_SKIN0, NSKINGFX, NSKINS, NARENAS, NWEAPONS);
    return 0;
}
