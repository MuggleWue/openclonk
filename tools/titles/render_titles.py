#!/usr/bin/env python3
"""Render the title pictures of the scenario folders and tutorials from the game's own 3D models.

The engine shows the props of scenes.json on an empty stage (Titles.ocs) and takes one picture in
front of black and one in front of white. The difference is the transparency.

Needs a client build (see tools/worktree_setup.py), a display with OpenGL, Pillow and NumPy.
The engine does not run as root. Without a screen, use:

  xvfb-run -s "-screen 0 3200x2400x24" python3 tools/titles/render_titles.py

Name folders to render only these, such as "Worlds.ocf" or "Tutorials.ocf/Tutorial01.ocs".
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
STAGE = (400, 300)  # landscape pixels of Titles.ocs
SIZE = (1024, 768)  # large tablets show about 1000 pixels
OVERSAMPLING = 3


def control(*args: str) -> dict:
    result = subprocess.run(
        [sys.executable, str(REPO / "tools" / "oc_ctl.py"), args[0], "--session", "titles", *args[1:]],
        capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"oc_ctl.py {args[0]} failed:\n{result.stdout}{result.stderr}")
    return json.loads(result.stdout)


def capture(path: Path, backdrop: int) -> np.ndarray:
    control("eval", f"SetBackdrop(RGB({backdrop}, {backdrop}, {backdrop}))")
    control("world", str(path), "--zoom", str(SIZE[0] * OVERSAMPLING / STAGE[0]))
    with Image.open(path) as image:
        # Reduce before the colors are divided by the alpha, so that edges stay clean
        return np.asarray(image.convert("RGB").reduce(OVERSAMPLING), dtype=np.float32)


def render(scene: list[str], tmp: Path) -> Image.Image:
    script = "".join(scene).replace("'", '"')
    control("eval", f"ClearStage(); {script} return true;")
    black = capture(tmp / "black.png", 0)
    white = capture(tmp / "white.png", 255)
    # The strongest channel, because fire only adds light and has no blue to cover the backdrop with
    alpha = np.clip(255 - (white - black).min(axis=2, keepdims=True), 0, 255)
    alpha[alpha < 2] = 0
    color = np.where(alpha > 0, black * 255 / np.maximum(alpha, 1), 0)
    rgba = np.concatenate([color, alpha], axis=2)
    return Image.fromarray(np.clip(rgba + 0.5, 0, 255).astype(np.uint8), "RGBA")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folders", nargs="*", help="only these folders in planet/")
    parser.add_argument("--out", type=Path, help="write the pictures there instead of into planet/")
    args = parser.parse_args()
    scenes = json.loads((HERE / "scenes.json").read_text(encoding="utf-8"))
    for name in args.folders:
        if name not in scenes:
            parser.error(f"no scene for {name}")

    window = f"{SIZE[0] * OVERSAMPLING}x{SIZE[1] * OVERSAMPLING}"
    control("start", "--replace", "--mode", "visible", "--paused", "--size", window, str(HERE / "Titles.ocs"))
    try:
        with tempfile.TemporaryDirectory() as tmp:
            for name in args.folders or scenes:
                image = render(scenes[name], Path(tmp))
                if args.out:
                    args.out.mkdir(parents=True, exist_ok=True)
                    path = args.out / (name.replace("/", "_") + ".png")
                else:
                    path = REPO / "planet" / name / "Title.png"
                image.save(path, optimize=True)
                print(path)
    finally:
        control("stop")
    return 0


if __name__ == "__main__":
    sys.exit(main())
