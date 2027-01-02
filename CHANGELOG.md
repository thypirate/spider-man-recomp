# Changelog

This file lists notable changes to the Spider-Man recompilation, for players and contributors.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow
[Semantic Versioning](https://semver.org); the `VERSION` file holds the current one, set by each release's
`chore: release X.Y.Z` commit (see `docs/RELEASING.md`). Releases are build kits on the GitHub Releases page.

Settings written as `SM_...=value` are environment variables for test runs. Players set the same options in the
launcher.

## [Unreleased]

### Added

- The launcher tells you when a new version is out. It asks GitHub at most once a day and downloads nothing. You can
  turn it off under Settings, General.

## [0.2.0] - 2027-01-01

### Added

- **Quick Controls.** Spider-Man turns about 1.4 times as fast with the stick or D-pad. The L1 aim reaches full speed
  about one and a half times as soon, but its full speed is unchanged. Attacks, zips, cutscenes and turns in the air
  keep their timing. On by default. "Original" brings back the PlayStation timing: Mods > Quick Controls in the
  launcher, or "Turning and aiming" on the Game page of the in-game menu (F10).
- **Cleaner movies.** Movies are now scaled with the Enhanced filter: it softens the compression blocks and smooths the
  colour edges. No AI is used, and the levels look the same as before. OpenGL only. For the original pixels, set Movie
  filtering to Nearest in the launcher under Display > Image filtering.

### Fixed

- **Buttons and sticks no longer reach the screen late because of VSync.** VSync is now off by default. With VSync on,
  finished pictures waited in a queue for the display. The game still runs at 60 fps. If the picture tears, turn VSync
  on under Settings > Display in the launcher. A VSync setting you have already saved stays as it is.
- **Vulkan: changing the aspect ratio during play can no longer hang the game** or upset the graphics driver. After a
  serious graphics error, the picture now stops while the game keeps running, instead of a crash. Only builds made with
  the Vulkan SDK installed have the Vulkan renderer. OpenGL, the default, never had this fault.

### Changed

- **Framework updated to PSXRecomp 2dd5406b**, which includes the Vulkan fix above. It also includes a controller
  fix for another game; this game did not show that fault.

## [0.1.1] - 2026-12-30

### Fixed

- **`HOW_TO_RUN.txt` is now next to the built game after every kind of build.** Before, only `Build_From_Disc.cmd`
  copied it into `build-release`; the setup window and `--prepare` did not.
- **Build kits no longer hold screenshots.** The README picture and the framework's pictures of other games are left
  out. The release check now refuses any picture that is not on its list.

### Changed

- **Framework updated to PSXRecomp b0ffcf29.** Disc reads right after the game pauses the disc now take as long as on a
  console. Vulkan now follows the dithering setting; OpenGL is unchanged. With the free OpenBIOS, a number followed by
  letters in a game's data files is now read correctly. **Save states made with OpenBIOS in an older build no longer
  load**; memory cards still work, and save states made with your own BIOS are not affected.
- **The launcher has its own pictures of the controller and the memory card.** They replace product photos that showed
  another company's logos.
- **The game has its own app icon**, a spider web, instead of the general PSXRecomp one.
- **More of the setup code is shared with the other ports.** No change in play.

## [0.1.0] - 2026-12-30

The first release.

### Added

- **Build kits.** A kit builds the game on your computer from your own disc (USA, SLUS-00875). On Windows, use
  `SpiderMan.exe` or `Build_From_Disc.cmd`; on Linux and macOS, `build_from_disc.sh` or `play.sh`. The build checks the
  disc and recompiles the boot program and the 30 code modules in `CD.WAD`. Kits hold no game data, recompiled game code
  or Sony BIOS. The free OpenBIOS is used unless you add your own SCPH-1001 dump.
- **Smooth 60 fps.** Levels update 60 times a second instead of 30. Spider-Man, enemies, effects and the camera keep
  their original speed; menus and movies run as on the PS1. `SM_RATE=30` gives the original rate for a test run.
- **Widescreen.** The picture fits the screen by default, up to ultrawide (21:9). Levels show more at the sides, the HUD
  stays in place, and the pause and game-over screens fill the width. Other menus and loading screens stay 4:3, with
  black or filled side bars. `SM_WIDESCREEN=4:3` gives the original picture.
- **Full-width movies.** At 16:9 the letterboxed movies reach both sides of the screen and lose a thin strip at the top
  and bottom. On ultrawide screens they grow too, but keep side bars. Pictures that fill the 4:3 screen, like the
  Activision logo, keep their size. `SM_MOVIE_FIT=original` keeps the original size.
- **Full models for distant characters.** Characters far from the camera keep their full model, so they no longer change
  shape as they come closer. `SM_FULL_MODELS=0` gives the original.
- **Analog pad.** The game switches the pad to analog itself, as on the console; the Analog button still works. With
  several pads connected, the one you press a button on takes over.
- **Left-stick menus.** The left stick moves through the game's menus like the D-pad, and through the port's own menu.
  `SM_MENU_STICK=0` switches it off in the game's menus for a test run.
- **Console-accurate XA audio.** Music and speech are resampled the way the PlayStation does it.
- **Steady Geometry**, off by default. Walls, floors and characters no longer wobble. "Light", its default mode, costs
  little speed. "Full" also keeps textures from bending, but needs a fast CPU to hold Smooth 60 fps.
  `SM_GEOMETRY=0|light|full` sets it for a test run.
- **View Distance**, off by default. "Farther (1.5x)" moves the fog farther away, so the levels show more. The fog keeps
  its colour and fade.
- **Right-stick camera.** The right stick turns the camera around Spider-Man and looks up and down; let go and the
  game's own camera carries on. Up and down can be inverted or switched off. While he hangs on a ceiling, the camera
  stays in the room. `SM_CAMERA=0` gives the original.
- **Smooth animation changes.** At Smooth 60 fps, Spider-Man and most characters move from one animation into the next
  over a tenth of a second instead of snapping to it. Only the picture changes. `SM_BLEND=0` gives the original.
- **No control during cutscenes.** Spider-Man cannot move while an in-game cutscene is running. This is always on.
- **Cutscene bars.** "Filled", the default, fills the screen in widescreen cutscenes and keeps the original framing.
  "Black bars (original)" keeps the bars. They always stay in the aiming view, at 4:3, and where they hide the end of
  the set: in Scorpion's opening scene, and in Venom's on screens narrower than 16:9.
- **In-game menu** in the game's own style, drawn for this port. F10, Ctrl+L, or Select + L3 on a controller opens it.
  Its five pages are Display, Graphics, Audio, Game and System; L1 and R1 change page, and the mouse works too.
  Changes are saved and show in the launcher. Some settings restart the game when the menu closes, and the menu says
  so: save first. It needs the OpenGL renderer; the others keep a small menu.
- **Save states screen** in the same style. F7, or Select + R1 on a controller, shows the slots and the selected slot's
  picture.
- **Launcher in the same style.** The launcher, its settings and the first-start setup use the menu's scanlines, webs,
  colours and font.
- **RecompLauncher profile.** Each kit has a `recomplauncher.json`, so RecompLauncher can ask for your disc, start the
  game and find your memory card saves.

### Known issues

- The Linux and macOS kits have only been test-built without the game. Nobody has built the game from a disc or played
  it there yet.
