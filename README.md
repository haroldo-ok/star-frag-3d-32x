# Star Frag 3D — Sega 32X edition

A port of [Star Frag 3D for the Mega Drive](https://github.com/haroldo-ok/star-frag-3d-md) to the
Sega 32X. It is a split-screen deathmatch for two to four players. You need a Sega Team Player or an
EA 4-Way Play for four human players. Without one, players 3 and 4 are CPU bots. On the 32X the two
SH-2s draw everything, so the Mega Drive edition's shortcuts are gone:

- **Full wall textures.** The renderer maps a complete 64×64 texture on every wall column. The MD
  edition could only draw the top half of each wall and mirror it about the horizon.
- **Distance lighting.** Every arena has a 32-level colour map that fades towards its own fog colour.
  - Walls and sprites get darker with distance, and floors and ceilings get darker row by row.
  - Walls facing north or south are a little darker. This replaces the MD edition's separate dark
    textures.
  - Explosions, plasma, flames and other light sources are always drawn at full brightness.
- **Sprites scaled at run time.** Each graphic is stored once, at the largest MD size (up to 88 px
  tall), and scaled per frame. The MD edition stored 13 pre-scaled sizes. The scaled sprites are
  clipped per column against the walls' depth buffer.
- **Textured floors, ceilings and open sky.** Each arena has its own floor texture.
  - Five arenas have a textured ceiling with light panels.
  - The other five have an open sky: a 512-column panorama that turns with the player. The skies
    are a starfield with a ringed planet, a toxic haze over a refinery skyline, fire over jagged
    peaks, a dusk city and clouds over mountains.
- **Four players with a multitap.** The game supports the Sega Team Player (port 1) and the EA 4-Way
  Play. It detects the adapter at boot and again each time the match setup opens.
  - The screen splits into quadrants for three or four players.
  - In a three-player match the fourth quadrant shows the scoreboard.

All of the MD edition's content is still here, and the rules are unchanged:

- 10 arenas
- 12 skins
- 11 Brutal Doom weapons
- items and power-ups
- the CPU opponent, now one bot per CPU player
- the HUDs, the title with its animated sheen, and the results screen

![screens](shots/montage32x.png)

`rom/starfrag32x.32x` is a 2 MB ROM. It has only been tested in PicoDrive, run headless through
libretro. **It has not been run on a real 32X.**

## Controls (3- or 6-button pads)

| button | action |
|---|---|
| Up / Down | walk forward / back |
| Left / Right | turn |
| A + Left / Right | strafe |
| B | fire (hold for auto-fire); after being fragged, respawn |
| C | next weapon |
| Start | pause (any human player) |

**Match setup:**

- Up/Down picks a line, Left/Right changes it, and Start begins the match.
- PLAYERS sets 2, 3 or 4. Each extra player can be HUMAN or CPU, but players 3 and 4 can be human
  only with an adapter.
- Touching Left/Right on pads 2–4 makes that player a human and changes their skin.

## How it works

**CPUs.**

- The master SH-2 runs the game rules, draws views 0 and 2, and draws the HUD.
- The slave SH-2 draws views 1 and 3, and mixes the sound effects in its DMA interrupt.
- The views are disjoint rectangles of the uncached framebuffer, so neither CPU waits for the other
  until the flip.
- The slave purges its cache at the start of each frame so it sees the master's new game state.
- The handshake is COMM6, and the master's wait is bounded.

**Renderer** (`src/render.c`, both CPUs):

- Each view is 76 rays, each 2 px wide. A ray is one 16-bit framebuffer write per row, with both
  pixels the same colour and a doubled colour map.
- Walls use a DDA over the 32×32 map.
- Floors are drawn row by row. The eye is at half the wall height, so the ceiling row mirrored about
  the horizon hits the same texel. One texel walk feeds the floor and the ceiling (or the sky).
- The inner loops use only unsigned shifts, because a signed shift by 6–10 is a libgcc call on the
  SH-2. Removing those calls took the frame rate from 32 to 51 fps in PicoDrive.

**68000** (`md/m68k_crt1.s`, runs from Work RAM):

- Reads the pads: the two ports, a Team Player (TH/TR handshake, 3- and 6-button pads) or a 4-Way
  Play.
- Counts VBlanks.
- Plays the MD edition's music on the YM2612 and PSG. All of it is from Brutal Doom: each arena
  has its own deathmatch track (D_DM05, 06, 07, 08 or 10), D_DM08 is also the title theme, and an
  excerpt of D_DM07 is the victory jingle, which plays once instead of looping.
  - `tools/build_assets.py` converts each VGM to a frame stream. The songs only wait in whole
    frames, so the player runs one frame per VBlank.
  - The DAC drum hits are sent to the slave SH-2 through COMM4 and mixed through the PWM with the
    effects.

**Sound** (`src/sound.c`):

- 5 voices: one for each player's Brutal Doom effects (with the MD edition's priorities) plus the
  drums.
- 13,300 Hz PWM, fed by DMA from ping-pong buffers. This is the Doom 32X Resurrection recipe.

**COMM registers**

| register | use |
|---|---|
| COMM0/2 | music requests and multitap detection |
| COMM4 | drums |
| COMM6 | render handshake |
| COMM8/10 | four pad bytes |
| COMM12 | VBlank counter |
| COMM14 | adapter type and pads present |

Measured in headless PicoDrive. These are relative figures only: PicoDrive models neither the SH-2
caches nor SDRAM wait states, so real hardware will be slower.

| situation | frames per second |
|---|---|
| 2 players | ~51 |
| 4 players (4 views) | ~30 |

## About the wall textures

The Brutal Doom wall textures are not in this repository. The MD edition keeps only the top 32 rows
of each (in `src/gen/textures.c`), quantised to 11 colours per arena.
`tools/build_assets.py` works in one of two ways:

- **With `BDPK3=/path/to/extracted/brutalv21.pk3`:** it reads the original full textures
  (`tools/bdlib.py` and `tools/wad.py` come from the MD edition).
- **Without it:** it stacks the stored rows twice and darkens the bottom few rows like a kick plate.
  The result is unmirrored, but it repeats.

The ROM in this repository was built without the pk3. Rebuild with `BDPK3` set to get the real
textures. The floors, ceilings and skies are procedural, made by `tools/build_assets.py`.

## Building

You need Chilly Willy's devkit from [viciious/32XDK](https://github.com/viciious/32XDK) in
`/opt/toolchains/sega`, and python3 with Pillow and numpy. `./setup.sh` installs the devkit and builds
the test emulator.

    make            # -> rom/starfrag32x.32x
    make check      # + static ROM checks (tests/verify_rom.py)
    make test       # + headless PicoDrive scenarios (tests/run_tests.py)
    make host       # desktop build of the rules + renderer (obj/host_sim)

`assets_md/md_assets.json` is the MD edition's generated data. `tools/dump_md.c` makes it by
compiling that repository's `src/gen/*.c` on the host. To regenerate the 32X assets from it, run:

    make assets

## Tests

`tests/run_tests.py` boots the real ROM in PicoDrive (`tests/harness.c`), drives all four pads and
checks two things. It checks the frames (lit, textured, changing). It also checks the game state,
which it reads back from the `g_beacon` struct in SDRAM. For that it needs two small hooks added to
the core (`tests/picodrive_hooks.patch`). The scenarios are:

- **boot:** title → setup → a 2-player match. Walking, turning, firing, the PWM effects starting,
  pause and resume, and audio output.
- **every arena:** all 10 render walls, floor and ceiling or sky.
- **four_team / four_ea:** a Team Player or a 4-Way Play is detected. Pads 2–4 join, each drives its
  own player, and all four quadrants render.
- **three:** three players with two CPU bots, and the scoreboard quadrant.
- **bot:** the CPU hunts down and frags an idle player 1.
- **match_end:** a 3-minute time limit runs out, the results screen appears, and Start returns to
  the setup.

`obj/host_sim` runs the same rules and renderer on the desktop with all players as bots, with
AddressSanitizer and UBSan, and writes PPM frames. A 20,000-tick run with four bots finished without
errors.

## Credits

- **Original game:** Star Frag 3D (Master System) and its Mega Drive edition by haroldo-ok.
- **Weapons, wall textures, item sprites, sound effects and all music tracks:** Brutal Doom v21 by
  Sergeant_Mark_IV and contributors.
- **Player skins and HUD faces:** the 150 Doomguy Skins pack compiled by Doomkid. The pack credits
  the individual skin authors.
- **Palette:** Freedoom (BSD licence, `tools/doompal.COPYING`).
- **32X start-up code, the 68000 boot blob and the video/PWM set-up:** Chilly Willy's devkit, as
  used by the noudar-32x port. The PWM DMA scheme follows Doom 32X Resurrection by Victor Luchits.
- **Toolchain:** Chilly Willy's Sega devkit (32XDK).
