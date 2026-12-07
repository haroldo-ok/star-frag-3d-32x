/* Types of the generated asset tables (src/gen/assets.c). */
#ifndef ASSETTYPES_H
#define ASSETTYPES_H

/* A sprite stored once, at its largest size, and scaled at run time.
 * data: u16 column offsets (from data), then per column: top, len, pixels
 * (Doom palette indices; 0 = transparent).  (left, top) place the image's
 * top-left corner relative to its anchor (bottom centre), in image pixels.
 * refhh: the view half-height (8.8) at which the image is drawn 1:1. */
typedef struct {
    short w, h, left, top;
    unsigned short refhh;
    const unsigned char *data;
} SprImg;

typedef struct {
    const unsigned char *walls[8];   /* 64x64, column-major; map value m uses walls[m-1] */
    int nwalls;
    const unsigned char *floor;      /* 64x64, row-major */
    const unsigned char *ceil;       /* 64x64, row-major, or 0 for open sky */
    const unsigned char *sky;        /* SKY_W x SKY_H, column-major, or 0 */
    const unsigned char *colormap;   /* 32 x 256 light levels */
    const unsigned char *map;        /* 32x32 cells */
    const unsigned char *objs;       /* type, x, y ... 255 */
    const unsigned char *spawns;     /* 6 x (x, y) */
    int horizon_color;
} ArenaGfx;

typedef struct {
    const unsigned char *pcm;        /* signed 8-bit, 13,300 Hz */
    unsigned len;
} Pcm;

#endif
