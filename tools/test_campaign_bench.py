"""Offline checks for bench.py's solo input and checkpoint readers."""
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

import campaign_bench as campaign


class CampaignTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "sample"

    def test_stream(self):
        action = struct.pack("<iii", 6467, 1, 1) + bytes(36)
        idle = struct.pack("<iii", 6468, 0, 0)
        for version in (1, 2):
            header = struct.pack("<8sIII", f"HDET{version}".encode(), 32, 128, 1)
            if version == 2:
                header += bytes(4)
            self.path.write_bytes(header + action + idle)
            self.assertEqual(campaign.input_ticks(self.path), [6467, 6468])
            for bad in (b"", action[:-1], action + action, action + idle[:3], idle + action):
                self.path.write_bytes(header + bad)
                with self.assertRaises(ValueError):
                    campaign.input_ticks(self.path)

    def test_checkpoint(self):
        data = bytearray(20 * 1024 * 1024)
        struct.pack_into("<256s", data, 4, b"levels\\b40\\b40")
        struct.pack_into("<hhI", data, 0x124, 1, 2, 123)
        struct.pack_into("<I", data, 0x148, zlib.crc32(data) ^ 0xffffffff)
        self.path.write_bytes(data)
        self.assertEqual(campaign.checkpoint_info(self.path, "b40")["difficulty"], 2)
        with self.assertRaises(ValueError):
            campaign.checkpoint_info(self.path, "b30")
        data[-1] = 1
        self.path.write_bytes(data)
        with self.assertRaises(ValueError):
            campaign.checkpoint_info(self.path, "b40")


if __name__ == "__main__":
    unittest.main()
