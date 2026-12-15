# Star Frag 3D — Sega 32X edition

A port of [Star Frag 3D for the Mega Drive](https://github.com/haroldo-ok/star-frag-3d-md) to the
Sega 32X. It is a deathmatch for two to four players: one human against the CPU in a full-width
view, or split screen for two to four. You need a Sega Team Player or an EA 4-Way Play for four
human players. Without one, players 3 and 4 are CPU bots. On the 32X the two SH-2s draw everything,
so the Mega Drive edition's shortcuts are gone:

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

All of the MD edition's content is here, including everything from its second update:

- 10 arenas, 12 skins, 11 Brutal Doom weapons, items and power-ups
- **Versus and Campaign modes.**
  - **Versus rules:** Deathmatch (frag limit), Last Man Standing (limited lives; with three or four
    players the last one with lives left wins), Instagib (railguns only, one hit kills) and Pistols
    only. Weapon Stay can be turned on with any of them.
  - **CPU skill** (easy, normal, hard) and **CPU style:** *Balanced*, *Camper* (grabs the biggest gun,
    then guards its spot), *Rusher* (shotguns and flamer, always charging) and *Sniper* (railgun and
    rifle, keeps its distance). With several CPU players, each one is a separate bot with that style.
  - **Campaign:** a ladder through the 10 arenas, one opponent per stage, getting harder as you go.
    Beating stage *n* unlocks arena *n+1* for Versus; arenas 1–4 are always open.
- **One human against the CPU gets one full-width 304-px view** (two humans or more get split screen).
  Both SH-2s draw it, one half each.
- **Detail:** High draws 2-px columns, Low 4-px columns (about twice as fast).
- **Camera shake** on hits and nearby explosions, and in the full-width view a red flash on hits, a
  gold one on pickups and a red tint while Berserk lasts.
- **Battery save:** the settings, campaign progress and player 1's lifetime record (wins, matches,
  frags) are kept in save RAM.
- **50 Hz consoles** run 6 game ticks per 5 VBlanks, so play speed matches 60 Hz.
- The HUDs, the title with its animated sheen, the results screen, and the Brutal Doom soundtrack
  (one track per arena; the victory jingle plays once). The music now pauses and resumes in place.

![screens](shots/montage32x.png)

`rom/starfrag32x.32x` is a 2 MB ROM with 8 KB of battery-backed save RAM. It has only been tested
in PicoDrive, run headless through libretro, at 60 Hz and 50 Hz. **It has not been run on a real
32X.**

Not carried over from the MD update: **Sega Mouse support.** PicoDrive's libretro core can't emulate
a mouse, so it couldn't be tested, and I left it out rather than ship untested 68000 code.

## Controls (3- or 6-button pads)

| button | action |
|---|---|
| Up / Down | walk forward / back |
| Left / Right | turn |
| A + Left / Right | strafe |
| B | fire (hold for auto-fire); after being fragged, respawn |
| C | next weapon |
| X / Y / Z (6-button pad) | cycle close-range (pistol, shotguns, flamer) / automatic (rifle, minigun, plasma) / heavy (grenades, rockets, railgun, BFG) |
| Start | pause (any human player) |

**Match setup:**

- Up/Down picks a line, Left/Right changes it, and Start begins the match.
- MODE switches between Versus and Campaign.
- PLAYERS sets 2, 3 or 4. Each extra player can be HUMAN or CPU, but players 3 and 4 can be human
  only with an adapter.
- Touching Left/Right on pads 2–4 makes that player a human and changes their skin.
- After a campaign stage, Start plays the next stage (or retries a lost one) and C returns to the
  menu.

The X/Y/Z buttons work on 6-button pads in the two ports and through a Team Player. The 4-Way Play
reads pads as 3-button.

## How it works

**CPUs.**

- The master SH-2 runs the game rules, draws the even render jobs and the HUD.
- The slave SH-2 draws the odd jobs, and mixes the sound effects in its DMA interrupt.
- A job is a range of one view's rays. Split screen has one job per view (views 0 and 2 on the
  master, 1 and 3 on the slave); the full-width view is two jobs, one half each, and the master
  draws the weapon on top once both halves are done.
- The views are disjoint rectangles of the uncached framebuffer, so neither CPU waits for the other
  until the flip.
- The slave purges its cache at the start of each frame so it sees the master's new game state.
- The handshake is COMM6, and the master's wait is bounded.

**Renderer** (`src/render.c`, both CPUs):

- A split view is 152 px wide and the full-width view 304 px. Rays are 2 px wide (high detail) or
  4 px (low). A ray is one or two 16-bit framebuffer writes per row, with a doubled colour map.
- The first-person weapons are the MD edition's frames, which place each gun where Doom does: at the
  bottom of the view, with the muzzle reaching just past the middle so the horizon (and anyone
  standing on it) stays visible. The split views use the size the MD edition uses there.
- Walls use a DDA over the 32×32 map.
- Floors are drawn row by row. The eye is at half the wall height, so the ceiling row mirrored about
  the horizon hits the same texel. One texel walk feeds the floor and the ceiling (or the sky).
- The inner loops use only unsigned shifts, because a signed shift by 6–10 is a libgcc call on the
  SH-2. Removing those calls took the frame rate from 32 to 51 fps in PicoDrive.

**68000** (`md/m68k_crt1.s`, runs from Work RAM):

- Reads the pads: the two ports (3- and 6-button), a Team Player (TH/TR handshake, 3- and 6-button
  pads) or a 4-Way Play.
- Reads and writes the save RAM for the SH-2. Save RAM sits at cartridge $200000, just past the
  2 MB ROM. It is switched in (with $A130F1) only for the moment of each byte, with interrupts off,
  and the 68000 reaches it through the bank window. Should the ROM grow past 2 MB again, the save
  RAM would hide its top while switched in. So the link already puts all code and small tables, the
  sound effects and the music first, where nothing that could be read meanwhile lies above 2 MB.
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
| COMM0 | requests to the 68000: music (play, stop, pause, resume), multitap detection, save RAM |
| COMM2 | 6-button X/Y/Z of the four pads |
| COMM4 | drums |
| COMM6 | render handshake |
| COMM8/10 | four pad bytes |
| COMM12 | VBlank counter |
| COMM14 | adapter type and pads present |

**Frame rate** (`make bench && python3 tests/bench.py`). Measured in headless PicoDrive while
player 1 walks and turns for 20 s. "Game" is the frame rate you see. A flip waits for the vertical
blank, so each frame shows for 1, 2 or 3 VBlanks (60, 30 or 20 fps) and the figure is an average of
those. "Render" comes from a benchmark build that draws every frame 4 times per flip: it shows how
fast the renderer really is, which the game figure rounds away.

| layout | game HIGH | game LOW | render HIGH | render LOW |
|---|---|---|---|---|
| player 1 vs CPU (one 304-px view) | 51–57 | 60 | 59–60 | 84–97 |
| 2 humans (two 152-px views) | 45–59 | 60 | 53–60 | ~80 |
| 3 players (three views) | 30 | 60 | 41–42 | 61–65 |
| 4 players (four views) | 30 | 60 | 39–40 | ~60 |

(ranges: arenas 1, 2 and 7). PicoDrive models neither the SH-2 caches nor SDRAM wait states, so real
hardware will be slower: read these as relative figures.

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
    make testwin    # test ROM: player 1 wins every match at once (-DTESTWIN)
    make testarms   # test ROM: everyone spawns with every weapon (-DTESTARMS)
    make bench      # benchmark ROM for tests/bench.py (-DBENCH)

`assets_md/md_assets.json` is the MD edition's generated data. `tools/dump_md.c` makes it by
compiling that repository's `src/gen/*.c` on the host. To regenerate the 32X assets from it, run:

    make assets

## Tests

`tests/run_tests.py` boots the real ROM in PicoDrive (`tests/harness.c`), drives all four pads and
checks two things. It checks the frames (lit, textured, changing). It also checks the game state,
which it reads back from the `g_beacon` struct in SDRAM. For that it needs two small hooks added to
the core (`tests/picodrive_hooks.patch`). Most scenarios set their options by writing a save RAM
file (`SF_SRAM`), which also tests save loading. The scenarios are:

- **boot:** title → setup → player 1 vs the CPU in the full-width view, with both halves drawn.
  Walking, turning, firing, the PWM effects starting, pause and resume (music included), audio
  output, and the settings saved to save RAM.
- **two:** a second human joins from pad 2 and gets split screen.
- **every arena:** all 10 render walls, floor and ceiling or sky (unlocked by a finished campaign
  in the save); **locked:** a locked arena isn't playable.
- **four_team / four_ea:** a Team Player or a 4-Way Play is detected. Pads 2–4 join, each drives its
  own player, and all four quadrants render.
- **three:** three players with two CPU bots, and the scoreboard quadrant.
- **bot:** the CPU hunts down and frags an idle player 1.
- **styles:** each CPU personality plays.
- **match_end:** a 3-minute time limit runs out, the results screen appears, the jingle plays once,
  Start returns to the setup with the title theme, and the lifetime record counts the match.
- **detail:** High draws 2-px columns and Low 4-px, and Low renders more frames.
- **rules:** Instagib (everyone holds a railgun, frags happen), Pistols only (nobody finds another
  weapon), Last Man Standing (5 lives each; the match ends when one player is left).
- **six:** on a 6-button pad, Z cycles the heavy weapons, Y picks an automatic and X a close-range
  one (`testarms` ROM).
- **campaign:** stages clear and the next one starts, C returns to the menu, progress is saved, and
  after a power cycle the campaign resumes at the next stage (`testwin` ROM).
- **pal:** walking speed per second is the same at 50 Hz and 60 Hz.

`obj/host_sim` runs the same rules and renderer on the desktop with all players as bots, with
AddressSanitizer and UBSan, and writes PPM frames. 20,000-tick runs with four bots at low detail and
with the full-width view finished without errors.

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
