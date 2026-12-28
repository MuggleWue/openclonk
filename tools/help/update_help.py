#!/usr/bin/env python3
"""Bring the help in the game (planet/System.ocg/Help.txt) up to date with the object definitions.

Runs the engine, reads costs, values and makers of all entries, and renders
their pictures into planet/Graphics.ocg/HelpPictures.png. Needs a built engine,
a display (e.g. xvfb-run) and Pillow, and must not run as root.

With --check, nothing is written and only the texts are checked, without an engine.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
SYSTEM = REPO / "planet" / "System.ocg"
FACTS = SYSTEM / "Help.txt"
PICTURES = REPO / "planet" / "Graphics.ocg" / "HelpPictures.png"
SCENARIO = REPO / "planet" / "Tests.ocf" / "Minimal.ocs"
SESSION = "update-help"
LANGUAGES = ("DE", "US")

SIZE = 160  # of one picture, same as in C4HelpDlg.cpp
COLUMNS = 12
CELL = 400  # of one picture while it is rendered
CELL_COLUMNS, CELL_ROWS, WINDOW_ROWS = 5, 2, 5
AS_OBJECT = ("Flagpole", "Shield", "Seaweed")  # Their definitions have no color or show their edge.

MANUAL_KEYS = ("Symbol", "PictureOf", "PictureFile", "PowerNeed", "PowerOutput", "Food", "See")
SYMBOLS = ("Learn", "Paw", "Home", "Cart", "Tool", "Sword", "Cube", "Leaf", "Flag", "Save",
           "Tap", "Hold", "DragSide", "DragUp", "DragDown", "HoldDrag", "Stick", "Swipe", "TwoFingers", "ThreeFingers")


def parse(path: Path) -> dict[str, dict[str, str]]:
    sections: dict[str, dict[str, str]] = {}
    current = None
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        header = re.fullmatch(r"\[(\w+)\]", line)
        if header:
            if header[1] in sections:
                raise ValueError(f"{path.name}:{number}: [{header[1]}] is there twice")
            current = sections[header[1]] = {}
        elif current is None or "=" not in line:
            raise ValueError(f"{path.name}:{number}: expected [Section] or Key=Value")
        else:
            key, value = line.split("=", 1)
            current[key] = value
    return sections


def is_definition(entry: str) -> bool:
    return not entry.startswith(("Category_", "Basics_", "Touch_"))


def check(facts: dict[str, dict[str, str]]) -> list[str]:
    errors = []
    ids = set()
    for definition in (REPO / "planet" / "Objects.ocd").rglob("DefCore.txt"):
        found = re.search(r"^id=(\w+)", definition.read_text(encoding="utf-8", errors="replace"), re.M | re.I)
        if found:
            ids.add(found[1])
    for entry, values in facts.items():
        if is_definition(entry) and entry not in ids:
            errors.append(f"Help.txt: there is no definition {entry}")
        if (entry.startswith("Category_") or "Symbol" in values) and values.get("Symbol") not in SYMBOLS:
            errors.append(f"Help.txt: [{entry}] has an unknown symbol")
        if values.get("PictureFile") and not (REPO / "planet" / "Objects.ocd" / values["PictureFile"]).is_file():
            errors.append(f"Help.txt: the picture file of [{entry}] is missing")
        links = [link for key in ("See", "MadeIn", "Cost") for link in values.get(key, "").split(",") if link]
        for link in links:
            if link.split(":")[0] not in facts:
                errors.append(f"Help.txt: [{entry}] links to {link}, which has no entry")
    for language in LANGUAGES:
        name = f"Help{language}.txt"
        texts = parse(SYSTEM / name)
        for entry in facts:
            keys = ("Name",) if entry.startswith("Category_") else ("Name", "Text")
            for key in keys:
                if not texts.get(entry, {}).get(key):
                    errors.append(f"{name}: [{entry}] has no {key}")
        errors += [f"{name}: [{entry}] is not in Help.txt" for entry in texts if entry not in facts]
    return errors


def control(*args: str) -> dict:
    result = subprocess.run([sys.executable, str(REPO / "tools" / "oc_ctl.py"), *args], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return json.loads(result.stdout)


def evaluate(code: str):
    return control("--session", SESSION, "eval", code)["value"]


def read_definitions(facts: dict[str, dict[str, str]]) -> dict[str, dict]:
    entries = [entry for entry in facts if is_definition(entry)]
    # Everything that makes something, except for vehicles and tools that need no menu
    producers = [entry for entry in entries if (REPO / "planet/Objects.ocd/Structures.ocd" / f"{entry}.ocd").is_dir()]
    result = {}
    for start in range(0, len(entries), 20):
        part = entries[start:start + 20]
        rows = evaluate(
            f"var result = \"\", producers = [{','.join(producers)}];"
            f"for (var def in [{','.join(part)}]) {{"
            " var cost = [], made_in = [], i = 0, component;"
            " while (component = def->GetComponent(nil, i++)) PushBack(cost, Format(\"%i:%d\", component, def->GetComponent(component)));"
            " for (var producer in producers) if (producer->~IsProduct(def)) PushBack(made_in, Format(\"%i\", producer));"
            " result = Format(\"%s,[%d, %d, %d, %v, %v]\", result, !!def->~IsHammerBuildable(), (def->GetValue() ?? 0) * !(def->GetCategory() & C4D_Structure), def.MaxEnergy ?? 0, cost, made_in);"
            "} return result;")
        for entry, (buildable, value, energy, cost, made_in) in zip(part, json.loads(f"[{rows[1:]}]"), strict=True):
            result[entry] = {"buildable": buildable, "value": value, "energy": energy, "cost": cost, "made_in": made_in}
    return result


def picture_source(entry: str, values: dict[str, str]) -> str:
    """Definition or file to show, or nothing"""
    return values.get("PictureFile") or values.get("PictureOf", entry if is_definition(entry) else "")


def fit(picture):
    """Without its empty borders, in the middle of a square"""
    from PIL import Image
    result = Image.new("RGBA", (SIZE, SIZE))
    box = picture.getchannel("A").point(lambda alpha: 255 if alpha > 8 else 0).getbbox()
    if box:
        picture = picture.crop(box)
        scale = (SIZE - 8) / max(picture.size)
        picture = picture.resize([max(1, round(length * scale)) for length in picture.size], Image.LANCZOS)
        result.paste(picture, ((SIZE - picture.width) // 2, (SIZE - picture.height) // 2))
    return result


def render(sources: list[str]) -> list:
    """Pictures of the definitions, drawn on black and on white to tell color and transparency apart."""
    from PIL import Image, ImageChops, ImageMath
    pictures = []
    # Only the upper part of the window, because the cursor and messages are drawn in the lower one.
    # The cells are larger than the pictures, because some models are larger than they should be.
    per_shot = CELL_COLUMNS * CELL_ROWS
    with tempfile.TemporaryDirectory() as directory:
        for start in range(0, len(sources), per_shot):
            part = sources[start:start + per_shot]
            shots = []
            for color in ("0xff000000", "0xffffffff"):
                code = (f"RemoveAll(Find_Or(Find_ID({'), Find_ID('.join(AS_OBJECT)}))); var i = 0,"
                        f" menu = {{ Style = GUI_Multiple, Priority = 0x0fffff, BackgroundColor = {color} }};"
                        f"for (var symbol in [{','.join(part)}]) {{"
                        f" if (IsValueInArray([{','.join(AS_OBJECT)}], symbol)) {{ symbol = CreateObject(symbol, 100, 100); symbol->SetColor(0x4080ff); }}"
                        f" var x = 1000 * (i % {CELL_COLUMNS}) / {CELL_COLUMNS}, y = 1000 * (i / {CELL_COLUMNS}) / {WINDOW_ROWS};"
                        f" var x2 = x + 1000 / {CELL_COLUMNS}, y2 = y + 1000 / {WINDOW_ROWS};"
                        f" menu[Format(\"cell%d\", i++)] = {{"
                        " Left = Format(\"%d.%d%%\", x / 10, x % 10), Right = Format(\"%d.%d%%\", x2 / 10, x2 % 10),"
                        " Top = Format(\"%d.%d%%\", y / 10, y % 10), Bottom = Format(\"%d.%d%%\", y2 / 10, y2 % 10),"
                        " picture = { Symbol = symbol, Left = \"20%\", Right = \"80%\", Top = \"20%\", Bottom = \"80%\" } };"
                        " } return GuiOpen(menu);")
                menu = evaluate(code)
                shot = Path(directory) / f"{color}.png"
                control("--session", SESSION, "screen", str(shot))
                shots.append(Image.open(shot).convert("RGB"))
                evaluate(f"return GuiClose({menu});")
            black, white = shots
            # white - black = 255 - alpha, the same for each color channel except for rounding
            difference = ImageChops.subtract(white, black).split()
            alpha = ImageChops.invert(ImageChops.darker(ImageChops.darker(difference[0], difference[1]), difference[2]))
            color = [ImageMath.unsafe_eval("convert(min(c * 255 / max(a, 1), 255), 'L')", c=channel, a=alpha) for channel in black.split()]
            shot = Image.merge("RGBA", (*color, alpha))
            for index in range(len(part)):
                x, y = index % CELL_COLUMNS * CELL, index // CELL_COLUMNS * CELL
                pictures.append(shot.crop((x + 2, y + 2, x + CELL - 2, y + CELL - 2)))
    return pictures


def update(facts: dict[str, dict[str, str]], build: Path) -> None:
    from PIL import Image
    sources = list(dict.fromkeys(filter(None, (picture_source(entry, values) for entry, values in facts.items()))))
    rendered = [source for source in sources if not source.endswith(".png")]
    control("start", "--session", SESSION, "--replace", "--mode", "hidden", "--build", str(build), "--size", f"{CELL_COLUMNS * CELL}x{WINDOW_ROWS * CELL}", str(SCENARIO))
    try:
        definitions = read_definitions(facts)
        pictures = dict(zip(rendered, render(rendered), strict=True))
    finally:
        control("--session", SESSION, "stop")
    atlas = Image.new("RGBA", (COLUMNS * SIZE, (len(sources) + COLUMNS - 1) // COLUMNS * SIZE))
    for index, source in enumerate(sources):
        picture = pictures.get(source) or Image.open(REPO / "planet" / "Objects.ocd" / source).convert("RGBA")
        atlas.paste(fit(picture), (index % COLUMNS * SIZE, index // COLUMNS * SIZE))
    atlas.save(PICTURES, optimize=True)

    header = FACTS.read_text(encoding="utf-8").split("[", 1)[0].rstrip("\n")
    lines = [header]
    for entry, values in facts.items():
        lines += ["", f"[{entry}]"]
        shown = picture_source(entry, values)
        new = {key: values[key] for key in MANUAL_KEYS if key in values}
        if shown:
            new["Picture"] = str(sources.index(shown))
        if entry in definitions:
            read = definitions[entry]
            if read["value"] > 0:
                new["Value"] = str(read["value"])
            if read["energy"] and "Animals.ocd" in str(next((REPO / "planet/Objects.ocd").rglob(f"{entry}.ocd"), "")):
                new["Energy"] = str(read["energy"] // 1000)
            cost = [part for part in read["cost"] if part.split(":")[0] in facts and not part.startswith(f"{entry}:")]
            if cost and (read["buildable"] or read["made_in"]):
                new["Cost"] = ",".join(cost)
            if read["made_in"]:
                new["MadeIn"] = ",".join(read["made_in"])
        lines += [f"{key}={value}" for key, value in new.items()]
    FACTS.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="only check that the entries and texts are complete")
    parser.add_argument("--build", type=Path, default=REPO / "build")
    args = parser.parse_args()
    if not args.check:
        update(parse(FACTS), args.build)
    errors = check(parse(FACTS))
    for error in errors:
        print(error, file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
