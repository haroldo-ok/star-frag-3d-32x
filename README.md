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
<<<<<<< HEAD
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
- Plays the MD edition's music on the YM2612 and PSG.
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
=======
| C (or X / Y / Z) | next weapon |
| Start | pause |

**Match setup:** Up/Down picks a line, Left/Right changes it, and Start begins the match. Touching
Left/Right on pad 2 makes player 2 a human and changes player 2's skin.

## What changed from the Master System version

- **Graphics**
  - 2-px columns instead of 4-px.
  - Each view is 152 × 128 instead of 128 × 96.
  - The wall textures come from Brutal Doom, with a 15-colour palette for each arena and lit and
    dark sides.
  - The sky and floor use dithered gradients.
  - Each player skin has its own 15-colour palette, at 13 pre-scaled sizes up to 88 px, with walk,
    attack, pain and a 4-frame death.
  - Explosions gib the player with Brutal Doom blood.
  - The status bar uses big Doom-style numbers.
  - The title screen has a metal logo with an animated sheen.
- **Weapons from Brutal Doom:** pistol, shotgun, super shotgun, assault rifle, minigun, grenade
  launcher, rocket launcher, plasma rifle, flamethrower, railgun and BFG 9000. They use Brutal Doom's
  first-person sprites, pickup sprites and firing sounds.
- **Sound:** SGDK's XGM2 driver.
  - The music is FM (5 channels) plus PSG (3 tones and noise hi-hats) plus DAC-sampled drums (kick,
    snare, tom and crash).
  - All music is from Brutal Doom: deathmatch tracks D_DM05, 06, 07 and 10 (MIDI) and D_DM08
    (Doom MUS format, converted by the generator). D_DM08 is also the title theme, and a 9-second
    excerpt of D_DM07 is the victory jingle, played once.
  - The sound effects are 25 digitized Brutal Doom sounds at 13.3 kHz, with one PCM channel for
    each player.
- **Arenas:** there are 10 instead of 4. The four originals are Outpost Alpha, Reactor Core, Cargo
  Bay and Force Dome. The six new ones are Toxic Refinery, Hell Gate, Bunker 9, Rust Yard, Jungle
  Post and White Lab.
- **Skins:** there are 12 instead of 6. The 6 originals are joined by Slayer, Cowboy, Snake, Santa,
  Frost and Punk, all from the 150 Doomguy Skins pack, each with its own HUD face.

## How it works (short)

- **Two ray-cast views, mirrored walls.** Wall textures are symmetric about the horizon, so only the
  top 64 rows of each view are drawn. Plane A shows the bottom half with the same tiles V-flipped.
  - The views are drawn into a column-major RAM tile buffer by compiled 68000 scalers
    (`src/gen/scalers.s`).
  - Odd rays are interpolated where both neighbours hit the same wall face.
- **Double buffering.** There are two RAM buffers and two VRAM banks, with one plane-A name table
  for each bank.
  - Only the changed tile columns are uploaded.
  - All VDP traffic goes through a job ring that is DMAed in VBlank within a byte budget
    (`src/vdpq.c`).
  - A FLIP job switches plane A and uploads the matching sprite table, so a frame is shown only after
    all of its tiles have arrived.
- **Pre-scaled hardware sprites.** Each graphic is stored as 8-px tile strips at 13 sizes.
  - A strip is hidden when the wall at its centre ray is nearer.
  - Tiles come from a VRAM cache shared by both views.
  - The HUD and divider sit on high-priority plane B, so sprites never leak into the other view.
- **Game time is independent of frame rate,** as on the Master System.

Measured frame rate in the headless emulator (NTSC):
>>>>>>> remotes/genesis/main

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

<<<<<<< HEAD
- **Original game:** Star Frag 3D (Master System) and its Mega Drive edition by haroldo-ok.
- **Weapons, wall textures, item sprites, sound effects and four music tracks:** Brutal Doom v21 by
=======
- **Original game:** Star Frag 3D for the Master System by haroldo-ok, built on the Splat Trooper 3D
  engine design.
- **Weapons, wall textures, item sprites, sound effects and all music tracks:** Brutal Doom v21 by
>>>>>>> remotes/genesis/main
  Sergeant_Mark_IV and contributors.
- **Player skins and HUD faces:** the 150 Doomguy Skins pack compiled by Doomkid. The pack credits
  the individual skin authors.
- **Palette:** Freedoom (BSD licence, `tools/doompal.COPYING`).
- **32X start-up code, the 68000 boot blob and the video/PWM set-up:** Chilly Willy's devkit, as
  used by the noudar-32x port. The PWM DMA scheme follows Doom 32X Resurrection by Victor Luchits.
- **Toolchain:** Chilly Willy's Sega devkit (32XDK).
