#!/usr/bin/env python3
"""Start the app in simulators of iPhones and an iPad and check that it works.

  tools/ios/build.sh simulator
  tools/ios/simulator_test.py --screenshots /tmp/screenshots

For each device: the home screen appears, the app survives a visit to another
app, a tutorial runs, and a test game gives the same result as on all other
platforms (see tools/ci_checksum.py), which network games depend on. The engine is asked over its control socket (see
tools/oc_ctl.py), because the simulator shares the network of the Mac.
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_APP = REPO / "build/ios/simulator/RelWithDebInfo-iphonesimulator/OpenClonk.app"
sys.path.insert(0, str(REPO / "tools"))
from oc_ctl import pick_free_tcp_port, send_command  # noqa: E402
from oc_run import make_dummy_player  # noqa: E402


def simctl(*args, timeout=300, check=True):
    result = subprocess.run(["xcrun", "simctl", *map(str, args)], capture_output=True, text=True, timeout=timeout)
    if check and result.returncode:
        raise RuntimeError(f"simctl {' '.join(map(str, args))}: {result.stderr.strip() or result.stdout.strip()}")
    return result.stdout


def list_devices():
    """All installed iPhones and iPads as (name, id), newest system first."""
    runtimes = json.loads(simctl("list", "devices", "available", "--json"))["devices"]

    def version(runtime):
        return [int(part) for part in runtime.rsplit("iOS-", 1)[-1].split("-") if part.isdigit()]
    return [(device["name"], device["udid"])
            for runtime in sorted((r for r in runtimes if "iOS-" in r), key=version, reverse=True)
            for device in runtimes[runtime]]


def choose_devices(kinds):
    """The newest device of each kind, given as the start of its name."""
    devices = list_devices()
    chosen = [next((d for d in devices if d[0].startswith(kind)), None) for kind in kinds]
    return [device for device in chosen if device] or sys.exit("No simulator of an iPhone or iPad")


class App:
    def __init__(self, device, app, language):
        self.device, self.app = device, app
        self.bundle_id = subprocess.run(
            ["plutil", "-extract", "CFBundleIdentifier", "raw", str(app / "Info.plist")],
            capture_output=True, text=True, check=True).stdout.strip()
        self.language = language
        self.endpoint = None

    def install(self):
        # A freshly started simulator is sometimes too busy
        for attempt in range(3):
            try:
                simctl("install", self.device, self.app, timeout=400)
                return
            except (RuntimeError, subprocess.TimeoutExpired):
                if attempt == 2:
                    raise
                time.sleep(20)

    def user_data(self):
        return Path(simctl("get_app_container", self.device, self.bundle_id, "data").strip()) / "Library/Application Support/OpenClonk"

    def start(self, *args):
        self.endpoint = f"tcp:127.0.0.1:{pick_free_tcp_port()}"
        simctl("launch", "--terminate-running-process", self.device, self.bundle_id,
               f"--control-socket={self.endpoint}", *args,
               "-AppleLanguages", f"({self.language})")

    def ask(self, command, **values):
        reply = send_command(self.endpoint, {"cmd": command, **values}, timeout=30)
        if not reply.get("ok"):
            raise RuntimeError(f"{command}: {reply}")
        return reply

    def touch_button(self, label):
        """Touch a button of a menu."""
        gui = self.ask("gui")
        buttons = [e for e in gui["elements"] if e["type"] == "button" and e["label"] == label]
        if not buttons:
            raise RuntimeError(f"There is no button {label}")
        # (touches are measured in pixels, menus in larger units that depend on the size of the screen)
        scale = int(re.findall(r"Display: (\d+)x", self.log())[-1]) / gui["screen"]["width"]
        for phase in ("down", "up"):
            self.ask("touch", phase=phase, x=round(buttons[0]["cx"] * scale), y=round(buttons[0]["cy"] * scale))
            time.sleep(0.2)
        deadline = time.monotonic() + 60
        while any(e["type"] == "button" and e["label"] == label for e in self.ask("gui")["elements"]):
            if time.monotonic() > deadline:
                raise RuntimeError(f"Touching the button {label} did nothing")
            time.sleep(0.5)

    def wait(self, description, condition, seconds):
        deadline = time.monotonic() + seconds
        status = None
        while time.monotonic() < deadline:
            try:
                status = self.ask("status")
                if condition(status):
                    return status
            except (OSError, RuntimeError, ValueError) as error:
                status = str(error)
            time.sleep(0.5)
        raise RuntimeError(f"Waited {seconds} s for {description}; last status: {status}")

    def log(self):
        path = self.user_data() / "OpenClonk.log"
        return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else "(no log)"


def test_device(name, device, app_path, language, screenshots, checksum):
    print(f"=== {name}", flush=True)
    app = App(device, app_path, language)

    def screenshot(what):
        if not screenshots:
            return
        path = screenshots / f"{re.sub(r'[^A-Za-z0-9]+', '-', name).strip('-')}-{what}.png"
        try:
            simctl("io", device, "screenshot", path)
        except RuntimeError as error:
            # Foldable devices have two displays
            displays = re.findall(r"--display=(\d+)", str(error))
            if not displays:
                raise
            for display in displays:
                simctl("io", device, "screenshot", f"--display={display}", path.with_stem(f"{path.stem}-display{display}"))

    simctl("boot", device, check=False)
    simctl("bootstatus", device, "-b", timeout=900)
    app.install()
    try:
        user_data = app.user_data()
        user_data.mkdir(parents=True, exist_ok=True)
        player = make_dummy_player(user_data)

        app.start()
        status = app.wait("the home screen", lambda s: s.get("state") == "Startup", 180)
        time.sleep(5)
        screenshot("start")

        # iOS ends apps that draw in the background.
        simctl("launch", device, "com.apple.Preferences")
        time.sleep(8)
        simctl("launch", device, app.bundle_id)
        # A restarted app would have no control socket
        app.wait("the app after a visit to another app",
                 lambda s: s.get("state") == "Startup" and s.get("render_frame", 0) > status.get("render_frame", 0), 30)
        for line in ("App paused", "App resumed"):
            if line not in app.log():
                raise RuntimeError(f'"{line}" is missing in the log')
        app.touch_button("Schließen" if language == "de" else "Close")
        time.sleep(3)
        screenshot("home")
        print("Home screen and background: ok", flush=True)

        game = Path(simctl("get_app_container", device, app.bundle_id, "app").strip()) / "game"
        app.start("--fullscreen", "--nonetwork", game / "Tutorials.ocf/Tutorial01.ocs", player)
        frame = app.wait("the tutorial", lambda s: s.get("is_running"), 240).get("frame", 0)
        app.wait("the game to go on", lambda s: s.get("frame", 0) > frame + 20, 120)  # (the simulator may take seconds to draw a frame)
        screenshot("game")
        print("Game: ok", flush=True)
        if "Duo" in name:  # TEMPORARY: can the simulator be unfolded?
            for args in (["enumerate"], ["screenConfig", "--display=3", "power", "on"], ["screenConfig", "--display=1", "power", "off"]):
                try:
                    print(args, simctl("io", device, *args), flush=True)
                except (RuntimeError, subprocess.TimeoutExpired) as error:
                    print(args, error, flush=True)
            time.sleep(15)
            screenshot("unfolded")

        if checksum:
            seed, length, expected = checksum.split(":")
            scenario = user_data / "ProfileSlice.ocs"
            shutil.copytree(REPO / "planet/Tests.ocf/ProfileSlice.ocs", scenario, dirs_exist_ok=True)
            app.start("--editor", "--nonetwork", "--unthrottled", f"--seed={seed}", f"--scenpar=Length={length}", scenario)
            app.wait("the test game", lambda s: s.get("is_running"), 120)
            app.ask("resume")  # (without a player, games start paused)
            deadline = time.monotonic() + 300
            while "ProfileSlice: done" not in app.log() and time.monotonic() < deadline:
                time.sleep(1)
            result = re.findall(r"ProfileSlice: checksum=(\d+)", app.log())
            if result != [expected]:
                raise RuntimeError(f"The test game gave {result}, not {expected}: network games with other platforms would fail")
            print("Same result as other platforms: ok", flush=True)

        errors = [line for line in app.log().splitlines() if "ERROR" in line or "alGenEffects Error" in line]
        if errors:
            raise RuntimeError("Errors in the log:\n" + "\n".join(errors[:20]))
    except Exception:
        print("--- OpenClonk.log\n" + "\n".join(app.log().splitlines()[-150:]), flush=True)
        try:
            screenshot("error")
        except RuntimeError as error:
            print(error)
        raise
    finally:
        simctl("terminate", device, app.bundle_id, check=False)
        simctl("shutdown", device, check=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--app", type=Path, default=DEFAULT_APP)
    parser.add_argument("--device", action="append", help="name of a simulator, e.g. 'iPad mini (A17 Pro)'; default: an iPhone, the iPhone Duo (if installed) and an iPad")
    parser.add_argument("--language", default="de")
    parser.add_argument("--screenshots", type=Path, help="folder for screenshots")
    parser.add_argument("--checksum", metavar="SEED:LENGTH:CHECKSUM", help="expected result of the test game")
    parser.add_argument("--list", action="store_true", help="only list the simulators")
    args = parser.parse_args()
    devices = list_devices()
    if args.list:
        print("\n".join(name for name, _ in devices))
        return
    if args.screenshots:
        args.screenshots.mkdir(parents=True, exist_ok=True)
    if args.device:
        chosen = [next((d for d in devices if d[0] == name), None) or sys.exit(f"No simulator named {name}") for name in args.device]
    else:
        chosen = choose_devices(["iPhone 1", "iPhone Duo", "iPad"])
    failed = []
    for name, device in chosen:
        try:
            test_device(name, device, args.app.resolve(), args.language, args.screenshots, args.checksum)
        except Exception as error:
            print(f"FAILED on {name}: {error}", flush=True)
            failed.append(name)
    if failed:
        sys.exit(1)


if __name__ == "__main__":
    main()
