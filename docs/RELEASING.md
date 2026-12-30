# Releasing

The steps are the same in every port and are in the shared guide, `port-common/docs/RELEASING.md`
([on GitHub](https://github.com/thypirate/psx-port-common/blob/main/docs/RELEASING.md)).
Read it first. This file has only what is different here.

The guide's sections: "Versions", "Test build after every push", "1. Prepare", "2. Playtest" (the zip, the kit, the
setup launcher), "3. Publish", "Releasing fixes without what came after them (release branch)".

## This port's values

This port has no `packaging/port.env`. Read the names the guide writes as `<PRODUCT>`, `<ENV_PREFIX>` and so on as:

| | |
|---|---|
| `<PRODUCT>` | `SpiderMan` |
| `<ENV_PREFIX>` | `SM` |
| Disc (`<DISC_CUE>`) | one: `Spider-Man (USA).cue`, SLUS-00875, one data track, no CD audio |
| Setup launcher | `SpiderMan.exe`, built with `-DSM_SETUP_HOST=ON` |
| Game | `SpiderMan_Recompiled.exe` |
| Developer build folder | `build-win` (`CLAUDE.md`, "Windows build") |

Part of the game's code is 30 modules in `CD.WAD`. `generate` compiles them ahead of time from the player's disc
(`aot/overlays.json`) into `generated/overlays_static*.c`, which, like the rest of `generated/`, never leaves the
player's machine.

## Own kit scripts and workflows

This port does not use the shared kit pipeline (`port-common/kit/`) yet. Its `scripts/build_setup_host.sh`,
`package_source_kit.sh`, `build_kit_cache.sh`, `check_release_assets.sh` and `check_kit_options.py`, its player scripts
in `packaging/kit/`, and `.github/workflows/release.yml` and `check-release.yml` are its own copies. The commands and
their options are the ones in the guide. A change to the pipeline is made here, not in `port-common`. One part is shared:
`check_release_assets.sh` runs the rules in `port-common/kit/check_release_assets.py`, on the staged kit and on the
finished archives, so its picture allow list is the same as in the other ports.

The kit's flavor is `packaging/kit/cmake_options.txt`, which the setup launcher's wizard, both player scripts, the kit
cache and CI pass to `rebuild --cmake-options-file`. Its game-facing values are the development build's (`CLAUDE.md`,
"Windows build"). Its Windows-only lines add link-time optimisation (`-DPSX_RUNTIME_IPO=ON`, 14-18 % faster where the CPU
limits the game) without the ThinLTO cache. `scripts/check_kit_options.py` checks that every path still gets the same
options.

## No playtest zip

This port has no `scripts/release_zip.sh`, no `scripts/test_build.sh` and no `.githooks/`: skip those parts of the guide.
Check the working build first instead (it needs the disc and a BIOS, so it runs on the developer's machine only):

```bash
python scripts/smoke_boot.py                 # boots build-win without a window, muted, until the title runs
python -I port-common/tools/audit_exe.py build-win/SpiderMan_Recompiled.exe \
  --disc "disc/Spider-Man (USA).bin" --against bios/SCPH1001.BIN
```

`audit_exe.py` compares every 32-byte run of the exe with the disc's data track and the BIOS. The exe is compiled from
translated code, so any shared run means disc or BIOS bytes were copied into it. It needs numpy.

## Kit test

Build the kit both ways: with `SpiderMan.exe`, and in another fresh folder with `Build_From_Disc.cmd`, the disc and the
BIOS named. Each build must boot to the title and menus, start a level, and load a savestate of the local level library.
The owner tests the kit and OKs it before anything is published.
