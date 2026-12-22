"""Pack OpenClonk game data into a zip for the Android app assets.

Uses the host c4group with the same packing and validation as the Web port
(tools/web/pack_assets.py) and writes:

  android/app/src/main/assets/game-data.zip      packed game groups
  android/app/src/main/assets/game-data.version  content stamp
  android/app/src/main/assets/menu/              original menu/tutorial graphics

The Kotlin shell (MainActivity) extracts the zip to the app-private game
directory on first start and whenever the stamp changes; the engine is
pointed at that directory via --system-data-path=.
"""

import argparse
import hashlib
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "web"))
from pack_assets import GROUPS, MUSIC_GROUP, MUSIC_ENTRIES, pack_group

REPO_ROOT = Path(__file__).resolve().parent.parent.parent

MENU_GRAPHICS = {
    "start-background.jpg": "Graphics.ocg/Loader1.jpg",
    "start-logo.png": "Graphics.ocg/StartupLogo.png",
    "tutorial-hands.png": "Graphics.ocg/Hand.png",
    "tutorial-cursor.png": "Graphics.ocg/Cursor.png",
    "tutorial-menu.png": "Graphics.ocg/Menu.png",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--planet", type=Path, default=REPO_ROOT / "planet")
    parser.add_argument("--c4group", type=Path, required=True, help="Host c4group executable")
    parser.add_argument("--output", type=Path,
                        default=REPO_ROOT / "android/app/src/main/assets/game-data.zip")
    parser.add_argument("--menu-output", type=Path,
                        default=REPO_ROOT / "android/app/src/main/assets/menu")
    parser.add_argument("--include-music", action="store_true")
    args = parser.parse_args()

    planet = args.planet.resolve()
    tool = args.c4group.resolve(strict=True)
    output = args.output.resolve()
    groups = dict(GROUPS)
    if args.include_music:
        groups[MUSIC_GROUP] = MUSIC_ENTRIES
    source_groups = {path.name: path for path in planet.iterdir()}
    missing = groups.keys() - source_groups.keys()
    if missing:
        raise ValueError(f"Missing case-exact groups in {planet}: {', '.join(sorted(missing))}")
    missing_menu = [source for source in MENU_GRAPHICS.values() if not (planet / source).is_file()]
    if missing_menu:
        raise ValueError(f"Missing menu graphics in {planet}: {', '.join(missing_menu)}")

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".android-stage-") as work:
        work = Path(work)
        packs = work / "packs"
        packs.mkdir()
        digest = hashlib.sha256()
        for name, required_entries in sorted(groups.items()):
            size, sha = pack_group(tool, source_groups[name], packs / name, work, required_entries)
            digest.update(f"{name}\t{size}\t{sha}\n".encode("ascii"))
        version = digest.hexdigest()
        with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as zipf:
            for name in sorted(groups):
                zipf.write(packs / name, name)
        (output.parent / "game-data.version").write_text(version + "\n", encoding="ascii")
    menu_output = args.menu_output.resolve()
    menu_output.mkdir(parents=True, exist_ok=True)
    for target, source in MENU_GRAPHICS.items():
        shutil.copyfile(planet / source, menu_output / target)
    print(f"Packed {len(groups)} groups -> {output} (version {version[:12]})")
    print(f"Copied {len(MENU_GRAPHICS)} original menu graphics -> {menu_output}")


if __name__ == "__main__":
    main()
