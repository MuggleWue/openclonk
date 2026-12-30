#!/usr/bin/env python3
"""Persistent live-session controller for OpenClonk (--control-socket).

Supports both autonomous background sessions (--mode hidden) and collaborative
human+agent sessions (--mode visible), speaking the same
JSON-lines protocol over a local Unix socket.
"""
from __future__ import annotations

import argparse
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time

DEFAULT_IDLE_TIMEOUT = 60 * 60
INVALID_SESSION_GRACE = 60
DETACHED_PROCESSES: dict[int, subprocess.Popen] = {}

SCRIPT_DIR = Path(__file__).resolve().parent
REPO = SCRIPT_DIR.parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from oc_run import find_engine, make_dummy_player


def session_dir_for(name: str) -> Path:
    if "/" in name or "\\" in name:
        return Path(name).resolve()
    safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", name)
    return Path(tempfile.gettempdir()) / f"oc-ctl-{safe}"


def write_session_meta(sdir: Path, meta: dict) -> None:
    fd, temporary = tempfile.mkstemp(prefix=".session-", dir=sdir)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as stream:
            json.dump(meta, stream, indent=2)
        os.replace(temporary, sdir / "session.json")
    except Exception:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def load_session(name: str, require_alive: bool = True) -> tuple[Path, dict]:
    sdir = session_dir_for(name)
    meta_path = sdir / "session.json"
    if not meta_path.is_file():
        raise FileNotFoundError(
            f"No active session '{name}' (expected {meta_path}). Start one with: oc_ctl.py start ... (or list active sessions with: oc_ctl.py list)"
        )
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    alive = process_matches(meta)
    if require_alive and not alive:
        raise RuntimeError(
            f"Session '{name}' is not running (pid={meta.get('pid')} exited). "
            f"Check logs with: oc_ctl.py --session {name} logs, or clean up with: oc_ctl.py --session {name} stop"
        )
    if alive:
        meta["last_used"] = time.time()
        write_session_meta(sdir, meta)
        ensure_reaper(sdir, meta)
    return sdir, meta


def pid_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    except OSError:
        return False
    stat_path = Path(f"/proc/{pid}/stat")
    try:
        stat = stat_path.read_text(encoding="utf-8")
    except FileNotFoundError:
        return not Path("/proc/self/stat").exists()
    except OSError:
        return True
    fields = stat.rsplit(") ", 1)[-1].split()
    return not fields or fields[0] != "Z"


def process_identity(pid: int) -> dict | None:
    if not pid_alive(pid):
        return None
    identity: dict = {}
    try:
        stat = Path(f"/proc/{pid}/stat").read_text(encoding="utf-8")
        fields = stat.rsplit(") ", 1)[-1].split()
        identity["started"] = fields[19]
        command = Path(f"/proc/{pid}/cmdline").read_bytes().split(b"\0")
        identity["command"] = [part.decode("utf-8", errors="replace") for part in command if part]
    except (OSError, IndexError):
        pass
    if not identity:
        for key, column in (("started", "lstart="), ("command", "command=")):
            try:
                result = subprocess.run(
                    ["ps", "-p", str(pid), "-o", column],
                    capture_output=True,
                    text=True,
                    timeout=5,
                    check=False,
                    env={**os.environ, "LC_ALL": "C"},
                )
                if result.returncode == 0 and result.stdout.strip():
                    identity[key] = result.stdout.strip()
            except (OSError, subprocess.TimeoutExpired):
                pass
    return identity or None


def process_matches(meta: dict, process_key: str = "process") -> bool:
    pid_key = "pid" if process_key == "process" else "reaper_pid"
    pid = meta.get(pid_key, -1)
    if not pid_alive(pid):
        return False
    expected = meta.get(process_key)
    if not expected:
        return True
    current = process_identity(pid)
    return current is not None and all(current.get(key) == value for key, value in expected.items())


def pick_free_tcp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def _connect_socket(endpoint: str, timeout: float) -> socket.socket:
    if endpoint.startswith("tcp:"):
        addr_port = endpoint[4:]
        host, port_str = addr_port.rsplit(":", 1)
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        address = (host, int(port_str))
    else:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        address = endpoint
    try:
        sock.settimeout(timeout)
        sock.connect(address)
    except Exception:
        sock.close()
        raise
    return sock


CATEGORY_NAMES: dict[str, int] = {
    "staticback": 1 << 0,
    "structure": 1 << 1,
    "vehicle": 1 << 2,
    "living": 1 << 3,
    "object": 1 << 4,
    "goal": 1 << 5,
    "environment": 1 << 6,
    "rule": 1 << 12,
}


def parse_category(val: str) -> int:
    low = val.strip().lower()
    if low in CATEGORY_NAMES:
        return CATEGORY_NAMES[low]
    return int(val, 0)


def send_command(endpoint: str, payload: dict, timeout: float = 30.0) -> dict:
    # Single-command wrapper around send_batch; raises if socket fails before any response.
    results = send_batch(endpoint, [payload], timeout=timeout, continue_on_error=True)
    return results[0]


def send_batch(
    endpoint: str,
    payloads: list[dict],
    timeout: float = 30.0,
    continue_on_error: bool = False,
) -> list[dict]:
    if not payloads:
        return []
    sock = _connect_socket(endpoint, timeout)
    results: list[dict] = []
    buf = bytearray()
    try:
        for i, payload in enumerate(payloads):
            try:
                line = json.dumps(payload, separators=(",", ":")) + "\n"
                sock.sendall(line.encode("utf-8"))
                while b"\n" not in buf:
                    chunk = sock.recv(4096)
                    if not chunk:
                        break
                    buf.extend(chunk)
                if b"\n" in buf:
                    raw_line, rest = buf.split(b"\n", 1)
                    buf = bytearray(rest)
                    resp = json.loads(raw_line.decode("utf-8"))
                elif buf:
                    resp = json.loads(buf.decode("utf-8"))
                    buf.clear()
                else:
                    raise RuntimeError("Engine closed control socket without sending a response")
            except (OSError, RuntimeError, json.JSONDecodeError) as e:
                results.append({"ok": False, "error": str(e), "index": i})
                break
            results.append(resp)
            if payload.get("cmd") == "quit" and resp.get("ok", False):
                break
            if not resp.get("ok", False) and not continue_on_error:
                break
        return results
    finally:
        sock.close()


def _signal_session(meta: dict, sig: signal.Signals) -> None:
    if not process_matches(meta):
        return
    pid = meta.get("pid", -1)
    try:
        if meta.get("process_group") == pid and hasattr(os, "killpg"):
            os.killpg(pid, sig)
        else:
            os.kill(pid, sig)
    except ProcessLookupError:
        pass


def _wait_for_session_exit(meta: dict, timeout: float) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if not process_matches(meta):
            return True
        time.sleep(0.05)
    return not process_matches(meta)


def _reap_child(pid: int) -> None:
    proc = DETACHED_PROCESSES.get(pid)
    if proc is None:
        return
    try:
        proc.wait(timeout=0.2)
    except subprocess.TimeoutExpired:
        return
    except ChildProcessError:
        DETACHED_PROCESSES.pop(pid, None)
        return
    DETACHED_PROCESSES.pop(pid, None)


def _terminate_reaper(meta: dict) -> None:
    pid = meta.get("reaper_pid", -1)
    if pid == os.getpid():
        return
    if not process_matches(meta, "reaper_process"):
        _reap_child(pid)
        return
    try:
        os.kill(pid, signal.SIGTERM)
    except ProcessLookupError:
        _reap_child(pid)
        return
    deadline = time.monotonic() + 1.0
    while time.monotonic() < deadline and process_matches(meta, "reaper_process"):
        time.sleep(0.05)
    if process_matches(meta, "reaper_process") and hasattr(signal, "SIGKILL"):
        try:
            os.kill(pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
    _reap_child(pid)


def _terminate_session(sdir: Path, meta: dict, keep_dir: bool = False) -> tuple[int, dict | None]:
    pid = meta.get("pid", -1)
    quit_resp = None
    if process_matches(meta):
        endpoint = meta.get("socket", "")
        if endpoint:
            try:
                quit_resp = send_command(endpoint, {"cmd": "quit"}, timeout=5.0)
            except Exception as e:
                quit_resp = {"ok": False, "error": str(e)}
        if quit_resp and quit_resp.get("ok"):
            _wait_for_session_exit(meta, 5.0)
        if process_matches(meta):
            _signal_session(meta, signal.SIGTERM)
            _wait_for_session_exit(meta, 5.0)
        if process_matches(meta) and hasattr(signal, "SIGKILL"):
            _signal_session(meta, signal.SIGKILL)
            _wait_for_session_exit(meta, 1.0)
    _terminate_reaper(meta)
    if process_matches(meta):
        raise RuntimeError(f"Session process {pid} is still running; kept {sdir} for another cleanup attempt")
    _reap_child(pid)
    if not keep_dir:
        shutil.rmtree(sdir, ignore_errors=True)
    return pid, quit_resp


def reaper_command(sdir: Path) -> list[str]:
    return [sys.executable, str(Path(__file__).resolve()), "_reap", "--session-dir", str(sdir)]


def ensure_reaper(sdir: Path, meta: dict) -> int | None:
    with (sdir / "reaper.lock").open("a+") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        latest = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
        meta.clear()
        meta.update(latest)
        if process_matches(meta, "reaper_process"):
            return None
        proc = subprocess.Popen(
            reaper_command(sdir),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            cwd=REPO,
            start_new_session=True,
        )
        DETACHED_PROCESSES[proc.pid] = proc
        try:
            identity = process_identity(proc.pid)
            if identity is None:
                raise RuntimeError(f"Could not identify session reaper process {proc.pid}")
            meta["reaper_pid"] = proc.pid
            meta["reaper_process"] = identity
            write_session_meta(sdir, meta)
        except Exception:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
            DETACHED_PROCESSES.pop(proc.pid, None)
            raise
        return proc.pid


def session_expired(meta: dict, now: float) -> bool:
    try:
        idle_timeout = float(meta.get("idle_timeout", DEFAULT_IDLE_TIMEOUT))
        last_used = float(meta.get("last_used", meta.get("started_at", 0)))
    except (TypeError, ValueError):
        return False
    return idle_timeout > 0 and now - last_used >= idle_timeout


def session_socket_responsive(sdir: Path) -> bool:
    try:
        response = send_command(str((sdir / "ctl.sock").resolve()), {"cmd": "ping"}, timeout=0.2)
        return bool(response.get("ok"))
    except OSError:
        return False


def collect_session_garbage(sdir: Path, now: float) -> str | None:
    meta_path = sdir / "session.json"
    try:
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        if now - sdir.stat().st_mtime < INVALID_SESSION_GRACE or session_socket_responsive(sdir):
            return None
        shutil.rmtree(sdir)
        return "invalid"
    if not pid_alive(meta.get("pid", -1)):
        _terminate_session(sdir, meta)
        return "exited"
    if meta.get("process") and not process_matches(meta):
        _terminate_session(sdir, meta)
        return "stale"
    if meta.get("process") and session_expired(meta, now):
        latest = json.loads(meta_path.read_text(encoding="utf-8"))
        if session_expired(latest, now):
            _terminate_session(sdir, latest)
            return "idle"
    ensure_reaper(sdir, meta)
    return None


def collect_garbage(tmp: Path | None = None, now: float | None = None) -> dict:
    tmp = tmp or Path(tempfile.gettempdir())
    now = time.time() if now is None else now
    collected = []
    errors = []
    for sdir in sorted(tmp.glob("oc-ctl-*")):
        if sdir.is_symlink() or not sdir.is_dir():
            continue
        name = sdir.name[len("oc-ctl-"):]
        try:
            reason = collect_session_garbage(sdir, now)
            if reason:
                collected.append({"session": name, "reason": reason})
        except Exception as e:
            errors.append({"session": name, "error": str(e)})
    return {"collected": collected, "errors": errors}


def wait_until_ready(proc: subprocess.Popen, endpoint: str, log_path: Path, args: argparse.Namespace) -> dict:
    deadline = time.monotonic() + args.wait_ready
    last_err: str | None = None
    status_resp: dict | None = None
    while time.monotonic() < deadline:
        rc = proc.poll()
        if rc is not None:
            tail = log_path.read_text(encoding="utf-8", errors="replace")[-2000:]
            raise RuntimeError(f"Engine exited early (rc={rc}) before control socket became ready.\n{tail}")
        try:
            status = send_command(endpoint, {"cmd": "status"}, timeout=2.0)
            if status.get("ok"):
                status_resp = status
                if args.scenario:
                    if args.no_wait_game or status.get("is_running"):
                        return status
                elif args.startup:
                    if status.get("state") == "Startup":
                        return status
                else:
                    return status
        except OSError as e:
            last_err = str(e)
        time.sleep(0.05)
    detail = last_err or (json.dumps(status_resp) if status_resp else "no response")
    raise TimeoutError(f"Timed out waiting for control socket {endpoint} ({detail})")


def cmd_start(args: argparse.Namespace) -> int:
    if args.idle_timeout < 0:
        raise ValueError("--idle-timeout must be >= 0")
    sdir = session_dir_for(args.session)
    meta_path = sdir / "session.json"
    if meta_path.is_file():
        old = json.loads(meta_path.read_text(encoding="utf-8"))
        if process_matches(old):
            if args.replace:
                _terminate_session(sdir, old, keep_dir=False)
            else:
                raise RuntimeError(
                    f"Session '{args.session}' is already running (pid={old['pid']}, mode={old.get('mode')}). "
                    f"Stop it first with: oc_ctl.py --session {args.session} stop (or pass --replace)"
                )
        else:
            _terminate_session(sdir, old, keep_dir=False)

    sdir.mkdir(parents=True, exist_ok=True)
    build_dir = args.build.resolve()
    engine_mode = "headless" if args.mode == "headless" else "gui"
    engine = args.engine.resolve() if args.engine else find_engine(engine_mode, build_dir)
    if not engine.is_file():
        raise FileNotFoundError(f"Engine binary not found: {engine}")

    userdata = sdir / "userdata"
    userdata.mkdir(parents=True, exist_ok=True)
    sys_dst = userdata / "System.ocg"
    sys_src = REPO / "planet" / "System.ocg"
    if sys_src.exists() and not sys_dst.exists():
        try:
            sys_dst.symlink_to(sys_src, target_is_directory=True)
        except OSError:
            shutil.copytree(sys_src, sys_dst)

    w, h = 1280, 720
    if args.size:
        m = re.fullmatch(r"(\d+)x(\d+)", args.size)
        if not m:
            raise ValueError(f"--size expects WxH, got {args.size!r}")
        w, h = int(m.group(1)), int(m.group(2))

    player_path: Path | None = None
    if args.player:
        src_p = args.player.resolve()
        dst_p = userdata / src_p.name
        if not dst_p.exists():
            (shutil.copytree if src_p.is_dir() else shutil.copy2)(src_p, dst_p)
        player_path = dst_p
    elif not args.no_player:
        player_path = make_dummy_player(userdata)

    ud_str = str(userdata).replace("\\", "\\\\") + "/"
    participants = player_path.name if (player_path and args.startup) else ""
    vsync = 0 if args.mode == "hidden" else 1
    max_fps = 60 if args.mode == "hidden" else 0
    config = sdir / "config.txt"
    config.write_text(
        f'[General]\nUserDataPath="{ud_str}"\nParticipants="{participants}"\nLanguageEx="US"\nFirstStart=0\n'
        f"[Graphics]\nWindowed=1\nWindowX={w}\nWindowY={h}\nResX={w}\nResY={h}\nShowStartupMessages=0\nVSync={vsync}\nMaxFPS={max_fps}\n"
        f"[Sound]\nSound=0\nMusic=0\nFEMusic=0\nMenuMusic=0\nMenuSound=0\n",
        encoding="utf-8",
    )

    if args.socket:
        endpoint = args.socket
    else:
        endpoint = str((sdir / "ctl.sock").resolve())

    cmd = [
        str(engine),
        "--nonetwork",
        f"--config={config}",
        "--language=US",
        f"--data={REPO / 'planet'}",
        f"--control-socket={endpoint}",
    ]
    if args.mode in ("hidden", "visible"):
        cmd.append("--fullscreen")
        if args.mode == "hidden":
            cmd.append("--hidden-window")

    if args.unthrottled:
        cmd.append("--unthrottled")
    if args.paused:
        cmd.append("--start-paused")
    if args.seed is not None:
        cmd.append(f"--seed={args.seed}")
    if args.startup:
        cmd.append(f"--startup={args.startup}")
    if args.scenario:
        cmd.append(str(Path(args.scenario).resolve()))
    if player_path and args.scenario:
        cmd.append(str(player_path))

    env = os.environ.copy()
    planet_dir = REPO / "planet"
    if "OC_SYSTEM_DATA_PATH" not in env and (planet_dir / "System.ocg").exists():
        env["OC_SYSTEM_DATA_PATH"] = str(planet_dir)

    log_path = sdir / "engine.log"
    popen_kwargs: dict = {
        "cwd": str(REPO),
        "env": env,
        "start_new_session": True,
    }
    try:
        with log_path.open("w", encoding="utf-8") as log_file:
            proc = subprocess.Popen(
                cmd,
                stdout=log_file,
                stderr=subprocess.STDOUT,
                **popen_kwargs,
            )
            DETACHED_PROCESSES[proc.pid] = proc
    except Exception:
        shutil.rmtree(sdir, ignore_errors=True)
        raise

    now = time.time()
    meta = {
        "session": args.session,
        "pid": proc.pid,
        "process_group": proc.pid,
        "mode": args.mode,
        "socket": endpoint,
        "log": str(log_path),
        "userdata": str(userdata),
        "scenario": str(Path(args.scenario).resolve()) if args.scenario else "",
        "cmd": cmd,
        "started_at": now,
        "last_used": now,
        "idle_timeout": args.idle_timeout,
    }
    try:
        identity = process_identity(proc.pid)
        if identity is None:
            raise RuntimeError(f"Could not identify engine process {proc.pid}")
        meta["process"] = identity
        write_session_meta(sdir, meta)
        ensure_reaper(sdir, meta)
        status_resp = wait_until_ready(proc, endpoint, log_path, args)
    except Exception as start_error:
        try:
            _terminate_session(sdir, meta)
        except Exception as cleanup_error:
            raise RuntimeError(f"{start_error}; cleanup failed: {cleanup_error}") from start_error
        raise

    out = {
        "ok": True,
        "session": args.session,
        "pid": proc.pid,
        "mode": args.mode,
        "socket": endpoint,
        "log": str(log_path),
        "idle_timeout": args.idle_timeout,
        "status": status_resp,
    }
    print(json.dumps(out, indent=2))
    return 0


def cmd_reap(args: argparse.Namespace) -> int:
    sdir = args.session_dir.resolve()
    while True:
        try:
            meta = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
        except FileNotFoundError:
            return 0
        if not pid_alive(meta.get("pid", -1)):
            return 0
        if meta.get("process") and not process_matches(meta):
            return 0
        now = time.time()
        if meta.get("process") and session_expired(meta, now):
            latest = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
            if session_expired(latest, now):
                _terminate_session(sdir, latest)
                return 0
        try:
            idle_timeout = float(meta.get("idle_timeout", DEFAULT_IDLE_TIMEOUT))
        except (TypeError, ValueError):
            idle_timeout = DEFAULT_IDLE_TIMEOUT
        interval = min(30.0, max(0.1, idle_timeout / 4)) if idle_timeout > 0 else 5.0
        time.sleep(interval)


def cmd_stop(args: argparse.Namespace) -> int:
    sdir = session_dir_for(args.session)
    meta_path = sdir / "session.json"
    if not meta_path.is_file():
        print(json.dumps({"ok": True, "session": args.session, "already_stopped": True}, indent=2))
        return 0
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    pid, quit_resp = _terminate_session(sdir, meta, keep_dir=args.keep_dir)
    print(json.dumps({"ok": True, "session": args.session, "pid": pid, "quit": quit_resp}, indent=2))
    return 0


def cmd_list(_args: argparse.Namespace) -> int:
    tmp = Path(tempfile.gettempdir())
    sessions = []
    for d in sorted(tmp.glob("oc-ctl-*")):
        meta_path = d / "session.json"
        if not meta_path.is_file():
            continue
        try:
            meta = json.loads(meta_path.read_text(encoding="utf-8"))
        except Exception:
            continue
        pid = meta.get("pid", -1)
        sessions.append({
            "session": meta.get("session", d.name[len("oc-ctl-"):]),
            "pid": pid,
            "alive": process_matches(meta),
            "mode": meta.get("mode", ""),
            "scenario": meta.get("scenario", ""),
            "idle_timeout": meta.get("idle_timeout", DEFAULT_IDLE_TIMEOUT),
            "last_used": meta.get("last_used", meta.get("started_at")),
            "dir": str(d),
        })
    print(json.dumps({"ok": True, "sessions": sessions}, indent=2))
    return 0


def cmd_logs(args: argparse.Namespace) -> int:
    _, meta = load_session(args.session, require_alive=False)
    sources = []
    if args.source in ("all", "engine"):
        sources.append(Path(meta["log"]))
    if args.source in ("all", "openclonk"):
        sources.append(Path(meta["userdata"]) / "OpenClonk.log")
    err_re = re.compile(r"(?:FATAL )?ERROR:|WARNING:|Assertion.*failed", re.I)
    lines: list[str] = []
    for p in sources:
        if p.is_file():
            content = p.read_text(encoding="utf-8", errors="replace").splitlines()
            if args.errors:
                content = [ln for ln in content if err_re.search(ln)]
            if args.tail > 0:
                content = content[-args.tail :]
            lines.append(f"=== {p} ===")
            lines.extend(content)
    print("\n".join(lines))
    return 0


def cmd_rpc(args: argparse.Namespace, payload: dict) -> int:
    _, meta = load_session(args.session)
    resp = send_command(meta["socket"], payload, timeout=args.timeout)
    print(json.dumps(resp, indent=2))
    return 0 if resp.get("ok") else 1


def cmd_touch(args: argparse.Namespace) -> int:
    paths = [[tuple(int(v) for v in point.split(",")) for point in finger.split(";")] for finger in args.finger]
    _, meta = load_session(args.session)

    # Send without waiting for replies: like real events, these queue up during a slow frame, and their
    # time stamps tell when they were meant.
    sock = _connect_socket(meta["socket"], args.timeout)
    sent = 0

    def send(phase: str, progress: float) -> None:
        nonlocal sent
        for number, path in enumerate(paths, args.first):
            at = progress * (len(path) - 1)
            index = min(int(at), max(len(path) - 2, 0))
            (x0, y0), (x1, y1) = path[index], path[min(index + 1, len(path) - 1)]
            part = at - index
            command = {
                "cmd": "touch", "phase": phase, "finger": number, "time": int(time.monotonic() * 1000) % 1_000_000_000,
                "x": round(x0 + (x1 - x0) * part), "y": round(y0 + (y1 - y0) * part)}
            sock.sendall((json.dumps(command, separators=(",", ":")) + "\n").encode("utf-8"))
            sent += 1

    try:
        if not args.lift:
            send("down", 0)
            start = time.monotonic()
            while (elapsed := (time.monotonic() - start) * 1000) < args.ms:
                if any(len(path) > 1 for path in paths):
                    send("move", elapsed / args.ms)
                time.sleep(0.008)
            if any(len(path) > 1 for path in paths):
                send("move", 1)
            time.sleep(args.hold / 1000)
        if not args.no_lift:
            send("up", 1)
        with sock.makefile("r", encoding="utf-8") as replies:
            for _ in range(sent):
                reply = json.loads(replies.readline() or '{"ok": false, "error": "Engine closed the control socket"}')
                if not reply.get("ok"):
                    raise RuntimeError(reply.get("error", "touch failed"))
    finally:
        sock.close()
    print(json.dumps({"ok": True}))
    return 0


def main() -> int:
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--session", default=argparse.SUPPRESS, help="Session name or directory (default: default)")
    common.add_argument("--timeout", type=float, default=argparse.SUPPRESS, help="RPC timeout in seconds (default: 30)")

    p = argparse.ArgumentParser(description="Control a persistent OpenClonk debug session")
    p.add_argument("--session", default="default", help="Session name or directory (default: default)")
    p.add_argument("--timeout", type=float, default=30.0, help="RPC timeout in seconds (default: 30)")
    sub = p.add_subparsers(dest="subcmd", required=True)

    sp = sub.add_parser("start", parents=[common], help="Launch a persistent OpenClonk session")
    sp.add_argument("scenario", nargs="?", help="Optional scenario (.ocs) to open")
    sp.add_argument("--mode", choices=["hidden", "visible", "headless"], default="hidden")
    sp.add_argument("--build", type=Path, default=REPO / "build")
    sp.add_argument("--engine", type=Path, help="Explicit engine binary path")
    sp.add_argument("--size", default="1280x720", help="Window WxH (default: 1280x720)")
    sp.add_argument("--seed", type=int)
    sp.add_argument("--unthrottled", action="store_true")
    sp.add_argument("--paused", action="store_true", help="Start simulation paused at frame 0")
    sp.add_argument("--replace", action="store_true", help="Stop any existing session with the same name first")
    sp.add_argument("--startup", help="Jump directly to a startup screen (e.g. options, scen)")
    sp.add_argument("--player", type=Path)
    sp.add_argument("--no-player", action="store_true")
    sp.add_argument("--socket", help="Explicit --control-socket endpoint (unix path or tcp:host:port)")
    sp.add_argument("--wait-ready", type=float, default=15.0)
    sp.add_argument("--no-wait-game", action="store_true", help="Do not wait for scenario is_running=true")
    sp.add_argument(
        "--idle-timeout",
        type=float,
        default=DEFAULT_IDLE_TIMEOUT,
        metavar="SECONDS",
        help="Clean up after this many seconds without a command; 0 keeps a live session indefinitely (default: 3600)",
    )

    st_stop = sub.add_parser("stop", parents=[common], help="Quit and clean up the session (idempotent)")
    st_stop.add_argument("--keep-dir", action="store_true", help="Keep session temp dir and logs")

    sub.add_parser("list", parents=[common], help="Collect stale sessions and list active oc_ctl sessions")
    sub.add_parser("gc", help="Collect stale sessions and report what was removed")
    sub.add_parser("ping", parents=[common], help="Ping the control socket")
    sub.add_parser("status", parents=[common], help="Query live engine state")
    sub.add_parser("pause", parents=[common], help="Pause simulation")
    sub.add_parser("resume", parents=[common], help="Resume simulation")

    st_step = sub.add_parser("step", parents=[common], help="Advance N simulation frames and re-pause")
    st_step.add_argument("frames", nargs="?", type=int, default=1)

    st_eval = sub.add_parser("eval", parents=[common], help="Evaluate C4Script expression or statements")
    st_eval.add_argument("code")
    st_eval.add_argument("--obj", type=int, help="Target object number")

    st_con = sub.add_parser("console", parents=[common], help="Execute a console/chat command (e.g. /reload)")
    st_con.add_argument("text")

    st_rel = sub.add_parser("reload", parents=[common], help="Hot-reload a definition, file, particle, or the current scenario")
    st_rel.add_argument("target", nargs="?", default="", help="Def ID (e.g. Clonk), file path, particle name, or optional scenario path (for --kind scenario)")
    st_rel.add_argument("--kind", choices=["def", "file", "particle", "scenario"], default="def")
    st_rel.add_argument("--paused", action="store_true", help="(scenario) Pause at frame 0 after reload")
    st_rel.add_argument("--running", action="store_true", help="(scenario) Run immediately after reload")

    st_scr = sub.add_parser("screen", parents=[common], help="Capture current screen/viewport PNG")
    st_scr.add_argument("path", type=Path)

    st_wld = sub.add_parser("world", parents=[common], help="Capture full world PNG (hidden/visible mode)")
    st_wld.add_argument("path", type=Path)
    st_wld.add_argument("--zoom", type=float, default=1.0)

    st_clk = sub.add_parser("click", parents=[common], help="Click by pixel coords (x y) or visible widget/tab/script-GUI --label")
    st_clk.add_argument("x", nargs="?", type=int)
    st_clk.add_argument("y", nargs="?", type=int)
    st_clk.add_argument("--label", help="Click visible C4GUI or in-game script GUI element matching label/symbol/tooltip")
    st_clk.add_argument("--index", type=int, default=0, help="0-based match index when multiple elements match --label")
    st_clk.add_argument("--player", type=int, help="Optional player number for script GUI matching")
    st_clk.add_argument("--button", choices=["left", "right"], default="left")

    st_tch = sub.add_parser("touch", parents=[common], help="Touch the screen in real time: tap, hold or swipe with one or more fingers")
    st_tch.add_argument("finger", nargs="+", help="Path of one finger: x,y[;x,y...]. All fingers move at the same time.")
    st_tch.add_argument("--ms", type=int, default=80, help="Duration of the movement in milliseconds")
    st_tch.add_argument("--hold", type=int, default=0, help="Rest at the last position for this many milliseconds")
    st_tch.add_argument("--no-lift", action="store_true", help="Leave the fingers down, e.g. for a screenshot; lift them with --lift")
    st_tch.add_argument("--lift", action="store_true", help="Only lift fingers left down at these positions")
    st_tch.add_argument("--first", type=int, default=0, help="Number of the first finger")

    st_gui = sub.add_parser("gui", parents=[common], help="Inspect visible C4GUI dialogs and in-game C4ScriptGuiWindow elements")
    st_gui.add_argument("--player", type=int, help="Optional player number for script GUI inspection")

    st_obj = sub.add_parser("objects", parents=[common], help="Query live game objects as structured JSON")
    st_obj.add_argument("--num", type=int, help="Inspect a single object by object number")
    st_obj.add_argument("--id", help="Filter by definition ID (e.g. Clonk)")
    st_obj.add_argument("--owner", type=int, help="Filter by owner player index")
    st_obj.add_argument("--category", type=int, help="Filter by category bitmask")
    st_obj.add_argument("--alive", action="store_true", help="Only return alive objects")
    st_obj.add_argument("--limit", type=int, default=50, help="Max objects to return (default: 50)")

    sub.add_parser("selection", parents=[common], help="Inspect current selection, cursor position, and viewports")

    st_ctx = sub.add_parser("context", parents=[common], help="One-call snapshot: status, landscape, selection, viewports, living objects")
    st_ctx.add_argument("--limit", type=int, default=20, help="Max living objects to return (default: 20)")

    st_defs = sub.add_parser("defs", parents=[common], help="List loaded placeable object definitions (IDs, names, sizes)")
    st_defs.add_argument("filter", nargs="?", default="", help="Optional case-insensitive substring filter")
    st_defs.add_argument("--category", type=parse_category, help="Filter by category name (living, structure, vehicle, object, rule, ...) or bitmask")
    st_defs.add_argument("--all", action="store_true", help="Include 0x0 library/rule/AI definitions")
    st_defs.add_argument("--limit", type=int, default=50, help="Max definitions to return (default: 50)")

    st_mats = sub.add_parser("materials", parents=[common], help="List loaded landscape materials")
    st_mats.add_argument("filter", nargs="?", default="", help="Optional case-insensitive substring filter")
    st_mats.add_argument("--solid", action="store_true", help="Only return solid materials")

    st_batch = sub.add_parser(
        "batch",
        parents=[common],
        help="Send a JSON array of commands strictly sequentially over one socket (--timeout applies per command; 'step' completes before the next item; run 'stop' or 'gc' after a 'quit' to clean up the session dir)",
    )
    st_batch.add_argument("json_str", help="JSON array of command objects, or '-' to read from stdin")
    st_batch.add_argument("--continue-on-error", action="store_true", help="Keep running remaining commands after an error")

    st_save = sub.add_parser("save", parents=[common], help="Save current scenario (collaborative mode)")
    st_save.add_argument("path", nargs="?", type=Path, help="Optional destination path (default: current scenario)")
    st_save.add_argument("--export-packed", action="store_true", help="Export as packed .ocs archive")

    st_key = sub.add_parser("key", parents=[common], help="Send a key event (tap, down, or up) by OpenClonk key name")
    st_key.add_argument("name")
    st_key.add_argument("--state", choices=["tap", "down", "up"], default="tap", help="Key event state (default: tap; use down/up to hold across steps)")

    st_type = sub.add_parser("type", parents=[common], help="Type text into the focused C4GUI::Edit text box (CharIn)")
    st_type.add_argument("text")

    st_cam = sub.add_parser("camera", parents=[common], help="Position and/or zoom the active viewport immediately (works while paused)")
    st_cam.add_argument("--x", type=float, help="World center X coordinate")
    st_cam.add_argument("--y", type=float, help="World center Y coordinate")
    st_cam.add_argument("--obj", type=int, help="Center viewport on object number")
    st_cam.add_argument("--zoom", type=float, help="Viewport zoom factor")
    st_cam.add_argument("--follow", action="store_true", help="Re-enable player camera lock")
    st_cam.add_argument("--player", type=int, help="Target player viewport (default: first viewport)")

    st_rsz = sub.add_parser("resize", parents=[common], help="Resize window to WxH")
    st_rsz.add_argument("size", help="WxH")
    st_rsz.add_argument("--scale", type=float, help="Display scale to pretend, e.g. 2.6 (needs OPENCLONK_TOUCH=1)")
    st_rsz.add_argument("--safe-area", help="Insets left,top,right,bottom in points to pretend, e.g. 62,0,62,21")

    st_raw = sub.add_parser("raw", parents=[common], help="Send a raw JSON object command")
    st_raw.add_argument("json_str")

    st_log = sub.add_parser("logs", parents=[common], help="Show session engine and OpenClonk logs")
    st_log.add_argument("--tail", type=int, default=80)
    st_log.add_argument("--source", choices=["all", "openclonk", "engine"], default="all")
    st_log.add_argument("--errors", action="store_true", help="Filter to ERROR/WARNING lines only")

    st_reap = sub.add_parser("_reap")
    st_reap.add_argument("--session-dir", type=Path, required=True)

    args = p.parse_args()
    try:
        if args.subcmd in ("start", "list", "gc"):
            garbage = collect_garbage()
            if args.subcmd == "gc":
                print(json.dumps({"ok": not garbage["errors"], **garbage}, indent=2))
                return 0 if not garbage["errors"] else 1
        if args.subcmd == "_reap":
            return cmd_reap(args)
        if args.subcmd == "start":
            return cmd_start(args)
        if args.subcmd == "stop":
            return cmd_stop(args)
        if args.subcmd == "list":
            return cmd_list(args)
        if args.subcmd == "logs":
            return cmd_logs(args)
        if args.subcmd == "ping":
            return cmd_rpc(args, {"cmd": "ping"})
        if args.subcmd == "status":
            return cmd_rpc(args, {"cmd": "status"})
        if args.subcmd == "pause":
            return cmd_rpc(args, {"cmd": "pause"})
        if args.subcmd == "resume":
            return cmd_rpc(args, {"cmd": "resume"})
        if args.subcmd == "step":
            return cmd_rpc(args, {"cmd": "step", "frames": args.frames})
        if args.subcmd == "eval":
            payload: dict = {"cmd": "eval", "code": args.code}
            if args.obj is not None:
                payload["obj"] = args.obj
            return cmd_rpc(args, payload)
        if args.subcmd == "console":
            return cmd_rpc(args, {"cmd": "console", "text": args.text})
        if args.subcmd == "reload":
            target = args.target
            if args.kind == "scenario":
                if target and Path(target).exists():
                    target = str(Path(target).resolve())
            else:
                if args.paused or args.running:
                    raise ValueError("--paused/--running are only valid with --kind scenario")
                if not target:
                    raise ValueError(f"reload --kind {args.kind} requires a target")
                if args.kind == "file" and Path(target).exists():
                    target = str(Path(target).resolve())
            payload = {"cmd": "reload", "kind": args.kind, "target": target}
            if args.kind == "scenario":
                if args.paused and args.running:
                    raise ValueError("cannot pass both --paused and --running")
                if args.paused:
                    payload["paused"] = True
                elif args.running:
                    payload["paused"] = False
            return cmd_rpc(args, payload)
        if args.subcmd == "screen":
            dst = args.path.resolve()
            dst.parent.mkdir(parents=True, exist_ok=True)
            return cmd_rpc(args, {"cmd": "screen", "path": str(dst)})
        if args.subcmd == "world":
            dst = args.path.resolve()
            dst.parent.mkdir(parents=True, exist_ok=True)
            return cmd_rpc(args, {"cmd": "world", "path": str(dst), "zoom": args.zoom})
        if args.subcmd == "click":
            if args.label:
                if args.index < 0:
                    raise ValueError("--index must be >= 0")
                payload = {"cmd": "click", "label": args.label}
                if args.index:
                    payload["index"] = args.index
                if args.player is not None:
                    payload["player"] = args.player
                return cmd_rpc(args, payload)
            if args.x is None or args.y is None:
                raise ValueError("click requires either x y coordinates or --label <text>")
            return cmd_rpc(args, {"cmd": "click", "x": args.x, "y": args.y, "button": args.button})
        if args.subcmd == "touch":
            return cmd_touch(args)
        if args.subcmd == "gui":
            payload = {"cmd": "gui"}
            if args.player is not None:
                payload["player"] = args.player
            return cmd_rpc(args, payload)
        if args.subcmd == "objects":
            payload = {"cmd": "objects", "limit": args.limit}
            if args.num is not None:
                payload["num"] = args.num
            if args.id:
                payload["id"] = args.id
            if args.owner is not None:
                payload["owner"] = args.owner
            if args.category is not None:
                payload["category"] = args.category
            if args.alive:
                payload["alive_only"] = True
            return cmd_rpc(args, payload)
        if args.subcmd == "selection":
            return cmd_rpc(args, {"cmd": "selection"})
        if args.subcmd == "context":
            return cmd_rpc(args, {"cmd": "context", "limit": args.limit})
        if args.subcmd == "defs":
            payload = {"cmd": "defs", "limit": args.limit}
            if args.filter:
                payload["filter"] = args.filter
            if args.category is not None:
                payload["category"] = args.category
            if args.all:
                payload["all"] = True
            return cmd_rpc(args, payload)
        if args.subcmd == "materials":
            payload = {"cmd": "materials"}
            if args.filter:
                payload["filter"] = args.filter
            if args.solid:
                payload["solid_only"] = True
            return cmd_rpc(args, payload)
        if args.subcmd == "batch":
            raw_text = sys.stdin.read() if args.json_str == "-" else args.json_str
            payloads = json.loads(raw_text)
            if not isinstance(payloads, list) or not all(
                isinstance(x, dict) and isinstance(x.get("cmd"), str) and x["cmd"]
                for x in payloads
            ):
                raise ValueError("batch expects a JSON array of objects, each with a non-empty 'cmd' string")
            for item in payloads:
                cmd_name = item["cmd"]
                if cmd_name in ("screen", "world") and isinstance(item.get("path"), str):
                    dst = Path(item["path"]).resolve()
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    item["path"] = str(dst)
                elif cmd_name == "save" and isinstance(item.get("path"), str) and item["path"]:
                    item["path"] = str(Path(item["path"]).resolve())
                elif cmd_name == "reload" and item.get("kind") in ("file", "scenario") and isinstance(item.get("target"), str) and item["target"]:
                    p_target = Path(item["target"])
                    if p_target.exists():
                        item["target"] = str(p_target.resolve())
            _, meta = load_session(args.session)
            results = send_batch(
                meta["socket"],
                payloads,
                timeout=args.timeout,
                continue_on_error=args.continue_on_error,
            )
            skipped = len(payloads) - len(results)
            all_ok = skipped == 0 and all(r.get("ok", False) for r in results)
            out: dict = {"ok": all_ok, "results": results}
            if skipped > 0:
                out["skipped"] = skipped
            print(json.dumps(out, indent=2))
            return 0 if all_ok else 1
        if args.subcmd == "save":
            payload = {"cmd": "save", "export_packed": bool(args.export_packed)}
            if args.path:
                payload["path"] = str(args.path.resolve())
            return cmd_rpc(args, payload)
        if args.subcmd == "key":
            return cmd_rpc(args, {"cmd": "key", "name": args.name, "state": args.state})
        if args.subcmd == "type":
            return cmd_rpc(args, {"cmd": "type", "text": args.text})
        if args.subcmd == "camera":
            payload = {"cmd": "camera"}
            if args.x is not None:
                payload["x"] = args.x
            if args.y is not None:
                payload["y"] = args.y
            if args.obj is not None:
                payload["obj"] = args.obj
            if args.zoom is not None:
                payload["zoom"] = args.zoom
            if args.follow:
                payload["follow"] = True
            if args.player is not None:
                payload["player"] = args.player
            return cmd_rpc(args, payload)
        if args.subcmd == "resize":
            m = re.fullmatch(r"(\d+)x(\d+)", args.size)
            if not m:
                raise ValueError(f"resize expects WxH, got {args.size!r}")
            payload = {"cmd": "resize", "width": int(m.group(1)), "height": int(m.group(2))}
            if args.scale:
                payload["scale"] = round(args.scale * 100)
            if args.safe_area:
                payload["safe_area"] = args.safe_area
            return cmd_rpc(args, payload)
        if args.subcmd == "raw":
            return cmd_rpc(args, json.loads(args.json_str))
    except Exception as e:
        print(json.dumps({"ok": False, "error": str(e)}), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
