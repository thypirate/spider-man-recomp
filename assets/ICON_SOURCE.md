# App icon source

The app icon (`psxrecomp.ico`, `psxrecomp.png`, `psxrecomp.svg`) is our own drawing. `tools/icon/draw_icon.py` draws it
from plain shapes (lines, curves and blurs). It reads no image, and no logo, emblem, cover art or other game artwork is
used in it.

- **Design:** a spider web with a red glow and a thin red rim on a dark rounded square, with a little blue in one corner.
- **Sizes:** the `.ico` holds 16, 24, 32, 48, 64, 128 and 256 px. The 16 and 24 px images use a simpler, bolder web, so
  it stays readable. `psxrecomp.png` (window icon and AppImage icon) is 512 px, because linuxdeploy rejects larger
  AppImage icons. `psxrecomp.svg` wraps a 256 px image, since the artwork is raster.

The repository holds no official logo, cover or box art: projects that ship them, in the repository or in a release,
cannot be listed on recomp catalog sites. Spider-Man belongs to its respective owners. This is an unofficial,
noncommercial fan port with no affiliation with them.

## README screenshot

`sm-rooftop-chase.jpg` is a frame of the recompiled port itself: the rooftop chase after Venom, in widescreen with the
default options (1280x720). It is used only in the README.

## Regenerating

Run from this repository's root, with Pillow installed:

```bash
python -I tools/icon/draw_icon.py --out assets --preview icon-preview.png
```

The output is the same on every run.
