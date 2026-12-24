#!/usr/bin/env python3
"""Record the animated scenes of the touch gestures in the help from the game itself.

The engine plays each scene of gestures.json on a small stage (Gestures.ocs) and is operated with the
gestures that the help shows: the same path of the finger moves the Clonk here and is drawn there.
Fingers, stick and menus are not part of the pictures; C4HelpScene.cpp draws them.

Each scene becomes one JPEG in planet/Graphics.ocg: the whole picture of the beginning, and below it
only those parts of the following pictures that differ from it. planet/System.ocg/HelpScenes.txt
tells when to show them. Both are written by this script; do not edit them by hand.

Needs a client build (see tools/worktree_setup.py), an X display with OpenGL, ffmpeg, Pillow and
NumPy. The engine does not run as root. Without a screen, use:

  xvfb-run -s "-screen 0 1120x720x24" python3 tools/help/record_gestures.py

Name scenes to record only these, such as Touch_Throw. With --check, nothing is recorded; it is only
checked that every scene is complete.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PICTURES = REPO / "planet" / "Graphics.ocg"
TEXT = REPO / "planet" / "System.ocg" / "HelpScenes.txt"
SESSION = "record-gestures"

SIZE = (1120, 520)  # of the pictures
WINDOW = (1120, 720)  # the name and the clock of the game are below the scene
ZOOM = 5  # pixels per landscape pixel
SCENE_WIDTH, SCENE_TOP = 280, 32  # landscape pixels, see Gestures.ocs/Script.c
POINT = 1.38  # pixels per density-independent point, as if the scene filled the screen of a phone
FPS = 19
BLOCK = 16  # of JPEG: parts at multiples of it look the same as in the whole picture
SHEET_WIDTH = 2048  # every device can use textures of this width
KINDS = ("stick", "tap", "hold", "swipe", "aim", "jump", "drag")

HEADER = """# Animated scenes of the touch gestures in the help (C4HelpScene), one for each entry of Help.txt with this name.
# Written by tools/help/record_gestures.py from tools/help/gestures.json. Do not edit.
# Finger: kind, then time (ms) and position of each point. View: time, centre and zoom (percent). Menu: from, to.
# Part: x, y, width, height in the picture. Frame: time, then number and position of each part."""


def control(*args: str) -> dict:
    result = subprocess.run([sys.executable, str(REPO / "tools" / "oc_ctl.py"), args[0], "--session", SESSION, *args[1:]], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(f"oc_ctl.py {args[0]} failed:\n{result.stdout}{result.stderr}")
    return json.loads(result.stdout)


def position(path: list[list[int]], at: float) -> tuple[int, int]:
    for (t0, x0, y0), (t1, x1, y1) in zip(path, path[1:]):
        if at <= t1:
            part = max(at - t0, 0) / max(t1 - t0, 1)
            return round(x0 + (x1 - x0) * part), round(y0 + (y1 - y0) * part)
    return path[-1][1], path[-1][2]


def touch(fingers: list[dict], start: float, endpoint: str) -> None:
    """Play the paths of the fingers in real time"""
    down = [False] * len(fingers)
    with socket.socket(socket.AF_UNIX) as sock:
        sock.connect(endpoint)
        threading.Thread(target=lambda: [None for _ in iter(lambda: sock.recv(4096), b"")], daemon=True).start()
        end = max(finger["path"][-1][0] for finger in fingers)
        at = 0.0
        while at <= end + 20:
            at = (time.monotonic() - start) * 1000
            for number, finger in enumerate(fingers):
                path = finger["path"]
                if at < path[0][0] or (at > path[-1][0] and not down[number]):
                    continue
                phase = "down" if not down[number] else "up" if at >= path[-1][0] else "move"
                down[number] = phase != "up"
                x, y = position(path, at)
                if finger["kind"] == "jump":
                    y += WINDOW[1] - SIZE[1]  # The button is at the bottom of the window.
                command = {"cmd": "touch", "phase": phase, "finger": number, "x": x, "y": y, "scale": round(POINT * 100),
                           "time": int(time.monotonic() * 1000) % 1_000_000_000, "visible": False}
                sock.sendall((json.dumps(command, separators=(",", ":")) + "\n").encode())
            time.sleep(0.008)
        time.sleep(0.2)


def record(name: str, number: int, scene: dict, endpoint: str) -> list[tuple[int, "np.ndarray"]]:
    """Pictures of the scene with their time in milliseconds"""
    import numpy as np
    control("eval", scene["prepare"].replace("'", '"') + " return true;")
    control("camera", "--x", str(SCENE_WIDTH * number + SCENE_WIDTH // 2), "--y", str(SCENE_TOP + WINDOW[1] // ZOOM // 2), "--zoom", str(ZOOM))
    time.sleep(1.5)  # until everything has come to rest
    grab = subprocess.Popen(
        ["ffmpeg", "-loglevel", "error", "-f", "x11grab", "-draw_mouse", "0", "-framerate", str(2 * FPS), "-video_size", f"{SIZE[0]}x{SIZE[1]}",
         "-i", f"{os.environ['DISPLAY']}+0,0", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
    frames = []
    try:
        length = SIZE[0] * SIZE[1] * 3
        grab.stdout.read(length)
        start = time.monotonic()
        player = None
        if not scene.get("still"):
            player = threading.Thread(target=touch, args=(scene["fingers"], start, endpoint))
            player.start()
        next_time = 0
        while next_time < scene["length"]:
            data = grab.stdout.read(length)
            at = (time.monotonic() - start) * 1000
            if at >= next_time:
                frames.append((round(at), np.frombuffer(data, dtype=np.uint8).reshape(SIZE[1], SIZE[0], 3)))
                next_time += 1000 / FPS
                if scene.get("still"):
                    break
        if player:
            player.join()
    finally:
        grab.kill()
        grab.wait()
    print(f"{name}: {len(frames)} pictures")
    return frames


def changed_parts(picture, base) -> list[tuple[int, int, int, int]]:
    """Rectangles (left, top, right, bottom) of whole blocks that contain everything that differs"""
    import numpy as np
    different = (np.abs(picture.astype(np.int16) - base).max(axis=2) > 6)
    # What is at the border of a part must be the same as around it, or the border would be visible.
    grown = different.copy()
    for shift in (1, 2, 3):
        grown[shift:] |= different[:-shift]
        grown[:-shift] |= different[shift:]
    sideways = grown.copy()
    for shift in (1, 2, 3):
        sideways[:, shift:] |= grown[:, :-shift]
        sideways[:, :-shift] |= grown[:, shift:]
    rows, columns = -(-SIZE[1] // BLOCK), SIZE[0] // BLOCK
    padded = np.zeros((rows * BLOCK, SIZE[0]), dtype=bool)
    padded[:SIZE[1]] = sideways
    blocks = padded.reshape(rows, BLOCK, columns, BLOCK).any(axis=(1, 3))
    parts = [(int(x), int(y), int(x) + 1, int(y) + 1) for y, x in zip(*np.nonzero(blocks))]

    def area(part):
        return (part[2] - part[0]) * (part[3] - part[1])
    # Join parts as long as this adds little that has not changed.
    joined = True
    while joined:
        joined = False
        result: list[tuple[int, int, int, int]] = []
        for part in parts:
            for index, other in enumerate(result):
                union = (min(part[0], other[0]), min(part[1], other[1]), max(part[2], other[2]), max(part[3], other[3]))
                if area(union) <= area(part) + area(other) + 6:
                    result[index] = union
                    joined = True
                    break
            else:
                result.append(part)
        parts = result
    return [(x0 * BLOCK, y0 * BLOCK, x1 * BLOCK, min(y1 * BLOCK, SIZE[1])) for x0, y0, x1, y1 in parts]


def pack(frames: list[tuple[int, "np.ndarray"]]):
    """The sheet with all parts, the parts and the frames"""
    import numpy as np
    from PIL import Image
    base = frames[0][1]
    parts, pictures, known, shown = [], [], {}, []
    for at, picture in frames:
        frame = []
        for x0, y0, x1, y1 in changed_parts(picture, base):
            piece = picture[y0:y1, x0:x1]
            key = (piece.shape, piece.tobytes())
            if key not in known:
                known[key] = len(pictures)
                pictures.append(piece)
            frame.append((known[key], x0, y0))
        if not shown or shown[-1][1] != frame:
            shown.append((at, frame))
    # Highest first, in rows
    places: list[tuple[int, int]] = [(0, 0)] * len(pictures)
    x, y, row = SIZE[0], 0, SIZE[1]
    right = True  # beside the whole picture first
    for index in sorted(range(len(pictures)), key=lambda i: -pictures[i].shape[0]):
        height, width = pictures[index].shape[:2]
        height = -(-height // BLOCK) * BLOCK
        if x + width > SHEET_WIDTH or (right and y + height > SIZE[1]):
            x, y, row, right = 0, -(-(y + row) // BLOCK) * BLOCK, 0, False
        places[index] = (x, y)
        x += width
        row = max(row, height)
    sheet_height = -(-max([SIZE[1]] + [y + p.shape[0] for (_, y), p in zip(places, pictures)]) // BLOCK) * BLOCK
    sheet = np.zeros((sheet_height, SHEET_WIDTH if pictures else SIZE[0], 3), dtype=np.uint8)
    sheet[:SIZE[1], :SIZE[0]] = base
    for (px, py), picture in zip(places, pictures):
        sheet[py:py + picture.shape[0], px:px + picture.shape[1]] = picture
        parts.append((px, py, picture.shape[1], picture.shape[0]))
    return Image.fromarray(sheet), parts, shown


def numbers(values) -> str:
    return ",".join(str(value) for value in values)


def describe(name: str, scene: dict, parts, frames) -> list[str]:
    lines = [f"[{name}]", f"Picture=Help{scene.get('picture', name)}.jpg", f"Size={numbers(SIZE)}", f"Length={scene['length']}"]
    lines += [f"Finger={finger['kind']},{numbers(value for point in finger['path'] for value in point)}" for finger in scene["fingers"]]
    if "view" in scene:
        lines.append("View=" + numbers(round(value * 100) if index == 3 else value for point in scene["view"] for index, value in enumerate(point)))
    if "menu" in scene:
        lines.append("Menu=" + numbers(scene["menu"]))
    lines += [f"Part={numbers(part)}" for part in parts]
    lines += [f"Frame={numbers([at, *(value for part in frame for value in part)])}" for at, frame in frames]
    return lines


def read_sections() -> dict[str, list[str]]:
    sections: dict[str, list[str]] = {}
    if TEXT.exists():
        for line in TEXT.read_text(encoding="utf-8").splitlines():
            if line.startswith("["):
                current = sections[line[1:-1]] = [line]
            elif line and not line.startswith("#"):
                current.append(line)
    return sections


def check(scenes: dict[str, dict]) -> list[str]:
    sections = read_sections()
    entries = re.findall(r"^\[(Touch_\w+)\]", (TEXT.parent / "Help.txt").read_text(encoding="utf-8"), re.M)
    errors = [f"HelpScenes.txt: [{name}] was not recorded" for name in scenes if name not in sections]
    errors += [f"HelpScenes.txt: [{name}] is not in gestures.json" for name in sections if name not in scenes]
    errors += [f"Help.txt: there is no scene for [{name}]" for name in entries if name not in scenes]
    errors += [f"Help.txt: the scene {name} has no entry" for name in scenes if name not in entries]
    for name, scene in scenes.items():
        errors += [f"gestures.json: {name} has a finger of an unknown kind" for finger in scene["fingers"] if finger["kind"] not in KINDS]
        # The help must not show another gesture than the one that was recorded.
        manual = [line for line in describe(name, scene, [], [])]
        if [line for line in sections.get(name, []) if not line.startswith(("Part=", "Frame="))] not in ([], manual):
            errors.append(f"gestures.json: {name} has changed since it was recorded")
        if not (PICTURES / f"Help{scene.get('picture', name)}.jpg").is_file():
            errors.append(f"Graphics.ocg: the picture of {name} is missing")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scenes", nargs="*", help="only these scenes")
    parser.add_argument("--check", action="store_true", help="only check that all scenes are there")
    parser.add_argument("--build", type=Path, default=REPO / "build")
    args = parser.parse_args()
    scenes = json.loads((HERE / "gestures.json").read_text(encoding="utf-8"))
    for name in args.scenes:
        if name not in scenes:
            parser.error(f"there is no scene {name}")
    if not args.check:
        sections = read_sections()
        os.environ.update(OPENCLONK_TOUCH="1", OPENCLONK_DISPLAY_SCALE=str(POINT))
        endpoint = control("start", "--replace", "--mode", "visible", "--build", str(args.build), "--seed", "1",
                           "--size", f"{WINDOW[0]}x{WINDOW[1]}", str(HERE / "Gestures.ocs"))["socket"]
        try:
            time.sleep(4)  # until the name of the player is gone
            # From the first touch on, the mouse cursor is gone.
            touch([{"kind": "tap", "path": [[0, 200, 600], [50, 200, 600]]}], time.monotonic(), endpoint)
            for number, (name, scene) in enumerate(scenes.items()):
                if args.scenes and name not in args.scenes:
                    continue
                parts, frames = [], []
                if "prepare" in scene:
                    sheet, parts, frames = pack(record(name, number, scene, endpoint))
                    path = PICTURES / f"Help{name}.jpg"
                    sheet.save(path, quality=88, subsampling=0, optimize=True)
                    print(f"  {sheet.width}x{sheet.height}, {len(parts)} parts, {path.stat().st_size // 1024} KB")
                sections[name] = describe(name, scene, parts, frames)
        finally:
            control("stop")
        TEXT.write_text("\n\n".join([HEADER, *("\n".join(sections[name]) for name in scenes if name in sections)]) + "\n", encoding="utf-8")
    errors = check(scenes)
    for error in errors:
        print(error, file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
