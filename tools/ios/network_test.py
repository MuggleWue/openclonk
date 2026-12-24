#!/usr/bin/env python3
"""Play a network game between a Mac and the app on an iPhone and an iPad.

  tools/ios/build.sh simulator
  cmake -G Ninja -S . -B build/server -DHEADLESS_ONLY=ON
  cmake --build build/server --target openclonk-server c4group
  tools/ios/network_test.py build/server

The Mac hosts the ProfileSlice test scenario, the apps in the simulators join
with a player each. All three must reach the same state (see
tools/ci_network.py, which does the same between processes of one platform).
"""
import argparse
import shutil
import sys
import tempfile
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
from ci_checksum import provide_data  # noqa: E402
from ci_network import DESYNC_LINES, END_FRAME, HOST_SPEED, Process, free_ports  # noqa: E402
from ci_savegame import ERROR_LINE, SCENARIO, checksum  # noqa: E402
from simulator_test import DEFAULT_APP, App, choose_devices, simctl  # noqa: E402

LOBBY_SECONDS = 240  # The simulators are slow without a graphics card
TIMEOUT = 900


def wait_for(text, line, deadline):
    while time.monotonic() < deadline:
        if line in text():
            return
        time.sleep(1)
    raise RuntimeError(f'"{line}" did not appear')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("server", type=Path, help="build folder with openclonk-server and c4group for the Mac")
    parser.add_argument("--app", type=Path, default=DEFAULT_APP)
    args = parser.parse_args()
    build = args.server.resolve()
    provide_data(str(build))
    devices = choose_devices(["iPhone 1", "iPad"])
    root = tempfile.mkdtemp(prefix="oc-ios-net-")
    ports = free_ports(7)
    refserver = ports.pop()
    server = Process(str(build / "openclonk-server"), str(build / "c4group"), root, "host", *ports[:2], refserver, False)
    apps = []
    try:
        for _, device in devices:
            simctl("boot", device, check=False)
        for index, (name, device) in enumerate(devices):
            simctl("bootstatus", device, "-b", timeout=900)
            simctl("install", device, args.app.resolve())
            app = App(device, args.app.resolve(), "en")
            # Creates the folder of the client, its configuration and its player
            client = Process("", str(build / "c4group"), root, f"client{index + 1}", *ports[2 + 2 * index:4 + 2 * index], refserver, True)
            user_data = app.user_data()
            user_data.mkdir(parents=True, exist_ok=True)
            (user_data / "OpenClonk.log").unlink(missing_ok=True)
            player = shutil.copy(client.player, user_data)
            config = user_data / "network-test.txt"
            config.write_text(Path(client.config).read_text().replace(client.userdata, str(user_data)))
            arguments = [a for a in client.args[1:] if not a.startswith("--config")]
            apps.append((name, app, [f"--config={config}", *arguments, "--unthrottled", f"--join=127.0.0.1:{refserver}", player]))

        deadline = time.monotonic() + TIMEOUT
        server.start([f"--lobby={LOBBY_SECONDS}", "--seed=42", "--scenpar=Length=1", f"--scenpar=Speed={HOST_SPEED}",
                      f"--quit-after-frames={END_FRAME}", SCENARIO])
        wait_for(server.text, "Awaiting participants", deadline)
        for _, app, arguments in apps:
            app.start(*arguments)
        logs = {"Mac": server.text, **{name: app.log for name, app, _ in apps}}
        for log in logs.values():
            wait_for(log, "ProfileSlice: checksum=", deadline)
        sums = {name: checksum(log()) for name, log in logs.items()}
        print(f"Checksums: {sums}")
        if len(set(sums.values())) != 1:
            raise RuntimeError("The devices have reached different states")
        for name, log in logs.items():
            text = log()
            problems = ERROR_LINE.findall(text) + [line for line in DESYNC_LINES if line in text]
            if problems:
                raise RuntimeError(f"{name}: {problems[0]}")
    except Exception as error:
        for name, text in [("Mac", server.text)] + [(name, app.log) for name, app, _ in apps]:
            print(f"--- {name}\n" + "\n".join(text().splitlines()[-120:]))
        sys.exit(f"FAILED: {error}")
    finally:
        server.kill()
        for _, device in devices:
            simctl("shutdown", device, check=False)


if __name__ == "__main__":
    main()
