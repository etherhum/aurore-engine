"""Write a 50,000-tree forest scene next to vegetation_scene.json in a temporary Sandbox copy.

Usage: python forest_scene.py <temporary copy>/Assets/Scenes
Creates forest_50k.json and forest_50k.veg. Never point it at the committed project.
"""
import json
import math
import random
import struct
import sys
from pathlib import Path

TREES = 50_000
FIR, SMALL_TREE = 10, 13  # plant types of vegetation_scene.json

scenes = Path(sys.argv[1])
scene = json.loads((scenes / "vegetation_scene.json").read_text(encoding="utf-8"))
components = [entity["components"] for entity in scene["entities"]]
ground = next(c for c in components if "Terrain" in c)
player = next(c for c in components if c.get("Name") == "Player")
vegetation = next(c for c in components if "Vegetation" in c)["Vegetation"]

terrain = ground["Terrain"]
terrain["spacing"] = 2.0  # 512 m square
base = ground["Transform"]["position"]
count = terrain["sample_count"]
samples = struct.unpack(f"<{count * count}H", (scenes / terrain["heights_file"]).read_bytes())
half = (count - 1) * terrain["spacing"] / 2


def height(x, z):
    u, w = ((x - base[0] + half) / terrain["spacing"], (z - base[2] + half) / terrain["spacing"])
    i, j = min(int(u), count - 2), min(int(w), count - 2)
    a, b, c, d = (samples[(j + dj) * count + i + di] / 65535 * terrain["height_scale"]
                  for dj, di in ((0, 0), (0, 1), (1, 0), (1, 1)))
    fu, fw = u - i, w - j
    return base[1] + (a * (1 - fu) + b * fu) * (1 - fw) + (c * (1 - fu) + d * fu) * fw


random.seed(46)
side = 224
step = (2 * half - 4) / side
plants = []
for i in range(side):
    for j in range(side):
        x, z = -half + 2 + (i + 0.5) * step, -half + 2 + (j + 0.5) * step
        if math.hypot(x, z) >= 2.5:  # a clearing around the player
            plants.append((FIR + (i + j) % 3, x, height(x, z), z, random.random() * math.tau, 1.0))
random.shuffle(plants)
plants = plants[:TREES - 2]
plants.append((SMALL_TREE, 30.0, height(30, 30), 30.0, 0.0, 1.0))  # KI-0024: no empty last type
plants.append((FIR, 0.0, height(0, -4), -4.0, 0.0, 1.0))  # straight ahead along -z
# A wide trunk, so that walking straight into it stops the player instead of sliding past.
vegetation["plant_types"][FIR]["trunk"].update(center=[0, 0.8, 0], half_extents=[0.4, 0.8, 0.4])
player["Transform"]["position"][1] = height(0, 0) + 0.1

vegetation["instances_file"] = "forest_50k.veg"
(scenes / "forest_50k.veg").write_bytes(
    b"AVEG" + struct.pack("<III", 1, 24, len(plants))
    + b"".join(struct.pack("<I5f", *plant) for plant in plants))
(scenes / "forest_50k.json").write_text(json.dumps(scene), encoding="utf-8")
print(f"{len(plants)} trees in {scenes / 'forest_50k.json'}")
