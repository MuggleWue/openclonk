#!/usr/bin/env python3
"""Run the SailfishOS app on a computer with a stand-in for the home screen and check that it works.

  cmake -S . -B build/sailfishos/test -G Ninja -DOC_PLATFORM_SAILFISH=ON && ninja -C build/sailfishos/test openclonk
  python3 tools/sailfishos/test/run.py build/sailfishos/test/openclonk --screenshots /tmp/screenshots

Checked are: the picture and the touch screen in both landscape orientations, the keyboard, a link, the way
to the background and back, a tutorial, closing the app, and that it stays in sync with other platforms.
SDL 3 needs Wayland. Also needed: a C compiler, pkg-config, wayland-scanner, libwayland-dev, libpng-dev,
python3-gi, python3-pil, dbus and a software OpenGL ES 3 (Mesa).
"""
import argparse
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / "tools"))
from oc_ctl import pick_free_tcp_port, send_command  # noqa: E402
from oc_run import make_dummy_player  # noqa: E402

# Width and height in pixels and in mm, always in portrait
SCREENS = {"phone": (1080, 2520, 68, 158), "small phone": (720, 1440, 62, 124), "tablet": (1536, 2048, 120, 160)}
LANDSCAPE, LANDSCAPE_INVERTED = 2, 8  # Qt::ScreenOrientation
CHECKSUM = 625545  # of seed 7 and length 1, see .github/workflows/ci.yml
TURNED_90, TURNED_270 = 1, 3  # wl_output.transform


class Helper:
    """A program that takes commands from a named pipe"""
    def __init__(self, work, name, *command, env=None):
        self.pipe, self.output = work / f"{name}.pipe", work / f"{name}.txt"
        os.mkfifo(self.pipe)
        with open(self.output, "w", encoding="utf-8") as output:
            self.process = subprocess.Popen([str(part).replace("PIPE", str(self.pipe)) for part in command], stdout=output, stderr=output, env=env)
        self.wait("ready")

    def tell(self, command):
        with open(self.pipe, "w", encoding="utf-8") as pipe:
            pipe.write(command + "\n")

    def lines(self):
        return self.output.read_text(encoding="utf-8").splitlines()

    def wait(self, start, after=0, seconds=20):
        """Waits for a line that begins with the text, after the given number of lines"""
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            for line in self.lines()[after:]:
                if line.startswith(start):
                    return line
            time.sleep(0.05)
        raise RuntimeError(f"No \"{start}\" from {self.output.name}:\n" + "\n".join(self.lines()[-20:]))


class Test:
    def __init__(self, args, screen, work):
        self.args, self.work = args, work
        self.width, self.height, *size_mm = SCREENS[screen]
        self.name = screen.replace(" ", "-")
        self.orientation = LANDSCAPE
        self.app = None
        protocol = REPO / "src/platform/wayland-surface-extension.xml"
        for kind, name in (("server-header", "wayland-surface-extension-server-protocol.h"), ("private-code", "protocol.c")):
            subprocess.run(["wayland-scanner", kind, protocol, work / name], check=True)
        libraries = subprocess.run(["pkg-config", "--cflags", "--libs", "wayland-server", "libpng"], capture_output=True, text=True, check=True).stdout.split()
        subprocess.run(["cc", "-O1", f"-I{work}", HERE / "home_screen.c", work / "protocol.c", "-o", work / "home_screen", *libraries], check=True)

        self.env = {**os.environ, "HOME": str(work / "home"), "XDG_RUNTIME_DIR": str(work), "WAYLAND_DISPLAY": "test",
                    "LIBGL_ALWAYS_SOFTWARE": "1", "ALSOFT_DRIVERS": "null"}
        (work / "home/Pictures/Camera").mkdir(parents=True)
        self.user_data = work / "home/.local/share/org.openclonk/openclonk"
        self.user_data.mkdir(parents=True)
        self.home_screen = Helper(work, "home_screen", work / "home_screen", "test", "PIPE", self.width, self.height, *size_mm, env=self.env)
        self.keyboard = Helper(work, "keyboard", args.system_python, HERE / "keyboard.py", "PIPE", work / "keyboard", env=self.env)

    def start(self, *args):
        """Starts the app; it has to be closed before"""
        self.endpoint = f"tcp:127.0.0.1:{pick_free_tcp_port()}"
        with open(self.work / "app.txt", "w", encoding="utf-8") as output:
            self.app = subprocess.Popen([self.args.app.resolve(), f"--control-socket={self.endpoint}", f"--system-data-path={self.args.game_data.resolve()}", *map(str, args)],
                                        stdout=output, stderr=output, env=self.env, cwd=self.work)

    def ask(self, command, timeout=30, **values):
        reply = send_command(self.endpoint, {"cmd": command, **values}, timeout=timeout)
        if not reply.get("ok"):
            raise RuntimeError(f"{command}: {reply}")
        return reply

    def wait(self, description, condition, command="status", seconds=60):
        deadline = time.monotonic() + seconds
        reply = None
        while time.monotonic() < deadline:
            if self.app.poll() is not None:
                raise RuntimeError(f"The app ended with {self.app.returncode} while waiting for {description}")
            try:
                reply = self.ask(command)
                if condition(reply):
                    return reply
            except (OSError, RuntimeError, ValueError) as error:
                reply = str(error)
            time.sleep(0.2)
        raise RuntimeError(f"Waited {seconds} s for {description}; last answer: {str(reply)[:3000]}")

    def to_screen(self, x, y):
        """From a position in the picture of the game to the one on the portrait screen"""
        return (self.width - 1 - y, x) if self.orientation == LANDSCAPE else (y, self.height - 1 - x)

    def tap(self, x, y):
        x, y = self.to_screen(x, y)
        self.home_screen.tell(f"down 0 {x} {y}")
        time.sleep(0.1)
        self.home_screen.tell("up 0")

    def tap_element(self, gui, element):
        zoom = self.height / gui["screen"]["width"]
        self.tap(element["cx"] * zoom, element["cy"] * zoom)

    def screenshot(self, what):
        """The picture that the player sees"""
        path = self.work / "screen.png"
        before = len(self.home_screen.lines())
        self.home_screen.tell(f"shot {path}")
        self.home_screen.wait("shot", before)
        picture = Image.open(path)
        if picture.size != (self.width, self.height):
            raise RuntimeError(f"The picture has {picture.size} pixels")
        picture = picture.transpose(Image.Transpose.ROTATE_90 if self.orientation == LANDSCAPE else Image.Transpose.ROTATE_270)
        if self.args.screenshots:
            picture.save(self.args.screenshots / f"{self.name}-{what}.png")
        return picture

    def log(self):
        path = self.user_data / "OpenClonk.log"
        return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else "(no log)"

    def stop(self):
        for program in (self.app, self.keyboard.process, self.home_screen.process):
            if program and program.poll() is None:
                program.kill()
                program.wait()


def find(gui, kind, text):
    """The element of this type with the text as its label or tooltip"""
    for element in gui["elements"]:
        if element["type"] == kind and text in (element.get("label"), element.get("tooltip")):
            return element
    return None


def test_app(test):
    def tap(kind, text):
        gui = test.wait(f"the {kind} \"{text}\"", lambda g: find(g, kind, text), "gui", 20)
        test.tap_element(gui, find(gui, kind, text))

    def text_field():
        return next(element for element in test.ask("gui")["elements"] if element["type"] == "edit")

    def turn(transform, orientation):
        before = len(test.home_screen.lines())
        test.home_screen.tell(f"transform {transform}")
        test.home_screen.wait(f"orientation {orientation}", before)
        test.orientation = orientation

    player = make_dummy_player(test.user_data)
    test.start("--language=US")
    test.wait("the home screen", lambda s: s.get("state") == "Startup")
    test.home_screen.wait("window")
    test.home_screen.wait(f"orientation {LANDSCAPE}")
    # "What's new" of a new version
    tap("button", "Close")
    test.wait("the dialog to close", lambda g: not find(g, "label", "What's new"), "gui", 10)
    time.sleep(1)
    upright = test.screenshot("start")

    # Hold the device the other way round
    turn(TURNED_90, LANDSCAPE_INVERTED)
    time.sleep(1)
    if ImageStat.Stat(ImageChops.difference(upright, test.screenshot("start-turned"))).mean[0] > 10:
        raise RuntimeError("The picture looks different after turning the device")
    tap("button", "Network")
    # The rules for internet games appear once
    tap("button", "Agree")
    test.wait("the network page", lambda g: any(e["type"] == "edit" for e in g["elements"]), "gui", 20)
    turn(TURNED_270, LANDSCAPE)
    print("Picture and touch screen: ok", flush=True)

    test.tap_element(test.ask("gui"), text_field())
    test.keyboard.wait("call showInputMethod")
    test.keyboard.wait("call appOrientationChanged 90")
    test.keyboard.tell(f"area 0 0 {test.width // 2} {test.height}")
    test.keyboard.tell("text Hällo, wörld")
    test.keyboard.tell("key 0x01000003")  # Qt::Key_Backspace
    test.keyboard.tell("ask selection")
    test.keyboard.wait("answer selection False")
    test.wait("the typed text", lambda _: text_field()["label"] == "Hällo, wörl", seconds=5)
    time.sleep(1)
    test.screenshot("keyboard")
    test.keyboard.tell("hide")
    test.wait("the text field to be left", lambda g: "text_input" not in g, "gui", 5)
    print("Keyboard: ok", flush=True)

    tap("button", "About")
    tap("button", "Homepage")
    test.home_screen.wait("url https://github.com/")
    time.sleep(1)
    test.screenshot("about")
    print("Link in the browser: ok", flush=True)

    frame = test.ask("status")["render_frame"]
    test.home_screen.tell("visibility 3")
    time.sleep(1.5)
    test.home_screen.tell("visibility 5")
    test.wait("the app after a visit to the home screen", lambda s: s["render_frame"] > frame, seconds=10)
    print("Background: ok", flush=True)

    test.home_screen.tell("close")
    if test.app.wait(20) != 2:  # C4XRV_Aborted, the player has not finished a game
        raise RuntimeError(f"The app ended with {test.app.returncode}")

    test.start("--nonetwork", test.args.game_data / "Tutorials.ocf/Tutorial01.ocs", player)
    frame = test.wait("the tutorial", lambda s: s.get("is_running")).get("frame", 0)
    test.wait("the game to go on", lambda s: s["frame"] > frame + 60 and s["render_frame"] > 20)
    test.screenshot("game")
    test.home_screen.tell("visibility 3")
    time.sleep(0.5)
    if send_command(test.endpoint, {"cmd": "status"}, timeout=1.5).get("ok"):
        raise RuntimeError("The game goes on in the background")
    test.home_screen.tell("visibility 5")
    test.wait("the game to go on after a visit to the home screen", lambda s: s["frame"] > frame + 90)
    print("Game: ok", flush=True)

    # Like tools/ci_checksum.py: with the same result as on all other platforms, they can play together.
    test.home_screen.tell("close")
    test.app.wait(20)
    test.start("--editor", "--nonetwork", "--unthrottled", "--seed=7", "--scenpar=Length=1", REPO / "planet/Tests.ocf/ProfileSlice.ocs")
    test.wait("the test scenario", lambda s: s.get("is_running"))
    test.ask("resume")
    deadline = time.monotonic() + 120
    while "ProfileSlice: checksum=" not in test.log():
        if time.monotonic() > deadline or test.app.poll() is not None:
            raise RuntimeError("The test scenario did not end")
        time.sleep(0.5)
    if f"checksum={CHECKSUM}" not in test.log():
        raise RuntimeError("Out of sync with other platforms: " + test.log().split("ProfileSlice: ")[-1].splitlines()[0])
    print("In sync with other platforms: ok", flush=True)

    errors = [line for line in test.log().splitlines() if "ERROR" in line or "[CRASH]" in line]
    if errors:
        raise RuntimeError("Errors in the log:\n" + "\n".join(errors[:20]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("app", type=Path, help="openclonk, built with -DOC_PLATFORM_SAILFISH=ON for this computer")
    parser.add_argument("--game-data", type=Path, default=REPO / "planet")
    parser.add_argument("--screen", choices=SCREENS, action="append", help="default: phone")
    parser.add_argument("--screenshots", type=Path, help="folder for screenshots")
    parser.add_argument("--system-python", default="/usr/bin/python3", help="Python with PyGObject")
    args = parser.parse_args()
    if "DBUS_SESSION_BUS_ADDRESS" not in os.environ or not os.environ.get("OC_TEST_BUS"):
        # A bus of its own: the one of the desktop may have a real keyboard
        os.environ["OC_TEST_BUS"] = "1"
        os.execvp("dbus-run-session", ["dbus-run-session", "--", sys.executable, *sys.argv])
    if args.screenshots:
        args.screenshots.mkdir(parents=True, exist_ok=True)
    failed = False
    for screen in args.screen or ["phone"]:
        print(f"=== {screen}", flush=True)
        with tempfile.TemporaryDirectory() as work:
            test = Test(args, screen, Path(work))
            try:
                test_app(test)
            except Exception as error:
                failed = True
                print("--- OpenClonk.log\n" + "\n".join(test.log().splitlines()[-100:]))
                print("--- Output\n" + (test.work / "app.txt").read_text(errors="replace")[-3000:])
                print(f"FAILED on {screen}: {error}", flush=True)
            finally:
                test.stop()
    sys.exit(failed)


if __name__ == "__main__":
    main()
