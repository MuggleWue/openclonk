"""Pack OpenClonk game data into a zip for the Android app assets.

Uses the host c4group with the same packing and validation as the Web port
(tools/web/pack_assets.py) and writes:

  android/app/src/main/assets/game-data.zip      packed game groups and music
  android/app/src/main/assets/game-data.version  content stamp
  android/app/src/main/assets/menu/              original menu graphics and fonts

The Kotlin shell (MainActivity) extracts the zip to the app-private game
directory on first start and whenever the stamp changes; the engine is
pointed at that directory via --system-data-path=.

With --directory, the same groups and music are written into a folder instead.
The iPhone and iPad app contains them like that (tools/ios/build.sh).
"""

import argparse
import hashlib
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "web"))
from pack_assets import GROUPS, MUSIC_GROUP, pack_group

REPO_ROOT = Path(__file__).resolve().parent.parent.parent

# Scenario folders which the Web port leaves out
SCENARIO_GROUPS = {
    "Arena.ocf": ("FlintBrawl.ocs/Scenario.txt",),
    "Defense.ocf": ("FightForGidl.ocs/Scenario.txt", "Defense.ocd/Homebase.ocd/DefCore.txt"),
    "Missions.ocf": ("Crash.ocs/Scenario.txt",),
    "Parkour.ocf": ("Cavern.ocs/Scenario.txt",),
    "Worlds.ocf": ("AcidGoldMine.ocs/Scenario.txt",),
}

MENU_ASSETS = {
    "start-background.jpg": "Graphics.ocg/Loader1.jpg",
    "start-logo.png": "Graphics.ocg/StartupLogo.png",
    "Inter.ttf": "Graphics.ocg/Inter.ttf",
    "Inter-Bold.ttf": "Graphics.ocg/Inter-Bold.ttf",
}


def pack_directory(tool, directory, groups, source_groups, music):
    if directory.exists():
        if any(directory.iterdir()) and not (directory / "System.ocg").exists():
            raise ValueError(f"{directory} does not look like packed game data; not replacing it")
        shutil.rmtree(directory)
    (directory / MUSIC_GROUP).mkdir(parents=True)
    with tempfile.TemporaryDirectory(prefix="oc-game-data-") as work:
        for name, required_entries in sorted(groups.items()):
            pack_group(tool, source_groups[name], directory / name, Path(work), required_entries)
    for path in music:
        shutil.copyfile(path, directory / MUSIC_GROUP / path.name)
    print(f"Packed {len(groups)} groups and {len(music)} music files -> {directory}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--planet", type=Path, default=REPO_ROOT / "planet")
    parser.add_argument("--c4group", type=Path, required=True, help="Host c4group executable")
    parser.add_argument("--output", type=Path,
                        default=REPO_ROOT / "android/app/src/main/assets/game-data.zip")
    parser.add_argument("--directory", type=Path, help="Write the game data into this folder instead of the Android assets")
    parser.add_argument("--menu-output", type=Path,
                        default=REPO_ROOT / "android/app/src/main/assets/menu")
    parser.add_argument("--no-music", action="store_true", help="Leave out the music (about 33 MB)")
    args = parser.parse_args()

    planet = args.planet.resolve()
    tool = args.c4group.resolve(strict=True)
    output = args.output.resolve()
    groups = {**GROUPS, **SCENARIO_GROUPS}
    source_groups = {path.name: path for path in planet.iterdir()}
    missing = groups.keys() - source_groups.keys()
    if missing:
        raise ValueError(f"Missing case-exact groups in {planet}: {', '.join(sorted(missing))}")
    # The music stays a folder: the engine plays files of a folder from the storage,
    # but keeps all music of a packed group in memory.
    music = [] if args.no_music else sorted(path for path in (planet / MUSIC_GROUP).glob("*") if path.is_file())
    if not args.no_music and not any(path.suffix == ".ogg" for path in music):
        raise ValueError(f"No music in {planet / MUSIC_GROUP}")
    missing_menu = [source for source in MENU_ASSETS.values() if not (planet / source).is_file()]
    if missing_menu:
        raise ValueError(f"Missing menu assets in {planet}: {', '.join(missing_menu)}")

    if args.directory:
        pack_directory(tool, args.directory.resolve(), groups, source_groups, music)
        return

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".android-stage-") as work:
        work = Path(work)
        packs = work / "packs"
        packs.mkdir()
        digest = hashlib.sha256()
        for name, required_entries in sorted(groups.items()):
            size, sha = pack_group(tool, source_groups[name], packs / name, work, required_entries)
            digest.update(f"{name}\t{size}\t{sha}\n".encode("ascii"))
        for path in music:
            sha = hashlib.sha256(path.read_bytes()).hexdigest()
            digest.update(f"{MUSIC_GROUP}/{path.name}\t{path.stat().st_size}\t{sha}\n".encode("utf-8"))
        version = digest.hexdigest()
        with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as zipf:
            for name in sorted(groups):
                zipf.write(packs / name, name)
            for path in music:
                zipf.write(path, f"{MUSIC_GROUP}/{path.name}")
        (output.parent / "game-data.version").write_text(version + "\n", encoding="ascii")
    menu_output = args.menu_output.resolve()
    menu_output.mkdir(parents=True, exist_ok=True)
    for old_file in menu_output.iterdir():
        if old_file.is_file() and old_file.name not in MENU_ASSETS:
            old_file.unlink()
    for target, source in MENU_ASSETS.items():
        shutil.copyfile(planet / source, menu_output / target)
    print(f"Packed {len(groups)} groups and {len(music)} music files -> {output} (version {version[:12]})")
    print(f"Copied {len(MENU_ASSETS)} original menu assets -> {menu_output}")


if __name__ == "__main__":
    main()
