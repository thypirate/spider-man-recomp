# Spider-Man Recompiled
Static recompilation of **Spider-Man** (PlayStation, USA, SLUS-00875) built on
[psxrecomp](https://github.com/mstan/psxrecomp), using the fork
[thypirate/psxrecomp](https://github.com/thypirate/psxrecomp) for this game's fixes.

> [!WARNING]
> **Work in progress.** This is an unofficial port and there is no release yet. The game builds and runs on
> Windows; it is being playtested before the first release. You need your own copy of the game, which is not
> included. A BIOS dump of your own console is recommended; without one the free OpenBIOS is used.

# Status

- **Disc**: USA (SLUS-00875), one data track. Music and speech are XA audio on the data track. The build checks the
  data track's checksum and refuses other versions.
- **Game code**: the boot program and the 30 code modules the game loads from `CD.WAD` (enemies, bosses, level
  scripts, training) are all recompiled to native code.
- **Levels**: all 34 levels and the 18 training stages load and run on Windows; a full playthrough test is under
  way.
- **Next**: the build kits for Windows, Linux and macOS are ready for testing; a full playtest comes before the first
  release.

# Features

On by default, on the launcher's Mods page, where it can be switched back to the original. The levels, characters
and controls stay as they were.

- **Smooth 60 fps**: the levels update every vblank, 60 times a second instead of 30. Spider-Man, enemies, effects and
  the camera keep their original speed. Menus and movies run as on the PS1.
- **Widescreen**: it fits your screen, from 4:3 up to ultrawide (21:9) monitors, or stays at 16:9. The levels show
  more at the sides and the HUD stays in place. Menus and loading screens stay 4:3, with black or filled side bars.
- **Cutscene bars**: "Filled" keeps the original framing and fills widescreen cutscenes. "Black bars (original)" keeps
  the PS1 bars.
- **Full-width movies**: the letterboxed movies are enlarged to the sides of a wide screen and can lose a thin
  strip at the top and bottom. Pictures that fill the 4:3 screen, like the Activision logo, keep their size.
- **Full models at a distance**: characters far from the camera keep the model they have up close; on the PS1 they
  switched to simpler models and changed shape as they came closer. What the original leaves out at a distance stays
  out.
- **Right-stick camera**: the right stick, which the game never used, turns the camera around Spider-Man and
  looks up and down (up and down can be inverted or switched off); let go and the game's own follow camera carries
  on. Boss fights and scripted cameras keep the game's camera.
- **Smooth animation changes**: with Smooth 60 fps, Spider-Man and most characters move from one animation into the
  next (idle, walk, fight, crawl, swing) over a tenth of a second instead of snapping to it. Only the picture changes;
  speed, timing and hits stay the game's.

Always on:

- **No control during cutscenes**: Spider-Man cannot move while an in-game cutscene is running. You get control back
  when the scene is over or skipped (X).
- **Analog pad**: the game switches the pad to analog itself, as on the console; the Analog button still works. With
  several pads connected, the one you press a button on takes over.
- **Left-stick menus**: the left stick moves through the menus like the D-pad.
- **Console-accurate XA audio**: music and speech are resampled the way the PlayStation does it.

Off by default:

- **Steady Geometry** (PGXP): walls, floors and characters no longer wobble. "Light" does that at a small cost in
  speed. "Full" also keeps textures from bending; it is heavy and needs a fast CPU to hold Smooth 60 fps.
- **View distance** (Farther, 1.5x): the fog starts farther away, so the levels show more far buildings; the fog
  keeps its colour and fade. It costs a little speed in the busiest roof levels.

|           |                              |
| --------- | ---------------------------- |
| Players   | 1                            |
| Region    | USA                          |
| Discs     | 1                            |
| Developer | Neversoft                    |
| Publisher | Activision                   |
| Year      | 2000                         |

# How to play

You need:

- **Your own copy of Spider-Man** (PlayStation, USA, SLUS-00875), dumped as BIN + CUE.
- **Recommended: an SCPH-1001 BIOS** dumped from your own console. Without one, the bundled
  [OpenBIOS](https://github.com/grumpycoders/pcsx-redux) (a free PS1 BIOS) is used.

There is no release yet. Releases will be **build kits**, not the game: the source plus a launcher that builds the
game on your computer from your own disc. A kit holds no game code, disc data or Sony BIOS.

# Build from source

For development. On Windows, in Git Bash, with the retcomm `cmake-clang-v1` toolchain pack:

```bash
git submodule update --init --recursive
source ~/.local/share/retcomm/toolchains/cmake-clang-v1/latest/env.sh
./psxrecomp/tools/ci/build_emitters.sh --build-dir build-win-recompiler
export PSXRECOMP_GAME="$PWD/build-win-recompiler/psxrecomp-game.exe" PSXRECOMP_BIOS="$PWD/build-win-recompiler/psxrecomp-bios.exe"
python psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . \
  --disc "disc/Spider-Man (USA).cue" --bios bios/SCPH1001.BIN
# Configures, builds, and stages overlay_toolchain/ beside the runtime so
# streamed overlays can be compiled to native code (a bare cmake build
# skips that stage and leaves every overlay gap interpreted).
python psxrecomp/psxrecomp_cli.py rebuild --config game.toml --project-root . --build-dir build-win --no-pgo
build-win/SpiderMan_Recompiled.exe
```

Put your dumps in `disc/` and `bios/` first (both are gitignored). `generated/`, the game code recompiled from
your disc, stays on your machine and is never committed.

Cover art for a source build goes in `build-win\artwork\SLUS-00875\`. A file with `front` in its name is shown
first.

# Folder structure

```text
spider-man-recomp/
├── game.toml, game_options.toml   title config: disc identity, video defaults, options
├── symbols.toml, psx_symbols.h    names of identified game routines and addresses
├── seeds/, codegen_setup.*        recompiler inputs (function entry points)
├── catalog_identity.json, disc_probe.json, .recomp.json   disc identity from the scaffold's probe
├── src/                           this game's hooks: 60 fps (sm_rate.c), widescreen and movies (sm_widescreen.c),
│                                  steady geometry (sm_geometry.c), full distant models (sm_detail.c),
│                                  view distance (sm_distance.c), right-stick camera (sm_camera.c),
│                                  no control during cutscenes (sm_cutscene.c), cutscene bars (sm_bars.c),
│                                  left-stick menus (sm_menu_stick.c)
├── aot/                           ahead-of-time list for the code modules in CD.WAD
├── mods/preloaded/                option packages, one per feature (Mods page in the launcher)
├── assets/                        the app icon
├── packaging/                     release recipe and player instructions
├── scripts/                       packaging scripts
├── tools/                         symbol sync
├── psxrecomp/                     the framework (submodule: thypirate/psxrecomp fork)
├── recomp-ui/                     the launcher (submodule: thypirate/recomp-ui fork)
└── VERSION                        base version
```


# Legal

This port's original code is licensed under the [MIT License](LICENSE). The exceptions are the files that come
from the [PSXRecomp](https://github.com/mstan/psxrecomp) project template, listed in
[LICENSE-PolyForm.md](LICENSE-PolyForm.md): they stay under the PolyForm Noncommercial License 1.0.0, like
[PSXRecomp](psxrecomp/LICENSE) itself. `recomp-ui/` has its own [MIT license](recomp-ui/LICENSE).

Builds and build kits include PSXRecomp, so they are for noncommercial use only. PSXRecomp's
[additional permissions](psxrecomp/PERMISSIONS.md) (free access, voluntary donations) apply to them. Releases must be
free to download and play.

Spider-Man and its characters and artwork belong to their respective owners. This project is not affiliated with or
endorsed by them. No game data is included.

You must own the original game. Disc images under `disc/` are gitignored and
must never be committed. Retail BIOS dumps are not redistributed and no C
derived from one may be committed; releases run on the bundled MIT OpenBIOS.


# Credits

- **Spider-Man** (PlayStation): developed by Neversoft and published by Activision. No game data is included in this
  project (see the disclaimer below).
- **[PSXRecomp](https://github.com/mstan/psxrecomp)** by mstan: the static recompilation framework this port is
  built on. This game's framework fixes live in the [thypirate/psxrecomp](https://github.com/thypirate/psxrecomp)
  fork.
- **[recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui)**: the launcher, used through the
  [thypirate/recomp-ui](https://github.com/thypirate/recomp-ui) fork.
- **[Krona One](https://fonts.google.com/specimen/Krona+One)** by Sorkin Type Co and
  **[Selawik](https://github.com/microsoft/Selawik)** by Microsoft (both SIL Open Font License 1.1): the fonts of the
  in-game menu and the save states screen; Krona One is the launcher's too.
- **[OpenBIOS](https://github.com/grumpycoders/pcsx-redux)** from the PCSX-Redux project: the free PS1 BIOS
  bundled with releases.
- **[Beetle PSX](https://github.com/libretro/beetle-psx-libretro)** (Mednafen): the reference emulator the
  recompiled game is tested against.
- **[Ghidra](https://github.com/NationalSecurityAgency/ghidra)** and **[REA](https://github.com/morluto/rea)**:
  reverse engineering of the game's code.
- **[spider-man-decomp](https://github.com/SomeoneIsWorking/spider-man-decomp)** by Barış Hamil (MIT): its symbol map
  and notes on the game are a reference for our own analysis.
- **[SDL3](https://github.com/libsdl-org/SDL)**, libchdr, zlib, libwebp, toml11, stb_image, xxHash, json11,
  TinyCC and the other libraries listed in
  [psxrecomp/THIRD_PARTY_ATTRIBUTION.md](psxrecomp/THIRD_PARTY_ATTRIBUTION.md).


# Disclaimer

This is a ai-assisted human-led project, meaning the code, framework fixes and reverse engineering analysis are largely ai-written but i always test the builds and features to make sure the game runs 100% with no issues.
