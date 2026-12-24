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
- **Widescreen**, 16:9 by default, or fit the window up to 21:9. The levels show more at the sides and the HUD stays
  in place. Menus and loading screens stay 4:3, with black or filled side bars. `SM_WIDESCREEN=4:3` gives the
  original picture.
- **Full-width movies.** The letterboxed movies are enlarged to the full height of a wide screen, uncropped. The logos
  keep their size. `SM_MOVIE_FIT=original` keeps the original size.
- **Full models for distant characters.** Characters far from the camera keep their full model, so they no longer
  change shape as they come closer. `SM_FULL_MODELS=0` gives the original.
- **Analog pad.** The game switches the pad to analog itself, as on the console; the Analog button still works. With
  several pads connected, the one you press a button on takes over.
- **Console-accurate XA audio.** Music and speech are resampled the way the PlayStation does it.
- **Steady Geometry**, off by default: walls, floors and characters no longer wobble and textures no longer bend. It
  is heavy: at Original 30 fps it runs at full speed, at Smooth 60 fps it needs a fast CPU to hold 60.
- **View Distance**, off by default: "Farther (1.5x)" moves the fog farther away so the levels show more. The fog
  keeps its colour and fade.
- **Right-stick camera.** The right stick turns the camera around Spider-Man and looks up and down; let go and the
  game's own camera carries on. Up and down can be inverted or switched off. `SM_CAMERA=0` gives the original.
- **Smooth animation changes.** At Smooth 60 fps, Spider-Man and most characters move from one animation into the next
  over a tenth of a second instead of snapping to it. Only the picture changes. `SM_BLEND=0` gives the original.
- **No control during cutscenes.** Spider-Man can be moved again when an in-game cutscene is over or skipped (X). The
  PS1 game gives control back a moment early in some cutscenes. `SM_CUTSCENE_LOCK=0` gives the original.
- **RecompLauncher profile.** Each kit has a `recomplauncher.json`, so RecompLauncher can ask for your disc, start
  the game and find your memory card saves.

### Known issues

- The Linux and macOS kits have not been built or played yet.
