# Image fixtures

Authored by the Aurore project for the texture decode tests (spec 0022 T002, ADR-0021
section 1); no third-party content. Dedicated to the public domain under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/legalcode). They sit outside any
project's `Assets/` and have no `.meta.json` sidecars. The expected pixel values are written in
`tests/test_texture_asset.cpp`, not derived from the decoder.

| File | Content |
|---|---|
| `rgba_4x2.png` | 8-bit RGBA, 4x2, eight known pixels (alpha 255, 128, 0, 4 ...) |
| `gray16_2x2.png` | 16-bit grayscale, 2x2, samples 0, 0x8000, 0xFFFF, 0x4000 (reduced to 8 bits by stb) |
| `red_blue_16x16.jpg` | JPEG (quality 95, no chroma subsampling), left half red, right half blue |
| `wide_8192x1.png` | Valid 8192x1 grayscale PNG (grey values 0..255 repeating): exactly at the per-side limit |
| `wide_8193x1.png` | Valid 8193x1 grayscale PNG: one pixel over the 8192 per-side limit |
| `zero_width.png` | PNG whose header declares width 0 |
| `truncated.png` | A 64x64 noise PNG cut in half (valid header, missing data) |
| `truncated.jpg` | A 128x128 noise JPEG cut in half (valid header, missing data) |
