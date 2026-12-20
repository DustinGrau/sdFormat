# SPDX-License-Identifier: MIT

import os
from pathlib import Path
import tempfile
import time
import unittest
import sys
from unittest.mock import patch

os.environ["QT_QPA_PLATFORM"] = "offscreen"

from PySide6.QtWidgets import QApplication

from gui.sdformat_gui import MainWindow, card_records, information_text, json_result, speed_text


def envelope(command, **fields):
    return {"schema_version": 1, "command": command, "ok": True, "warnings": [], **fields}


class JsonTests(unittest.TestCase):
    def test_rejects_invalid_envelope_and_nonfinite_numbers(self):
        for value in (
            b'{"schema_version":2,"command":"list","ok":true,"warnings":[]}',
            b'{"schema_version":1,"command":"list","ok":true,"warnings":[],"size":NaN}',
            b'{"schema_version":1,"command":"test","ok":true,"warnings":[]}',
        ):
            with self.subTest(value=value), self.assertRaises(ValueError):
                json_result(value, "list")

    def test_rejects_incomplete_cards_and_test_results(self):
        with self.assertRaises(ValueError):
            card_records(envelope("list", cards=[{"device": "/card", "mounted_volumes": []}]))
        with self.assertRaises(ValueError):
            speed_text(envelope(
                "test", test_directory="/card", bytes_tested=64,
                write_mib_per_second=1, read_mib_per_second=2,
                verification_passed=True, temporary_file_removed=False,
            ))

    def test_displays_partition_details(self):
        result = envelope(
            "info", capacity_bytes=4096, sectors_512_bytes=8,
            logical_sector_size_bytes=512, partition_table="MBR",
            whole_device_filesystem=None,
            whole_device_filesystem_status="unrecognized",
            whole_device_filesystem_sector_size_bytes=None,
            whole_device_cluster_size_bytes=None,
            partitions=[{
                "number": 2, "type": "FAT16", "start_lba": 1, "sector_count": 7,
                "filesystem": "FAT16", "filesystem_status": "recognized",
                "filesystem_sector_size_bytes": 512, "cluster_size_bytes": 4096,
            }],
        )
        text = information_text(result)
        self.assertIn("Location 2: FAT16", text)
        self.assertIn("size: 7 sectors", text)
        self.assertIn("Cluster size: 4,096 bytes", text)


FAKE_CLI = r'''#!{python}
import json
import os
import sys

args = sys.argv[1:]
command = "list" if "--list" in args else "info" if "--info" in args else "test"
expected = {{"list": ["--list", "--json"], "info": ["--info", "/dev/test card", "--json"],
            "test": ["--test", "/dev/test card", "--json"]}}
if args != expected[command]:
    print("Unexpected CLI arguments", file=sys.stderr)
    sys.exit(1)
result = {{"schema_version": 1, "command": command, "ok": True, "warnings": []}}
if command == "list":
    result["cards"] = [{{"device": "/dev/test card", "size_bytes": 1000000000,
                         "mounted_volumes": ["/card folder"], "mounts_available": True}}]
elif command == "info":
    result.update(device="/dev/test card", capacity_bytes=4096, sectors_512_bytes=8, logical_sector_size_bytes=512,
                  partition_table="MBR", whole_device_filesystem=None,
                  whole_device_filesystem_status="unrecognized",
                  whole_device_filesystem_sector_size_bytes=None, whole_device_cluster_size_bytes=None,
                  partitions=[{{"number": 1, "type": "FAT16", "start_lba": 1,
                               "sector_count": 7, "filesystem": "FAT16",
                               "filesystem_status": "recognized",
                               "filesystem_sector_size_bytes": 512, "cluster_size_bytes": 4096}}])
elif os.environ.get("SDFORMAT_TEST_CLEANUP_FAILURE"):
    result.update(ok=False, error={{"code": "test_file_cleanup_failed",
                                  "message": "Could not remove the test file."}},
                  temporary_file="/card folder/test-file", temporary_file_removed=False)
    print("Cleanup failed", file=sys.stderr)
    print(json.dumps(result))
    sys.exit(1)
else:
    result.update(device="/dev/test card", test_directory="/card folder", bytes_tested=67108864,
                  write_mib_per_second=3.5, read_mib_per_second=18.0,
                  verification_passed=True, temporary_file_removed=True)
print(json.dumps(result))
'''


@unittest.skipIf(os.name == "nt", "The fake CLI uses a POSIX executable script.")
class GuiProcessTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.cli = Path(self.temp.name) / "fake sdFormat"
        self.cli.write_text(FAKE_CLI.format(python=os.path.realpath(sys.executable)), encoding="utf-8")
        self.cli.chmod(0o755)
        self.window = MainWindow(self.cli)
        self.wait_until_idle()

    def tearDown(self):
        self.window.close()
        self.app.processEvents()
        self.temp.cleanup()

    def wait_until_idle(self):
        deadline = time.monotonic() + 10
        while self.window.process is not None and time.monotonic() < deadline:
            self.app.processEvents()
            time.sleep(0.01)
        self.assertIsNone(self.window.process, "CLI operation did not finish")

    def test_list_info_and_speed_test(self):
        self.assertEqual(self.window.cards.count(), 1)
        self.assertIn("FAT16", self.window.details.toPlainText())
        self.assertTrue(self.window.test_button.isEnabled())
        self.window.test_card()
        self.wait_until_idle()
        self.assertIn("Read speed: 18.00 MiB/s", self.window.details.toPlainText())
        self.assertIn("Temporary file removed", self.window.details.toPlainText())

    def test_cleanup_failure_is_visible(self):
        with patch.dict(os.environ, {"SDFORMAT_TEST_CLEANUP_FAILURE": "1"}):
            self.window.test_card()
            self.wait_until_idle()
        self.assertIn("Operation failed", self.window.status.text())
        self.assertIn("Cleanup failed", self.window.log.toPlainText())
        self.assertIn("/card folder/test-file", self.window.log.toPlainText())

    def test_missing_cli_is_reported(self):
        self.window.cli = Path(self.temp.name) / "missing"
        self.window.find_cards()
        self.wait_until_idle()
        self.assertIn("Could not start sdFormat", self.window.log.toPlainText())
        self.assertEqual(self.window.cards.count(), 0)
        self.assertFalse(self.window.test_button.isEnabled())


if __name__ == "__main__":
    unittest.main()
