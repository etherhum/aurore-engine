# FLIP fixtures

A 120x100 crop of the `courtyard` golden image, at (60, 740), for the test of `flip_rgb`. The last row of tiles is 20 pixels high.

| File | Content |
|---|---|
| `reference.png` | The Windows reference |
| `metal.png` | The same crop drawn by the Metal backend on an M2 Pro: no visible difference |
| `patch.png` | The reference with 32x16 pixels at (84, 84) 30% darker |

The expected scores come from NVIDIA's own `flip-tool`, built from the commit of `vcpkg-overlays/nvidia-flip`, not from Aurore's code. To get them again:

```bash
flip-tool -r reference.png -t metal.png -v 1 --no-magma
```

It prints the mean. The tile is the highest mean of the gray map over 40x40 pixels, which 8 bits give to about 0.002.
