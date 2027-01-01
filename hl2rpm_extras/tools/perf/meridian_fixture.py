"""Read a matched set of 960M diagnostic frames from a single game run."""
import json

import numpy as np
from PIL import Image


def read_fixture(root, bsp, steps, *, size=(1280, 720)):
    """Return unscaled luminance planes, rejecting mixed or aliased views."""
    root = root.resolve()
    if not (root / "summary.json").exists():
        reports = list(root.glob("*/summary.json"))
        if len(reports) != 1:
            raise ValueError("Point to a single meridian.py run")
        root = reports[0].parent
    info = json.loads((root / "summary.json").read_text(encoding="utf-8"))
    scaled = [n * 3 // 4 for n in size]
    images = info.get("images", [])
    if (info.get("map") != bsp or info.get("fov_desired") != 90
            or info.get("mode") != "960m" or info.get("backbuffer") != list(size)
            or info.get("frame") != scaled
            or tuple(s.get("label") for s in info.get("steps", [])) != steps
            or len(images) != len(steps)):
        raise ValueError(f"Expected a {size[0]} x {size[1]} 960m {bsp} run at FOV 90")
    views = {}
    seen = set()
    for name, path in zip(steps, images):
        image = (root / path.replace("\\", "/")).resolve()
        if not image.is_relative_to(root) or image in seen:
            raise ValueError("Repeated image or image outside the run")
        seen.add(image)
        with Image.open(image) as src:
            if src.size != size:
                raise ValueError("Unexpected capture dimensions")
            views[name] = np.asarray(src.convert("L"), dtype=np.float32)
    return views
