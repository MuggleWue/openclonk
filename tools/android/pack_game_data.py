"""Pack OpenClonk game data into a zip for the Android app assets.

Uses the host c4group, checks that the packed groups are complete and writes:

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
import struct
import subprocess
import tempfile
import zipfile
import zlib
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent.parent

# Groups with some entries that must be in them
GROUPS = {
    "System.ocg": ("Functions.c", "LanguageUS.txt", "PlayerControls.txt"),
    "Graphics.ocg": ("Endeavour.ttf", "Inter.ttf", "Inter-Bold.ttf", "Inter-LICENSE.txt", "Clouds1.jpg", "Clouds2.jpg"),
    "Material.ocg": ("TEXMAP.TXT", "Earth.ocm"),
    "Objects.ocd": ("Clonk.ocd/DefCore.txt", "Clonk.ocd/Graphics.mesh"),
    "Decoration.ocd": ("System.ocg/Scorches.c",),
    "Sound.ocg": ("Liquids.ocg/Splash1.wav",),
    "Tutorials.ocf": ("Tutorial01.ocs/Scenario.txt", "Tutorial.ocd/TutorialGoal.ocd/DefCore.txt"),
}

SCENARIO_GROUPS = {
    "Arena.ocf": ("FlintBrawl.ocs/Scenario.txt",),
    "Defense.ocf": ("FightForGidl.ocs/Scenario.txt", "Defense.ocd/Homebase.ocd/DefCore.txt"),
    "Missions.ocf": ("Crash.ocs/Scenario.txt",),
    "Parkour.ocf": ("Cavern.ocs/Scenario.txt",),
    "Worlds.ocf": ("AcidGoldMine.ocs/Scenario.txt",),
}

MUSIC_GROUP = "Music.ocg"
GZIP_MAGIC = b"\x1f\x8b"
C4GROUP_MAGIC = b"\x1e\x8c"
C4GROUP_ID = b"RedWolf Design GrpFolder\0"
HEADER_SIZE = 204
ENTRY_SIZE = 316
MAX_GROUP_BYTES = 128 * 1024**2
MAX_ASSET_BYTES = 256 * 1024**2

MENU_ASSETS = {
    "start-background.jpg": "Graphics.ocg/Loader1.jpg",
    "start-logo.png": "Graphics.ocg/StartupLogo.png",
    "Inter.ttf": "Graphics.ocg/Inter.ttf",
    "Inter-Bold.ttf": "Graphics.ocg/Inter-Bold.ttf",
}


def read_group(data, start, end):
    if end - start < HEADER_SIZE:
        raise ValueError("Truncated C4Group header")
    header = bytearray(byte ^ 237 for byte in data[start:start + HEADER_SIZE])
    for index in range(0, len(header), 3):
        header[index], header[index + 2] = header[index + 2], header[index]
    version, minor, count = struct.unpack_from("<iii", header, 28)
    if not header.startswith(C4GROUP_ID) or version != 1 or not 0 <= minor <= 2 or count < 0:
        raise ValueError("Invalid C4Group header")
    offset = start + HEADER_SIZE + count * ENTRY_SIZE
    if offset > end:
        raise ValueError("Truncated C4Group directory")
    entries = {}
    for index in range(start + HEADER_SIZE, offset, ENTRY_SIZE):
        name = data[index:index + 260].split(b"\0", 1)[0]
        child, size = struct.unpack_from("<ii", data, index + 264)
        if not name or len(name) == 260 or name in entries or size < 0 or offset + size > end:
            raise ValueError("Invalid C4Group entry")
        entries[name] = (offset, offset + size, bool(child))
        offset += size
    if offset != end:
        raise ValueError("Unexpected bytes after C4Group entries")
    return entries


def check_pack(path, required_entries):
    if not path.is_file() or not 0 < path.stat().st_size <= MAX_GROUP_BYTES:
        raise ValueError(f"Missing, empty or oversized pack: {path.name}")
    packed = path.read_bytes()
    if packed[:2] not in (C4GROUP_MAGIC, GZIP_MAGIC):
        raise ValueError(f"{path.name}: Invalid C4Group compression header")
    inflator = zlib.decompressobj(zlib.MAX_WBITS + 16)
    unpacked = inflator.decompress(GZIP_MAGIC + packed[2:], MAX_ASSET_BYTES + 1)
    if not inflator.eof or inflator.unused_data or len(unpacked) > MAX_ASSET_BYTES:
        raise ValueError(f"{path.name}: Truncated, oversized or invalid C4Group stream")
    root = read_group(unpacked, 0, len(unpacked))
    for required in required_entries:
        entries = root
        parts = required.encode("ascii").split(b"/")
        for part in parts[:-1]:
            start, end, child = entries.get(part, (0, 0, False))
            if not child:
                raise ValueError(f"{path.name}: Missing required child group in {required}")
            entries = read_group(unpacked, start, end)
        start, end, child = entries.get(parts[-1], (0, 0, False))
        if child or end <= start:
            raise ValueError(f"{path.name}: Missing required file {required}")
    return len(packed), hashlib.sha256(packed).hexdigest()


def pack_group(tool, source, destination, work_dir, required_entries):
    if not source.is_dir():
        raise ValueError(f"Missing source group directory: {source}")
    result = subprocess.run(
        [str(tool), str(source), "-t", str(destination)],
        cwd=work_dir, capture_output=True, text=True, errors="replace", check=False,
    )
    details = (result.stderr.strip() or result.stdout.strip())[-2000:]
    if result.returncode:
        raise ValueError(f"c4group exited with code {result.returncode} for {source.name}: {details}")
    try:
        return check_pack(destination, required_entries)
    except (ValueError, zlib.error) as error:
        raise ValueError(f"c4group did not produce a valid {source.name}: {error}\n{details}") from error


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
