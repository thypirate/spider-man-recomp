# Test runs

An environment variable overrides a launcher option for one run. The saved settings do not change. In Git Bash, from
the project folder:

```bash
SM_RATE=30 build-win/SpiderMan_Recompiled.exe
```

| Variable | Values | What it overrides |
|---|---|---|
| `SM_RATE` | `60`, `30` | Smooth 60 fps, or the original 30 fps |
| `SM_BLEND` | `1`, `0`, `2` to `30` | Animation blend; `2` to `30` also sets its length in vblanks |
| `SM_WIDESCREEN` | `16:9`, `21:9`, `4:3`, `fit` | Aspect ratio |
| `SM_SIDE_FILL` | `black`, `mirror`, `repeat` | Side bars of 4:3 pictures |
| `SM_MOVIE_FIT` | `full`, `original` | Movie size |
| `SM_CUTSCENE_BARS` | `filled`, `original` | Black bars of in-game cutscenes |
| `SM_CUTSCENE_LOCK` | `1`, `0` | No control during in-game cutscenes |
| `SM_CAMERA` | `1`, `0` | Right stick turns the camera |
| `SM_CAMERA_Y` | `normal`, `inverted`, `off` | Up and down of the right stick |
| `SM_MENU_STICK` | `1`, `0` | Left stick in the menus |
| `SM_GEOMETRY` | `light`, `full`, `0` | Steady Geometry; `0` is off |
| `SM_FULL_MODELS` | `1`, `0` | Distant characters with their full model |
| `SM_VIEW_DISTANCE` | `original`, `1_5` | View distance; `1_5` is 1.5 times the original |
