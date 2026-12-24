"""Boot smoke test of this port: the shared smoke_boot.py with Spider-Man's values.

Usage (from the repo root):
  python3 scripts/smoke_boot.py [--seconds 30] [--max-seconds 600] [--bios bios/SCPH1001.BIN] [--port 0]
                                [--out analysis/smoke] [--disc "disc/Spider-Man (USA).cue"]
                                [--exe build-win/SpiderMan_Recompiled.exe] [--quit-wait 120]

The game's values: the runtime (build-win/SpiderMan_Recompiled.exe on Windows, the native build in CLAUDE.md;
build-release/SpiderMan_Recompiled elsewhere), the disc in disc/, the BIOS bios/SCPH1001.BIN, and the game's list of
resident code modules (from CD.WAD). Its head is at 0x800B4DBC ($gp+0x5C8; the loader 0x8001B990 walks it; node: +4
image base, +8 name hash, +0x2C next). After the logo movies the game loads its title-and-menus module, "shell", as the
first and only module: in every boot so far its node sits at 0x80149D34, its image at 0x8014D5AC and its name hash is
0xBA6D4D02 (the same placement the CD.WAD survey recorded). It stays resident through the legal screen, the title and
the menus, and leaves for the attract demo, so a sample with that node at the head of the list counts as "title or
menus running". Nothing is pressed: a healthy boot plays the logos and reaches the title by itself (about game frame
3,000; the demo starts near 5,400 and loads another module).

The test itself is port-common/tools/smoke_boot.py, a pinned copy of the ps1-recomp skill's script
(github.com/thypirate/psx-recomp-skills; port-common/tools/check_skills_sync.py fails when it drifts). This file only
passes the game's values; "python3 scripts/smoke_boot.py --help" lists the shared options, and any of them given here
wins over the defaults below. The run is muted and blocks connected pads; the debug port is a free one (--port 0). It
passes when the runtime stayed up for the whole --seconds window, the frame counter advanced, the shell was resident
and the runtime quit cleanly over TCP by itself within --quit-wait seconds (default 120) with a fresh run report. If
the title is not reached after --seconds (a slow, loaded PC), watching goes on until it is, up to --max-seconds
(default 600). Output (samples, screenshots, runtime.log, the run report, result.json) goes to --out. This observes
the native runtime only; the differential test against psx-beetle is a separate step.
"""

import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Loaded under its own name: this file is smoke_boot too.
_spec = importlib.util.spec_from_file_location("port_common_smoke_boot",
                                               ROOT / "port-common" / "tools" / "smoke_boot.py")
shared = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(shared)

EXE = (ROOT / "build-win" / "SpiderMan_Recompiled.exe" if sys.platform == "win32"
       else ROOT / "build-release" / "SpiderMan_Recompiled")
DISC = ROOT / "disc" / "Spider-Man (USA).cue"
BIOS = ROOT / "bios" / "SCPH1001.BIN"
SHELL_NODE = 0x80149D34  # the shell module's node (observed in every boot)
WATCH = {"modules": (0x800B4DBC, 4), "shell_base": (SHELL_NODE + 4, 4), "shell_hash": (SHELL_NODE + 8, 4)}
TITLE = {"modules": SHELL_NODE, "shell_base": 0x8014D5AC, "shell_hash": 0xBA6D4D02}


def main(argv=None):
    args = ["--exe", str(EXE), "--disc", str(DISC), "--bios", str(BIOS), "--out", str(ROOT / "analysis" / "smoke"),
            "--seconds", "30", "--max-seconds", "600", "--interval", "5", "--quit-wait", "120",
            "--clean-quit", "--consecutive", "1", "--log-grep", "bios_backend=", "--log-grep", "bios phase:"]
    for name, (addr, size) in WATCH.items():
        args += ["--watch", f"{name}=0x{addr:08X}:{size}"]
    args += ["--expect", ",".join(f"{name}=0x{value:08X}" for name, value in TITLE.items())]
    return shared.main(args + (sys.argv[1:] if argv is None else argv))  # options given here come later and win


if __name__ == "__main__":
    sys.exit(main())
