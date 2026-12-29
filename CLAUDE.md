# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repo is

An investigation and static-recompilation project for **Spider-Man (USA), SLUS-00875** (PlayStation, one disc, 2000,
Neversoft / Activision), built on the [PSXRecomp](https://github.com/mstan/psxrecomp) framework (PolyForm
Noncommercial 1.0.0). Two goals, in order:

1. **Understand** how the shipped game works (code modules, main loop and frame pacing, camera, rendering, XA audio)
   from the original bytes. Findings go to `scratchpad.md` with addresses and evidence.
2. **Reproduce and test**: recompile it with PSXRecomp, check the native build against the Beetle PSX reference
   (`psx-beetle`) running the same disc, then add modern features that keep the game's feel (60 fps first).

It uses another engine than the earlier ports: Syphon Filter 1-3 (`thypirate/syphon-filter-1-recomp`, `-2-recomp`,
`-3-recomp`), Porsche Challenge (`thypirate/porsche-challenge-recomp`) and Circuit Breakers
(`thypirate/circuit-breakers-recomp`). Their framework work, build recipe, launcher and release process carry over;
their hook sites, byte patterns and addresses do not. The layout is PSXRecomp's New Project Layout: game code and
config at the root, `psxrecomp/` as a submodule on the fork `thypirate/psxrecomp`, branch `main`, and
`recomp-ui/` (the launcher) on the fork `thypirate/recomp-ui`, branch `master`.

Status (2026-12-24): the game builds and runs natively on Windows. All 34 levels and the 18 training stages load
and run from savestates (full playthrough test under way); the 30 code modules are compiled ahead of time. Merged features: Smooth Motion (60 fps),
widescreen up to 12:5, full-width movies, full models for distant characters, right-stick camera, analog pad by
default, console-accurate
XA resampling, and two options off by default: Steady Geometry (PGXP; the build uses the PGXP flavour; with the option
on, 60 fps needs a fast CPU) and View Distance (fog start 1.5x farther).
No release yet: the build kit tooling is in (Windows kit tested from the disc); the Linux and macOS kit check and the
owner's full playtest come first. Next steps: `plan.md` (local) and the newest entries in `scratchpad.md` (local).

## Disc facts

- One track: data (MODE2/2352), 310,262 sectors. No CD audio. Music, speech and sound come from XA audio in
  `COMPILED.XA` (form 2 sectors) and the `.vab`/`.sfx` banks.
- The boot EXE `SLUS_008.75` loads at 0x80010000 (KSEG0 addresses), entry 0x8008739C, text 0xB6800 bytes. Not packed.
- **More game code is in `CD.WAD`**: its index `CD.HED` names 616 members, among them 30 `.bin` code modules, each with
  a `.rel` of the same name (enemies, bosses, level scripts, training). The game reads `name.bin`, then relocates it
  with `name.rel` (relocator 0x8001BF58) at a base that can change between loads. The framework compiles them ahead
  of time with the `indexed_relocated_members` method (`aot/overlays.json`).
- Movies: 24 `CINEMAS/*.STR` files (MDEC video with XA sound). The EXE also names `TTSLOGO.STR`, which is not on the disc.
- Analog pad: the pad routine 0x8006B514 switches a digital DualShock to analog (unlocked) by itself, so
  `[controller] default_mode = "analog"`. Vibration is supported by the game; its timers run on elapsed vblanks.

## Windows build (primary)

Native build with the retcomm `cmake-clang-v1` pack (llvm-mingw clang 22, UCRT; ships cmake, ninja, zlib, SDL3 and
Python 3.12). Work in Git Bash and source the pack's `env.sh` first in every shell: Git Bash puts its own
`/mingw64/bin` ahead of the toolchain, and a foreign `libstdc++`/`libc++` DLL makes tools exit non-zero with no
output (`psxrecomp/docs/WINDOWS_TOOLCHAIN_TRAPS.md`). Use the pack's `python` (or `py -3`); a bare `python` or
`python3` outside it is the Microsoft Store stub.

```bash
source ~/.local/share/retcomm/toolchains/cmake-clang-v1/latest/env.sh
./psxrecomp/tools/ci/build_emitters.sh --build-dir build-win-recompiler
export PSXRECOMP_GAME="$PWD/build-win-recompiler/psxrecomp-game.exe" PSXRECOMP_BIOS="$PWD/build-win-recompiler/psxrecomp-bios.exe"
python psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . \
  --disc "disc/Spider-Man (USA).cue" --bios bios/SCPH1001.BIN
python psxrecomp/psxrecomp_cli.py rebuild --config game.toml --project-root . --build-dir build-win --no-pgo
build-win/SpiderMan_Recompiled.exe
```

- `--bios` on `generate` builds the retail BIOS backend, needed for the full LLE boot.
- For a first build or after `generate`, use `rebuild`, not a bare `cmake --build`: only `rebuild` stages
  `overlay_toolchain/`, without which every overlay gap stays interpreted.
- Export `PSXRECOMP_GAME`/`PSXRECOMP_BIOS` so the CLI never picks stale emitters from another build folder.
- CMake caches hold absolute paths: after moving the project, delete the build folders and rebuild.
- Symlinks need admin on Windows, so `disc/` and `bios/` hold copies of the user's dump and BIOS.
- Don't switch branches in a checkout while a build runs in it.

## Test runs

- Release builds open the debug TCP server only with `PSX_DEBUG_SERVER=1`. It takes one JSON command per
  connection. Runtime flags: `--headless`, `--no-launcher`, `--bios`, `--disc`, `--debug-port`; there is no
  `--help`, and an unknown flag launches the game. `PSX_BIOS_HLE=0` gives the full LLE BIOS boot.
- **Ports: Spider-Man uses 4900-4999** (Codex 4950-4969; Circuit Breakers 4800-4899, Porsche Challenge 4700-4799, SF1
  4600-4699, SF2 4500-4599, SF3 43xx/44xx on this PC). Give each agent or worktree its own port, and check that the
  listener is the process you started.
- **Muted, controller-blocked test runs.** Set `SDL_AUDIO_DRIVER=dummy` and `SDL_AUDIODRIVER=dummy`, and block a
  connected pad from feeding hidden runs: `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0 SDL_XINPUT_ENABLED=0
  SDL_JOYSTICK_RAWINPUT=0 SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_WGI=0 SDL_DIRECTINPUT_ENABLED=0
  SDL_JOYSTICK_DIRECTINPUT=0 SDL_JOYSTICK_GAMEINPUT=0`.
- At most two copies of the game at once. Only stop processes you started.
- The run report (`psx_last_run_report.json` beside the exe) has `overlay_loader.disp_native` / `disp_interp`: the quick
  measure of how much game code ran interpreted. Read it from a default (HLE) boot: a full LLE boot counts mostly BIOS
  kernel code. `screenshot_file` (`path`) saves the native frame.
- Test overrides for one run: `SM_RATE=30|60`, `SM_WIDESCREEN=4:3|16:9|21:9|24:10|32:9|fit`, `SM_MOVIE_FIT=full|original`,
  `SM_SIDE_FILL=black|mirror|stretch|repeat`, `SM_GEOMETRY=0|light|full` (Steady Geometry), `SM_FULL_MODELS=0|1`,
  `SM_VIEW_DISTANCE=original|1_5`, `SM_CAMERA=0|1` (right-stick camera),
  `SM_CAMERA_Y=normal|inverted|off` (its up and down), `SM_BLEND=0|1` (smooth animation changes; 2 to 30 also sets the
  length in vblanks), `SM_CUTSCENE_LOCK=0|1` (test aid for cutscene control; the lock is always on),
  `SM_CUTSCENE_BARS=original|filled` (black bars of in-game cutscenes), `SM_MENU_STICK=0|1` (left-stick menus).
- Savestates: `--memcard-dir <folder>` plus `PSX_LOAD_SLOT=<slot>` (12 slots per folder). A save from another
  framework savestate layout or build flavour is refused and the game boots normally: check that the load succeeded
  before trusting a measurement. The local library of every level, training stage and menu is in
  `analysis/levelsaves/library` (slot map in its `README.md`).
- Measure frame rate in a visible window only: hidden or headless runs are paced differently.
- For headless runs add `internal_resolution = "1x"` under `[video]` in the `game.toml` of a copied run folder (the key is
  not there by default): about 5 times faster than the 4x default.

## Beetle PSX reference

`psx-beetle` (Beetle PSX standalone with the framework's hook patches) runs the same disc with the same JSON debug
protocol. Set up 2026-12-20 from the Circuit Breakers recipe, built in `psxrecomp/runtime/build-win-beetle`:
`libretro/beetle-psx-libretro` at 5759277b plus the
framework's 7 `psxrecomp/docs/beetle_*.patch` hooks, applied in the order of `psxrecomp/docs/beetle-linux.md`, in
`analysis/oracle/beetle-psx-src` (gitignored), with `psxrecomp/beetle-psx` as a junction to it. Remove that junction
with `rmdir` before deleting the checkout around it, or the delete goes through it. Beetle picks its BIOS by filename:
copy SCPH-1001 as `analysis/oracle/bios/scph5501.bin`, or it boots OpenBIOS without a message.

## Layout

- `disc/` (gitignored): the disc's `.cue` and `.bin`, and the boot EXE the probe extracted. `bios/SCPH1001.BIN`
  (gitignored).
- `analysis/` (gitignored): files extracted from the disc, run reports, screenshots, local scripts, research notes on
  other ports (`analysis/research/`). Never commit.
- `game.toml`, `catalog_identity.json`, `disc_probe.json`, `.recomp.json`, `seeds/`, `symbols.toml`, `codegen_setup.*`,
  `CMakeLists.txt`: title config, scaffold-generated; edit by hand as evidence comes in.
- `generated/` (gitignored): recompiled game C, produced locally from the player's own disc. Never committed, never
  hand-edited.
- `src/`: this game's hooks. `sm_rate.c` (Smooth Motion: 60 fps logic rate), `sm_widescreen.c` (widescreen, side
  fill, movie fit), `sm_geometry.c` (Steady Geometry: Full = the PGXP switch and the subdivision grid
  points; Light = exact corners published by hooks in the game's own draw loops), `sm_detail.c`
  (full models for distant characters), `sm_distance.c` (View Distance: fog start and far plane reads),
  `sm_camera.c` (right-stick camera: turns the follow camera's stored yaw and pitch), `sm_blend.c` (smooth
  animation changes: blends the drawn pose when a character's animation changes), `sm_cutscene.c`
  (renews the game's input lock while the cutscene bars are up), `sm_bars.c` (cutscenes without the black bars) and
  `sm_menu_stick.c` (left-stick menus: maps the stick to the general menu's held bytes and the main-menu pad data).
  The functions
  and instructions they hook are listed in `game.toml`, with why.
- `mods/preloaded/packages/`: option packages, one per feature (`sm.enhancement.smooth-motion`,
  `sm.enhancement.widescreen`, `sm.enhancement.geometry`, `sm.enhancement.distant-detail`,
  `sm.enhancement.draw-distance`, `sm.enhancement.camera`, `sm.enhancement.animation-blend`,
  `sm.enhancement.cutscene-control`, `sm.enhancement.cutscene-bars`, `sm.enhancement.menu-stick`). Cutscene control and
  the menu stick are hidden and always on; the other packages are shown on the launcher's Mods page.
- `aot/overlays.json`: the ahead-of-time list for the `CD.WAD` code modules.
- `VERSION`, `CHANGELOG.md`, `docs/RELEASING.md`: versions, kit build and release steps (ported from Circuit Breakers).
  `VERSION` is the only version source; a release is a `chore: release X.Y.Z` commit. `packaging/kit/`,
  `packaging/windows/`, `recomplauncher.json`: what a player gets. `scripts/`: `build_setup_host.sh`,
  `package_source_kit.sh`, `build_kit_cache.sh` and `check_release_assets.sh` (the kits), `smoke_boot.py` (boot test;
  the test itself is `port-common/tools/smoke_boot.py`), `port-common/tools/audit_exe.py` (no disc bytes in the exe).
  `.github/workflows/`: `release.yml`, `check-release.yml`. The scaffold's `package_release.sh`,
  `package_prebuilt_release.sh`, `packaging/release*` and `packaging/linux/` make prebuilt packages: not used.
- The kit's build flavor (the cmake options of every player build) is in one file, `packaging/kit/cmake_options.txt`:
  the development build's values, so a kit plays like `build-win/`, plus link-time optimisation on Windows (faster,
  same behaviour; measured 2026-12-24). `Build_From_Disc.cmd`, `build_from_disc.sh`,
  `scripts/build_kit_cache.sh`, the CI compile check in `release.yml` and the setup launcher's wizard
  (`codegen_setup.c`'s `rebuild_cmake_options_file`) all pass it to `psxrecomp_cli.py rebuild --cmake-options-file`.
  `scripts/check_kit_options.py` fails when a path's effective options drift; run it after touching any of them.
- `port-common/` (submodule, `thypirate/psx-port-common`, MIT, branch `main`): tools shared by the ports, here the
  boot smoke test and the exe audit.
- `framework_pins.txt`: a record of the submodule commits. Refresh it after every bump
  (`psxrecomp/tools/ci/record_pins.sh`).

## Rules

- **Never commit** disc images, the BIOS, files extracted or unpacked from the disc, runtime dumps, savestates,
  `generated/`, `evidence/`, `analysis/`, build trees, zips, `scratchpad.md`, `plan.md`, `why.md` or
  `SKILL-FEEDBACK.md`. Committed paths are repo-relative, never absolute.
- **Framework rules apply** (`psxrecomp/CLAUDE.md`): faithful core over per-game hacks, no printf debugging or log
  files (use the debug server), unknown is acceptable, guessing is not. `psxrecomp/AGENTS.md` (Beads, `F:/` paths)
  is the upstream author's machine setup and does not apply here. Framework fixes go only to the fork
  `thypirate/psxrecomp`, on their own branch with a PR into `main`, never upstream, never as patch files
  here.
- **Evidence over inference.** A finding cites an address plus a debug-server observation or a disassembly
  reference; mark each line O (observed) or I (inferred). Anything else is an open question.
- **Other ports are leads only.** GTTeancum/SpideyPS1recomp (RecompOne, no licence) and RecompOne's runtime: read for
  ideas and addresses, check each on our disc, copy no code, data or assets.
- **Same feel.** Features clean up or smooth what the game already shows. No new effects, no AI art or upscales, no
  replacement models or suits, no change to how Spider-Man moves. No official art (logo, cover, box art) in the repo,
  README or kits; the app icon is our own drawing.
- **Branches and commits.** Every fix, feature or chore gets its own new branch from `main`. Commit only after the user
  has tested and OK'd the change; push and open PRs only when asked (push the fork first when the submodule pointer
  moved). Subjects `feat: …`, `fix: …`, `chore: …`; the body says why and gives the evidence. The repo's local git
  config commits as "Ricardo Barros" with the GitHub noreply email. PRs are merged with merge commits; afterwards,
  offer to delete the branch.
- **Remote.** GitHub `thypirate/spider-man-recomp`, private until the first release. Non-commercial use only: players
  bring their own disc and BIOS. Releases are build kits only.

## Conventions

- `scratchpad.md` (local) is the running log: baseline facts, findings, decisions, open questions, and a "Session
  handoff" at the end. `plan.md` (local) holds the phases and the next steps. Read both first; update both after every
  change or decision.
- **Agent skills.** Load `ps1-recomp` before PSXRecomp work. It is a copy from `thypirate/psx-recomp-skills` in
  `.claude/skills/` and `.agents/skills/` (gitignored). Re-copy it after each skills release. A new worktree doesn't get
  it from git, so copy it in too, and name it in every Codex brief. The `eidetic-engine` and
  `team-soho-engine` skills do not apply to this game.
- **This port tests the general skill.** Where `ps1-recomp` is wrong or missing something, start a `scratchpad.md` entry
  with `[skill:ps1]`, for the next skills harvest.
- **Learn from the earlier ports** for framework, feature and release work: local clones next to this one:
  `../_circuit-breakers-recomp` (newest release tooling), `../_porsche-challenge-recomp`, `../_syphon-filter-1-recomp`,
  `../_syphon-filter-2-recomp` and `../_syphon-filter-3-recomp/syphon-filter-3-recomp`. Port the approach, then find
  every hook site in this game from its own code.
- Bump a submodule deliberately, record why in `scratchpad.md`, and refresh `framework_pins.txt`.
- Python that reads disc data runs with `-I`; extractor output goes in `analysis/`, never next to scripts.
