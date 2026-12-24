# Frame times on the Mac

0049:T007, 2026-12-24, revision `aa833f0c`. MacBook Pro M2 Pro (19 GPU cores, 16 GB) on battery, macOS 27.3.1, `macos-release`, validation off, quality High (`grass_low`: Low).

**Six of the nine scenes stay far under the 8.33 ms of 120 frames per second at full density. The three vegetation scenes miss it by 3 to 6 times**, on Low too.

Median GPU time of a frame in ms, with the lowest and highest run in brackets. 2462x1184 is every pixel of the default viewport.

| Scene | 1920x1080 | 2462x1184 | Shadows, main pass at 2462x1184 | 120 fps |
| --- | --- | --- | --- | --- |
| noon | 0.95 (0.95-0.95) | 1.15 (1.15-1.15) | 0.0, 0.7 | yes |
| sunset | 0.86 (0.85-0.86) | 1.01 (1.01-1.01) | 0.0, 0.6 | yes |
| fog | 2.13 (2.12-2.14) | 2.85 (2.84-2.86) | 0.0, 0.7 | yes |
| clusters | 1.76 (1.75-1.77) | 2.33 (2.31-2.34) | 0.0, 0.3 | yes |
| courtyard | 1.03 (1.03-1.03) | 1.23 (1.23-1.23) | 0.1, 0.8 | yes |
| terrain | 3.62 (3.60-3.63) | 4.94 (4.91-5.14) | 0.0, 2.7 | yes |
| grass_low | 25.18 (22.20-25.80) | 28.03 (24.74-28.17) | 17.3, 7.1 | **no** |
| grass | 40.54 (40.15-46.39) | 47.06 (43.01-49.89) | 33.5, 8.0 | **no** |
| foliage | 40.75 (36.00-42.15) | 43.73 (38.77-44.47) | 30.0, 7.3 | **no** |

- **The two largest costs** are the shadow cascades with plants, then the main pass. In `grass` and `foliage`, the two far cascades take 20 to 22 ms alone.
- **In the visible editor**, the Renderer tab shows `foliage` at 22 frames per second and `fog` at 119. The plain Viewport tab holds 119 on `foliage`: it draws no shadows, grass or plants.
- **CPU:** 0.2 to 1.6 ms per frame, never the limit. Recording the indirect draws takes 8 to 12 µs for 53 to 64 draws (34 µs in `grass_low` at full density), so it needs no work.
- **GPU memory:** 406 to 696 MiB at 1080p, 454 to 757 MiB at full density.

## Method

A temporary patch logged the CPU and GPU times of each frame and drew into a texture instead of the window, so that nothing waited for the display.
The GPU then stayed at its top clock, 1398 MHz, in every run (read from IOReport). Each run is a fresh hidden editor that replays a case of
[suite.json](../../tests/golden/suite.json); after a warm-up of about 1.8 s it measures 58 to 1886 frames. Series A has three runs per case, series B one or two:
their medians differ by at most 10%, within the ranges above.

The patch is not in the repository. To see the same passes, open the Renderer tab of a Release editor, which lists their GPU times:

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/vegetation_scene.json
```
