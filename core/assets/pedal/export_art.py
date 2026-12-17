# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow==13.0.0", "pillow-jxl-plugin==1.3.8", "numpy"]
# ///
"""The renders of one quality as the plugin embeds them: each PNG in out/<quality>/ as a JPEG XL
file (plain RGB: the editor feathers patch edges itself), and manifest.json, written last.

art.py runs it after a render. It is no input of the renders, so changing how the art is encoded
does not render it again: export it again instead, from the renders the last render left in out/:

    uv run core/assets/pedal/export_art.py plugins/<lab>/assets/pedal/out/<quality> plugins/<lab>/plugin/art/<quality>
"""
import json
import os
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
import pillow_jxl  # noqa: F401  (registers the JPEG XL format with Pillow)
from PIL import Image

# libjxl's quality scale, as cjxl's -q: 70 is a distance of 2.8. Chosen by eye against the PNGs,
# at the art's own size and magnified: about a third of the JPEG at quality 90 it replaced.
QUALITY = 70
EFFORT = 7


def encode(job):
    src, dst = job
    im = Image.open(src)
    rgb = np.asarray(im.convert("RGBA"))[..., :3] if im.mode in ("RGBA", "LA", "P") else np.asarray(im.convert("RGB"))
    Image.fromarray(rgb).save(dst, "JXL", quality=QUALITY, effort=EFFORT)


def export(src, dst):
    with open(os.path.join(src, "manifest.json")) as f:
        man = json.load(f)
    jobs = [(os.path.join(src, "background.png"), os.path.join(dst, "background.jxl"))]
    for name, layer in man["layers"].items():
        jobs += [(os.path.join(src, name, f"{i:03d}.png"), os.path.join(dst, f"{name}_{i:03d}.jxl"))
                 for i in range(layer.get("frames", 0))]
    shutil.rmtree(dst, ignore_errors=True)
    os.makedirs(dst)
    with ProcessPoolExecutor() as pool:
        list(pool.map(encode, jobs, chunksize=4))
    with open(os.path.join(dst, "manifest.json"), "w") as f:
        json.dump(man, f, indent=2)
    total = sum(os.path.getsize(os.path.join(dst, f)) for f in os.listdir(dst))
    print(f"EXPORTED {len(os.listdir(dst))} files, {total / 1e6:.1f} MB -> {dst}")


if __name__ == "__main__":
    export(sys.argv[1], sys.argv[2])
