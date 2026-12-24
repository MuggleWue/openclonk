#!/usr/bin/env python3
"""Play a network game between two Macs and the app on an iPhone.

  tools/ios/build.sh simulator
  cmake -G Ninja -S . -B build/server -DHEADLESS_ONLY=ON
  cmake --build build/server --target openclonk-server c4group
  tools/ios/network_test.py build/server

The Mac hosts the ProfileSlice test scenario. A second game on the Mac and the
app in the simulator join with a player each. Every 100 frames, the engine
compares the state of all devices; none may differ or lose the connection
(tools/ci_network.py does the same between processes of one platform).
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
from ci_network import DESYNC_LINES, HOST_SPEED, Process, free_ports  # noqa: E402
from ci_savegame import ERROR_LINE, SCENARIO  # noqa: E402
from simulator_test import DEFAULT_APP, App, choose_devices, simctl  # noqa: E402

LOBBY_SECONDS = 120
FRAMES = 210  # two comparisons (the simulator takes seconds for each frame without a graphics card)
PROBLEMS = DESYNC_LINES + ["disconnected!"]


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
    [(name, device)] = choose_devices(["iPhone 1"])
    root = tempfile.mkdtemp(prefix="oc-ios-net-")
    ports = free_ports(7)
    refserver = ports.pop()

    def process(name, index, with_player):
        return Process(str(build / "openclonk-server"), str(build / "c4group"), root, name,
                       *ports[2 * index:2 * index + 2], refserver, with_player)
    host, mac = process("host", 0, False), process("mac", 1, True)
    # Only for its configuration, ports and player; the app plays with them
    phone = process("phone", 2, True)
    app = App(device, args.app.resolve(), "en")
    join = ["--unthrottled", f"--join=127.0.0.1:{refserver}"]
    logs = {"Mac (host)": host.text, "Mac": mac.text, name: app.log}
    try:
        simctl("boot", device, check=False)
        simctl("bootstatus", device, "-b", timeout=900)
        app.install()
        user_data = app.user_data()
        user_data.mkdir(parents=True, exist_ok=True)
        (user_data / "OpenClonk.log").unlink(missing_ok=True)
        player = shutil.copy(phone.player, user_data)
        config = user_data / "network-test.txt"
        config.write_text(Path(phone.config).read_text().replace(phone.userdata, str(user_data)))

        host.start([f"--lobby={LOBBY_SECONDS}", "--seed=42", "--scenpar=Length=1", f"--scenpar=Speed={HOST_SPEED}", SCENARIO])
        wait_for(host.text, "Awaiting participants", time.monotonic() + 60)
        app.start(f"--config={config}", *[a for a in phone.args[1:] if not a.startswith("--config")], *join, player)
        mac.start(join)
        app.wait("the network game", lambda s: s.get("is_running"), LOBBY_SECONDS + 300)
        app.wait(f"frame {FRAMES} of the network game", lambda s: s.get("frame", 0) >= FRAMES, 1200)
        for log in logs.values():
            # (the app does not have the folder that the scenario comes from)
            text = log().replace("FATAL ERROR: File not found or invalid: Tests.ocf", "")
            problems = ERROR_LINE.findall(text) + [line for line in PROBLEMS if line in text]
            if problems:
                raise RuntimeError(problems[0])
        print(f"{FRAMES} frames without a difference: ok")
    except Exception as error:
        for log_name, log in logs.items():
            print(f"--- {log_name}\n" + "\n".join(log().splitlines()[-120:]))
        sys.exit(f"FAILED: {error}")
    finally:
        host.kill()
        mac.kill()
        simctl("shutdown", device, check=False)


if __name__ == "__main__":
    main()
