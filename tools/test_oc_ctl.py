import argparse
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

import oc_ctl


class OcCtlTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)

    def spawn_process(self):
        proc = subprocess.Popen(
            [sys.executable, "-c", "import time; time.sleep(60)"],
            start_new_session=True,
        )
        self.addCleanup(self.kill_process, proc)
        return proc

    def kill_process(self, proc):
        if proc.poll() is None:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        proc.wait()
        if proc.stdout:
            proc.stdout.close()
        if proc.stderr:
            proc.stderr.close()

    def write_meta(self, name, proc, last_used=None, idle_timeout=3600):
        sdir = self.root / f"oc-ctl-{name}"
        sdir.mkdir()
        now = time.time()
        identity = oc_ctl.process_identity(proc.pid)
        self.assertIsNotNone(identity)
        meta = {
            "session": name,
            "pid": proc.pid,
            "process_group": proc.pid,
            "process": identity,
            "socket": str(sdir / "ctl.sock"),
            "started_at": now,
            "last_used": now if last_used is None else last_used,
            "idle_timeout": idle_timeout,
        }
        oc_ctl.write_session_meta(sdir, meta)
        return sdir, meta

    def test_gc_removes_exited_session_and_preserves_active_session(self):
        dead = self.spawn_process()
        dead_dir, _ = self.write_meta("dead", dead)
        dead.kill()
        dead.wait()
        active = self.spawn_process()
        active_dir, active_meta = self.write_meta("active", active)

        with patch.object(oc_ctl, "ensure_reaper") as ensure:
            result = oc_ctl.collect_garbage(self.root)

        self.assertEqual(result["errors"], [])
        self.assertEqual(result["collected"], [{"session": "dead", "reason": "exited"}])
        self.assertFalse(dead_dir.exists())
        self.assertTrue(active_dir.exists())
        ensure.assert_called_once_with(active_dir, active_meta)

    def test_gc_terminates_idle_session(self):
        proc = self.spawn_process()
        sdir, _ = self.write_meta("idle", proc, last_used=time.time() - 10, idle_timeout=1)

        result = oc_ctl.collect_garbage(self.root)

        self.assertEqual(result["collected"], [{"session": "idle", "reason": "idle"}])
        self.assertFalse(sdir.exists())
        self.assertIsNotNone(proc.wait(timeout=2))

    def test_gc_does_not_kill_reused_pid(self):
        proc = self.spawn_process()
        sdir, meta = self.write_meta("reused", proc, last_used=time.time() - 10, idle_timeout=1)
        meta["process"]["started"] = "different"
        oc_ctl.write_session_meta(sdir, meta)

        result = oc_ctl.collect_garbage(self.root)

        self.assertEqual(result["collected"], [{"session": "reused", "reason": "stale"}])
        self.assertFalse(sdir.exists())
        self.assertIsNone(proc.poll())

    def test_zero_idle_timeout_preserves_live_session(self):
        proc = self.spawn_process()
        sdir, _ = self.write_meta("persistent", proc, last_used=time.time() - 10000, idle_timeout=0)

        with patch.object(oc_ctl, "ensure_reaper"):
            result = oc_ctl.collect_garbage(self.root)

        self.assertEqual(result["collected"], [])
        self.assertTrue(sdir.exists())
        self.assertIsNone(proc.poll())

    def test_invalid_dirs_are_removed_only_after_grace(self):
        old = self.root / "oc-ctl-old"
        old.mkdir()
        (old / "engine.log").write_text("old", encoding="utf-8")
        expired = time.time() - oc_ctl.INVALID_SESSION_GRACE - 1
        os.utime(old, (expired, expired))
        fresh = self.root / "oc-ctl-fresh"
        fresh.mkdir()

        result = oc_ctl.collect_garbage(self.root)

        self.assertEqual(result["collected"], [{"session": "old", "reason": "invalid"}])
        self.assertFalse(old.exists())
        self.assertTrue(fresh.exists())

    def test_load_session_renews_lease(self):
        proc = self.spawn_process()
        sdir, meta = self.write_meta("lease", proc, last_used=time.time() - 100)

        with patch.object(oc_ctl.tempfile, "gettempdir", return_value=str(self.root)), patch.object(oc_ctl, "ensure_reaper"):
            loaded_dir, loaded = oc_ctl.load_session("lease")

        self.assertEqual(loaded_dir, sdir)
        self.assertGreater(loaded["last_used"], meta["last_used"])
        self.assertEqual(json.loads((sdir / "session.json").read_text(encoding="utf-8"))["last_used"], loaded["last_used"])

    def test_concurrent_commands_start_only_one_reaper(self):
        proc = self.spawn_process()
        sdir, _ = self.write_meta("concurrent", proc)
        barrier = threading.Barrier(3)
        results = []
        errors = []

        def ensure():
            try:
                local = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
                barrier.wait()
                results.append(oc_ctl.ensure_reaper(sdir, local))
            except Exception as error:
                errors.append(error)

        threads = [threading.Thread(target=ensure) for _ in range(2)]
        for thread in threads:
            thread.start()
        barrier.wait()
        for thread in threads:
            thread.join(timeout=10)

        try:
            self.assertEqual(errors, [])
            self.assertEqual(len(results), 2)
            self.assertEqual(sum(pid is not None for pid in results), 1)
            final = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
            self.assertIn(final["reaper_pid"], results)
            self.assertTrue(oc_ctl.process_matches(final, "reaper_process"))
        finally:
            for pid in results:
                if pid is not None:
                    try:
                        os.kill(pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    oc_ctl._reap_child(pid)
            if sdir.exists():
                final = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
                oc_ctl._terminate_session(sdir, final)

    def test_start_timeout_cleans_engine_reaper_and_directory(self):
        pid_file = self.root / "engine.pid"
        engine = self.root / "fake-engine"
        engine.write_text(
            f"#!{sys.executable}\n"
            "import os, time\n"
            f"open({str(pid_file)!r}, 'w').write(str(os.getpid()))\n"
            "time.sleep(60)\n",
            encoding="utf-8",
        )
        engine.chmod(0o755)
        sdir = self.root / "oc-ctl-startup"
        args = argparse.Namespace(
            session=str(sdir),
            build=self.root,
            engine=engine,
            mode="headless",
            size="1280x720",
            seed=None,
            unthrottled=False,
            paused=False,
            replace=False,
            startup=None,
            player=None,
            no_player=True,
            socket=None,
            wait_ready=0.15,
            no_wait_game=False,
            scenario=None,
            idle_timeout=60,
        )
        reaper_pids = []
        original_ensure = oc_ctl.ensure_reaper

        def record_reaper(session_dir, meta):
            pid = original_ensure(session_dir, meta)
            reaper_pids.append(pid)
            return pid

        with patch.object(oc_ctl, "ensure_reaper", side_effect=record_reaper):
            with self.assertRaises(TimeoutError):
                oc_ctl.cmd_start(args)

        engine_pid = int(pid_file.read_text(encoding="utf-8"))
        self.assertFalse(oc_ctl.pid_alive(engine_pid))
        self.assertFalse(sdir.exists())
        self.assertEqual(len(reaper_pids), 1)
        self.assertFalse(oc_ctl.pid_alive(reaper_pids[0]))

    def test_cli_start_status_stop(self):
        engine = self.root / "fake-control-engine"
        engine.write_text(
            f"#!{sys.executable}\n"
            "import json, os, socket, sys\n"
            "endpoint = next(arg.split('=', 1)[1] for arg in sys.argv if arg.startswith('--control-socket='))\n"
            "server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)\n"
            "server.bind(endpoint)\n"
            "server.listen()\n"
            "while True:\n"
            "    connection, _ = server.accept()\n"
            "    data = b''\n"
            "    while not data.endswith(b'\\n'):\n"
            "        data += connection.recv(4096)\n"
            "    request = json.loads(data)\n"
            "    response = {'ok': True, 'state': 'Startup'}\n"
            "    connection.sendall(json.dumps(response).encode() + b'\\n')\n"
            "    connection.close()\n"
            "    if request.get('cmd') == 'quit':\n"
            "        break\n"
            "server.close()\n"
            "os.unlink(endpoint)\n",
            encoding="utf-8",
        )
        engine.chmod(0o755)
        sdir = self.root / "oc-ctl-cli"
        env = os.environ.copy()
        env["TMPDIR"] = str(self.root)
        command = [sys.executable, str(Path(oc_ctl.__file__).resolve()), "--session", str(sdir)]

        def cleanup():
            meta_path = sdir / "session.json"
            if meta_path.is_file():
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
                oc_ctl._terminate_session(sdir, meta)

        self.addCleanup(cleanup)
        started = subprocess.run(
            [*command, "start", "--engine", str(engine), "--mode", "headless", "--no-player", "--idle-timeout", "60"],
            capture_output=True,
            text=True,
            env=env,
            timeout=10,
            check=False,
        )
        self.assertEqual(started.returncode, 0, started.stderr)
        meta = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
        self.assertTrue(oc_ctl.process_matches(meta))
        self.assertTrue(oc_ctl.process_matches(meta, "reaper_process"))

        status = subprocess.run(
            [*command, "status"],
            capture_output=True,
            text=True,
            env=env,
            timeout=10,
            check=False,
        )
        self.assertEqual(status.returncode, 0, status.stderr)
        renewed = json.loads((sdir / "session.json").read_text(encoding="utf-8"))
        self.assertGreaterEqual(renewed["last_used"], meta["last_used"])

        stopped = subprocess.run(
            [*command, "stop"],
            capture_output=True,
            text=True,
            env=env,
            timeout=10,
            check=False,
        )
        self.assertEqual(stopped.returncode, 0, stopped.stderr)
        self.assertFalse(sdir.exists())
        self.assertFalse(oc_ctl.pid_alive(meta["pid"]))
        self.assertFalse(oc_ctl.pid_alive(meta["reaper_pid"]))

    def test_reaper_cleans_abandoned_idle_session(self):
        proc = self.spawn_process()
        sdir, _ = self.write_meta("abandoned", proc, last_used=time.time() - 10, idle_timeout=0.1)
        reaper = subprocess.Popen(
            oc_ctl.reaper_command(sdir),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            start_new_session=True,
        )
        self.addCleanup(self.kill_process, reaper)

        reaper.wait(timeout=5)

        self.assertEqual(reaper.returncode, 0, reaper.stderr.read())
        self.assertFalse(sdir.exists())
        self.assertIsNotNone(proc.wait(timeout=2))

    def test_reaper_preserves_exited_session_for_logs_until_gc(self):
        proc = self.spawn_process()
        sdir, _ = self.write_meta("crash", proc)
        proc.kill()
        proc.wait()
        reaper = subprocess.Popen(
            oc_ctl.reaper_command(sdir),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            start_new_session=True,
        )
        self.addCleanup(self.kill_process, reaper)

        reaper.wait(timeout=5)

        self.assertEqual(reaper.returncode, 0, reaper.stderr.read())
        self.assertTrue((sdir / "session.json").is_file())
        result = oc_ctl.collect_garbage(self.root)
        self.assertEqual(result["collected"], [{"session": "crash", "reason": "exited"}])
        self.assertFalse(sdir.exists())


if __name__ == "__main__":
    unittest.main()
