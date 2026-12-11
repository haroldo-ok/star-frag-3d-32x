/* Star Frag 3D (32X) - shared definitions.
 *
 * The game rules are the Mega Drive edition's (src/game.c, src/bot.c there),
 * generalised from two players to up to four.  Positions are 8.8 fixed point
 * map cells (the map is 32 x 32), angles are 1/1024 turns. */
#ifndef GAME_H
#define GAME_H
#include <stdint.h>
#include "gen/assets.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;

#define MAXPL 4

/* pad bits (game-side) */
#define K_UP     1
#define K_DOWN   2
#define K_LEFT   4
#define K_RIGHT  8
#define K_FIRE   16
#define K_STRAFE 32
#define K_NEXT   64
#define K_START  128

/* ---------------------------------------------------------------- objects */
enum { OT_MEDKIT, OT_ARMOR, OT_AMMO, OT_W_SHOTGUN, OT_W_SSG, OT_W_RIFLE, OT_W_MINIGUN, OT_W_GREN,
       OT_W_ROCKET, OT_W_PLASMA, OT_W_FLAME, OT_W_RAIL, OT_W_BFG, OT_POWER,      /* items 0..13 */
       OT_PLASMA, OT_GRENADE, OT_ROCKET, OT_FLAME, OT_BFGBALL,                   /* projectiles */
       OT_EXPLO, OT_PUFF, OT_SPARK, OT_TFOG, OT_BLOOD,                          /* effects */
       NOBJTYPES, OT_NONE = 0xFF };
#define OT_LAST_ITEM OT_POWER
#define OT_LAST_PROJ OT_BFGBALL

enum { W_PISTOL, W_SHOTGUN, W_SSG, W_RIFLE, W_MINIGUN, W_GREN, W_ROCKET, W_PLASMA, W_FLAME, W_RAIL, W_BFG };

typedef struct {
    u16 x, y;          /* 8.8 cells */
    u8 type;
    u8 state;          /* items: 0 present, 1 waiting to respawn */
    u8 owner;
    u8 dmg;
    u16 timer;
    s16 vx, vy;
    u8 anim, pad;
} Obj;
#define MAXOBJ 64

typedef struct {
    u16 x, y, a;
    u8 health, armor, weapon, pad0;
    u16 owned;
    u8 ammo[NWEAPONS];
    s8 frags;
    u8 cool, wframe, bob;
    u8 ouch, grin;
    u8 dead;
    u16 power;
    u8 anim, attack_t, pain_t;
    u8 skin;
    u8 keys, prev;
    u8 msg, msg_t, msg_arg;
    u8 cpu;
    u8 gib;             /* died to an explosion */
    u8 active;          /* takes part in this match */
} Player;

/* match rules and CPU personalities (MD edition 2) */
enum { R_NORMAL, R_LMS, R_INSTAGIB, R_PISTOLS, NRULES };
enum { B_BALANCED, B_CAMPER, B_RUSHER, B_SNIPER, NBOTSTYLES };
enum { FLASH_NONE, FLASH_HIT, FLASH_PICK };

enum { MSG_NONE, MSG_FRAGGED, MSG_FRAGGEDBY, MSG_SUICIDE, MSG_RESPAWN, MSG_POWER, MSG_GOT, MSG_SUDDEN, MSG_SHIELD };
enum { HIT_LEFT = 1, HIT_RIGHT, HIT_FRONT, HIT_BACK };

/* ---------------------------------------------------------------- tables.c */
extern const s16 sin14[1024], sin8[1024];

/* ---------------------------------------------------------------- game.c */
extern u8 map[1024];
extern Obj objs[MAXOBJ];
extern Player pl[MAXPL];
extern u8 nplayers;
extern u8 level, frag_limit, game_result, time_limit, sudden_death, bot_skill;
extern u8 shield[MAXPL], hit_t[MAXPL], hit_dir[MAXPL];
extern u16 time_left;
extern volatile u16 vbl_count;          /* updated by the platform layer */
extern u8 pad_held[MAXPL], pad_press[MAXPL];
extern u8 pad_grp[MAXPL];             /* 6-button X=1 Y=2 Z=4 pressed since last tick */
extern u8 rules, weapon_stay, bot_style;
extern s8 lives[MAXPL];               /* Last Man Standing */
extern u8 shake[MAXPL];               /* camera shake ticks */
extern u8 flash_t, flash_kind;        /* screen flash (single human view only) */
extern u8 vmode;                      /* 1: one human against the CPU, one full-width view */
void level_load(u8 lvl);
void match_new(void);
void game_tick(u8 n);
u8 rand8(void);
u8 los(u16 x0, u16 y0, u16 x1, u16 y1);
u16 approx_dist(s16 dx, s16 dy);
void select_best_weapon(u8 p);
void select_weapon_pref(u8 p, const u8 *pref);
u8 weapon_ammo_ok(Player *P, u8 w);
void project(u16 a, s16 dx, s16 dy, s16 *depth, s16 *lat);
u16 wall_dist(u16 x, u16 y, u16 a);

/* ---------------------------------------------------------------- bot.c */
u8 bot_keys(u8 p);
void bot_reset(void);

/* ---------------------------------------------------------------- platform hooks */
void sfx(u8 id, u8 player);

#endif
