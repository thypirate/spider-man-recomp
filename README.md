# Spider-Man Recompiled

![The recompiled port in widescreen: Spider-Man on a rooftop in the Venom chase](assets/sm-rooftop-chase.jpg)

Static recompilation of **Spider-Man** (PlayStation, USA, SLUS-00875) built on
[psxrecomp](https://github.com/mstan/psxrecomp), using the fork
[thypirate/psxrecomp](https://github.com/thypirate/psxrecomp) for this game's fixes.

> [!NOTE]
> Unofficial port. **The game is playable.** You need your own copy of the game, which is not included. A BIOS dump of
> your own console is recommended; without one the free OpenBIOS is used.

# Status

- **Disc**: USA (SLUS-00875). The build checks the disc and refuses other versions.
- **Game code**: the boot program and all 30 code modules in `CD.WAD` run as native code.
- **Levels**: all 34 levels and 18 training stages run on Windows.
- **Linux and macOS**: kits exist, but nobody has built or played the game there yet.

# Features

On by default. Each one can be switched back to the original on the launcher's Mods page:

- **Smooth 60 fps**: levels run at 60 instead of 30 fps at the original speed. Menus and movies keep PS1 timing.
- **Widescreen**: fits your screen from 4:3 to ultrawide (21:9), or stays at 16:9. Levels show more at the sides, and
  the pause and game-over screens fill the width. Other menus and loading screens stay 4:3.
- **Cutscene bars**: "Filled" fills widescreen cutscenes and keeps the original framing. "Black bars (original)" keeps
  the PS1 bars.
- **Full-width movies**: at 16:9, letterboxed movies reach both sides and lose a thin strip at the top and bottom.
  Ultrawide screens keep side bars, and full 4:3 pictures keep their size.
- **Full models at a distance**: distant characters no longer change shape as they come closer.
- **Right-stick camera**: turns the camera and looks up and down (can be inverted or switched off). Boss fights and
  scripted cameras keep the game's camera.
- **Smooth animation changes**: at 60 fps, Spider-Man and most characters blend between animations instead of snapping.
  Gameplay and timing do not change.

Always on:

- **No control during cutscenes**: Spider-Man cannot move during in-game cutscenes. X or the scene's end restores
  control.
- **Analog pad**: the game switches the pad to analog itself. With several pads, the one you press a button on takes
  over.
- **Left-stick menus**: the left stick moves through menus like the D-pad.
- **Console-accurate XA audio**: music and speech are resampled the way the PlayStation does it.

Off by default:

- **Steady Geometry** (PGXP): walls, floors and characters no longer wobble. "Light", its default mode, costs little
  speed; "Full" also keeps textures from bending, but needs a fast CPU.
- **View distance** (Farther, 1.5x): the fog starts farther away, so the levels show more. It costs a little speed in
  the busiest roof levels.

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
- **Recommended: an SCPH-1001 BIOS** from your own console. Without one, the bundled
  [OpenBIOS](https://github.com/grumpycoders/pcsx-redux) (a free PS1 BIOS) is used.
- Windows 10 or later (64-bit) and about 3 GB of disk space. Nobody has played the Linux and macOS kits yet.

Get the newest **build kit** from [Releases](../../releases) (on Windows,
`SpiderMan-vX.Y.Z-windows-x64-build-kit.zip`). A kit is not the game: it builds the game on your computer from your own
disc. It holds no game code, disc data or Sony BIOS.

1. Extract the kit to a short folder, such as `C:\SpiderMan`.
2. Double-click **`SpiderMan.exe`**. The first start downloads about 200 MB of build tools.
3. Press **Browse Disc** and pick your disc's `.cue` file. A BIOS is optional.
4. Press **Generate & rebuild**. It checks the disc, builds the game in a few minutes and starts it.
5. Double-click `SpiderMan.exe` to play again.

A disc that is not the expected dump stops the build and changes nothing. `Build_From_Disc.cmd` does the same
build in a console window. `BUILD_FROM_DISC.txt` has the full Windows, Linux and macOS steps.

# Report a bug

Found a bug? [Open a bug report](https://github.com/thypirate/spider-man-recomp/issues/new?template=bug_report.yml).
Include the kit version, system, settings and location. A screenshot, short video or save state helps. For a crash or
freeze, attach `psx_last_run_report.json` from the kit or `build-release` folder. It holds folder paths, so replace
your user name first.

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

Put your dumps in `disc/` and `bios/` first (both are gitignored). `generated/`, the game code recompiled from your
disc, stays on your machine and is never committed.

Cover art for a source build goes in `build-win\artwork\SLUS-00875\`. A file with `front` in its name is
shown first.

# Folder structure

```text
spider-man-recomp/
├── game.toml, game_options.toml   title config: disc identity, video defaults, options
├── symbols.toml                   names of identified game routines and addresses
├── seeds/, codegen_setup.*        recompiler inputs (function entry points)
├── catalog_identity.json, disc_probe.json, .recomp.json   disc identity from the scaffold's probe
├── src/                           this game's hooks: 60 fps (sm_rate.c), widescreen and movies (sm_widescreen.c),
│                                  steady geometry (sm_geometry.c), full distant models (sm_detail.c),
│                                  view distance (sm_distance.c), right-stick camera (sm_camera.c),
│                                  no control during cutscenes (sm_cutscene.c), cutscene bars (sm_bars.c),
│                                  left-stick menus (sm_menu_stick.c)
├── aot/                           ahead-of-time list for the code modules in CD.WAD
├── mods/preloaded/                option packages, one per feature (Mods page in the launcher)
├── assets/                        the app icon and the README picture
├── packaging/                     kit scripts and player instructions
├── scripts/                       packaging scripts
├── docs/                          RELEASING.md (how a release is made), TESTING.md (test variables)
├── tools/                         icon drawing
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
- **[PSXRecomp](https://github.com/mstan/psxrecomp)** by mstan: the static recompilation framework. This game's fixes
  live in the [thypirate/psxrecomp](https://github.com/thypirate/psxrecomp) fork.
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
