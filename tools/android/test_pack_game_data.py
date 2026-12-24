import gzip
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import pack_game_data


def encode_directory(tree):
    header = struct.pack("<28siii164x", b"RedWolf Design GrpFolder", 1, 2, len(tree))
    scrambled = bytearray(value ^ 0xED for value in header)
    scrambled[::3], scrambled[2::3] = scrambled[2::3], scrambled[::3]
    directory = bytearray()
    payload = bytearray()
    for name, item in tree.items():
        child = isinstance(item, dict)
        data = encode_directory(item) if child else item
        directory += struct.pack("<260siiii40x", name.encode("ascii"), 0, child, len(data), len(payload))
        payload += data
    return scrambled + directory + payload


def write_pack(file, tree):
    file.write_bytes(b"\x1e\x8c" + gzip.compress(encode_directory(tree), mtime=0)[2:])


class PackGameDataTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)

    def test_validates_case_and_child_group_entries(self):
        pack = self.root / "Example.ocf"
        write_pack(pack, {"Scenario.ocs": {"Scenario.txt": b"[Head]"}})
        size, digest = pack_game_data.check_pack(pack, ["Scenario.ocs/Scenario.txt"])
        self.assertEqual(size, pack.stat().st_size)
        self.assertRegex(digest, "^[a-f0-9]{64}$")
        with self.assertRaisesRegex(ValueError, "Missing required file"):
            pack_game_data.check_pack(pack, ["Scenario.ocs/scenario.txt"])
        with self.assertRaisesRegex(ValueError, "Missing required child"):
            pack_game_data.check_pack(pack, ["Missing.ocs/Scenario.txt"])
        pack.write_bytes(pack.read_bytes()[:-4])
        with self.assertRaisesRegex(ValueError, "Truncated"):
            pack_game_data.check_pack(pack, [])

    @patch("pack_game_data.subprocess.run")
    def test_zero_exit_does_not_hide_a_failed_pack(self, run):
        source = self.root / "System.ocg"
        source.mkdir()
        run.return_value = subprocess.CompletedProcess([], 0, "", "Pack failed")
        with self.assertRaisesRegex(ValueError, "(?s)did not produce a valid System.ocg.*Pack failed"):
            pack_game_data.pack_group(self.root / "c4group", source, self.root / "out", self.root, [])


if __name__ == "__main__":
    unittest.main()
