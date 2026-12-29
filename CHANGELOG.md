# Changelog

This file lists notable changes to the Spider-Man recompilation, for players and contributors.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow
[Semantic Versioning](https://semver.org); the `VERSION` file holds the current one, set by each release's
`chore: release X.Y.Z` commit (see `docs/RELEASING.md`). Releases are build kits on the GitHub Releases page.

Settings written as `SM_...=value` are environment variables for test runs. Players set the same options in the
launcher.

## [Unreleased]

The first release.

### Added

- **Build kits.** Releases are kits that build the game on your computer from your own disc (USA, SLUS-00875). On
  Windows, double-click `SpiderMan.exe`: its setup asks for the disc, installs the build tools and builds the game;
  `Build_From_Disc.cmd` is the alternative. On Linux and macOS, use `build_from_disc.sh` (or `play.sh`, which builds
  on its first start). The build checks the disc and recompiles the game from it, the boot program and the 30 code
  modules the game loads from `CD.WAD` alike. No game data, recompiled game code or BIOS is included; the free
  OpenBIOS is used unless you add your own SCPH-1001 dump.
- **Smooth 60 fps.** The levels update every vblank, 60 times a second instead of 30. Spider-Man, enemies, effects and
  the camera keep their original speed. Menus and movies run as on the PS1. `SM_RATE=30` gives the original rate for
  a test run.
- **Widescreen**, fit to the screen by default, up to ultrawide (21:9) monitors. The levels show more at the sides and
  the HUD stays in place. The pause and game-over screens cover the full width too. Other menus and loading screens
  stay 4:3, with black or filled side bars. `SM_WIDESCREEN=4:3` gives the original picture.
- **Full-width movies.** The letterboxed movies are enlarged to the sides of a wide screen and can lose a thin
  strip at the top and bottom. Pictures that fill the 4:3 screen, like the Activision logo, keep their size.
  `SM_MOVIE_FIT=original` keeps the original size.
- **Full models for distant characters.** Characters far from the camera keep their full model, so they no longer
  change shape as they come closer. `SM_FULL_MODELS=0` gives the original.
- **Analog pad.** The game switches the pad to analog itself, as on the console; the Analog button still works. With
  several pads connected, the one you press a button on takes over.
- **Left-stick menus.** The left stick moves through the game's menus like the D-pad; the port's own menu accepts it
  too. `SM_MENU_STICK=0` switches the game hooks off for a test run.
- **Console-accurate XA audio.** Music and speech are resampled the way the PlayStation does it.
- **Steady Geometry**, off by default: walls, floors and characters no longer wobble. "Light", its default mode,
  does that at a small cost in speed. "Full" also keeps textures from bending; it is heavy and needs a fast CPU to
  hold Smooth 60 fps. `SM_GEOMETRY=0|light|full` sets it for a test run.
- **View Distance**, off by default: "Farther (1.5x)" moves the fog farther away so the levels show more. The fog
  keeps its colour and fade.
- **Right-stick camera.** The right stick turns the camera around Spider-Man and looks up and down; let go and the
  game's own camera carries on. Up and down can be inverted or switched off. While he hangs on a
  ceiling, the camera stays in the room. `SM_CAMERA=0` gives the original.
- **Smooth animation changes.** At Smooth 60 fps, Spider-Man and most characters move from one animation into the next
  over a tenth of a second instead of snapping to it. Only the picture changes. `SM_BLEND=0` gives the original.
- **No control during cutscenes.** Spider-Man cannot move while an in-game cutscene is running. It always stays on.
- **Cutscene bars**, filled by default: widescreen cutscenes fill the screen with the original framing. "Black bars
  (original)" keeps the bars. The bars stay in the aiming view, at 4:3, and where they hide the
  end of the set: in Scorpion's opening scene, and on screens narrower than 16:9 also in Venom's.
- **In-game menu.** F10, Ctrl+L, or Select + L3 on a controller opens a full menu
  in the game's own style: a wheel with hooked arms on purple scanlines, drawn for this port in coarse pixels.
  Five pages: Display (fullscreen, window size, scanlines, smoothing, dithering), Graphics (renderer, internal
  resolution, PGXP, antialiasing, CRT filter), Audio (volume), Game (camera stick, view distance and steady walls)
  and System (pause, restart, return to the launcher, quit). L1 and R1 change page, and the mouse works too. Changes are
  saved and show in the launcher. Some settings restart the game when the menu closes, and the menu says so: save first.
  The menu needs the OpenGL renderer; the others keep the small one.
- **Save states screen in the same style.** F7 shows the slots on the wheel's arms, with the selected slot's picture in
  its middle.
- **Launcher in the same style.** The launcher, its settings and the first-start setup that builds the game from your
  disc use the menu's scanlines, webs, colours and font.
- **RecompLauncher profile.** Each kit has a `recomplauncher.json`, so RecompLauncher can ask for your disc, start
  the game and find your memory card saves.

### Known issues

- The Linux and macOS kits have not been built or played yet.
