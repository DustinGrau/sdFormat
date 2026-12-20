# SPDX-License-Identifier: MIT

import os
from pathlib import Path
import tempfile
import time
import unittest
import sys
from unittest.mock import patch

os.environ["QT_QPA_PLATFORM"] = "offscreen"

from PySide6.QtWidgets import QApplication, QMessageBox

from gui.sdformat_gui import MainWindow, READER_WARNING, card_records, information_text, json_result, speed_text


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
command = "list" if "--list" in args else "info" if "--info" in args else "format" if "--verbose" in args else "test"
expected = {{"list": ["--list", "--json"], "info": ["--info", "/dev/test card", "--json"],
            "test": ["--test", "/dev/test card", "--json"],
            "format": ["--verbose", "--expected-media-id", "123", "--unmount", "/dev/test card"]}}
if args != expected[command]:
    print("Unexpected CLI arguments", file=sys.stderr)
    sys.exit(1)
result = {{"schema_version": 1, "command": command, "ok": True, "warnings": []}}
if command == "list":
    result["warnings"] = ["Some card readers do not identify their media as SD and may not appear.",
                          "Another warning"]
    state = os.environ.get("SDFORMAT_TEST_UNMOUNTED", "")
    unmounted = state and os.path.exists(state)
    counter = os.environ.get("SDFORMAT_TEST_LIST_COUNTER", "")
    changed = os.environ.get("SDFORMAT_TEST_CHANGED") and counter and os.path.exists(counter)
    if counter:
        open(counter, "a").close()
    identity = "456" if changed else "123"
    result["cards"] = [{{"device": "/dev/test card", "size_bytes": 1000000000,
                         "mounted_volumes": [] if unmounted else ["/card folder"],
                         "mounts_available": True, "media_id": identity}}]
    if os.environ.get("SDFORMAT_TEST_NO_CARDS"):
        result["cards"] = []
elif command == "info":
    result.update(device="/dev/test card", capacity_bytes=4096, sectors_512_bytes=8, logical_sector_size_bytes=512,
                  partition_table="MBR", whole_device_filesystem=None,
                  whole_device_filesystem_status="unrecognized",
                  whole_device_filesystem_sector_size_bytes=None, whole_device_cluster_size_bytes=None,
                  partitions=[{{"number": 1, "type": "FAT16", "start_lba": 1,
                               "sector_count": 7, "filesystem": "FAT16",
                               "filesystem_status": "recognized",
                               "filesystem_sector_size_bytes": 512, "cluster_size_bytes": 4096}}])
elif command == "format":
    if os.environ.get("SDFORMAT_TEST_FORMAT_FAIL"):
        print("Unmount failed", file=sys.stderr)
        sys.exit(4)
    open(os.environ["SDFORMAT_TEST_UNMOUNTED"], "w").close()
    with open(os.environ["SDFORMAT_TEST_FORMAT_MARKER"], "w") as marker:
        marker.write("formatted")
    print("Formatting finished")
    sys.exit(0)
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
        self.assertNotIn(READER_WARNING, self.window.log.toPlainText())
        self.assertIn("Another warning", self.window.log.toPlainText())
        self.window.test_card()
        self.wait_until_idle()
        self.assertIn("Read speed: 18.00 MiB/s", self.window.details.toPlainText())
        self.assertIn("Temporary file removed", self.window.details.toPlainText())

    def test_reader_warning_is_shown_when_no_cards_are_found(self):
        with patch.dict(os.environ, {"SDFORMAT_TEST_NO_CARDS": "1"}):
            self.window.find_cards()
            self.wait_until_idle()
        self.assertEqual(self.window.cards.count(), 0)
        self.assertIn(READER_WARNING, self.window.log.toPlainText())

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

    @unittest.skipUnless(sys.platform == "darwin", "Formatting preview is macOS-only.")
    def test_format_unmounts_and_runs_the_selected_card(self):
        state = Path(self.temp.name) / "unmounted"
        marker = Path(self.temp.name) / "formatted"
        environment = {"SDFORMAT_TEST_UNMOUNTED": str(state), "SDFORMAT_TEST_FORMAT_MARKER": str(marker)}
        with patch.dict(os.environ, environment), \
             patch("gui.sdformat_gui.os.geteuid", return_value=0), \
             patch.object(QMessageBox, "warning", return_value=QMessageBox.StandardButton.Yes):
            self.window.format_card()
            self.wait_until_idle()
        self.assertTrue(state.exists())
        self.assertTrue(marker.exists())
        self.assertIn("Formatting completed successfully", self.window.log.toPlainText())
        self.assertNotIn(READER_WARNING, self.window.log.toPlainText())

    @unittest.skipUnless(sys.platform == "darwin", "Formatting preview is macOS-only.")
    def test_format_cancel_does_not_run(self):
        with patch("gui.sdformat_gui.os.geteuid", return_value=0), \
             patch.object(QMessageBox, "warning", return_value=QMessageBox.StandardButton.No):
            self.window.format_card()
            self.wait_until_idle()
        self.assertEqual(self.window.status.text(), "Formatting canceled.")
        self.assertIsNone(self.window.format_target)

    @unittest.skipUnless(sys.platform == "darwin", "Formatting preview is macOS-only.")
    def test_changed_card_is_not_formatted(self):
        state = Path(self.temp.name) / "unmounted"
        marker = Path(self.temp.name) / "formatted"
        environment = {"SDFORMAT_TEST_UNMOUNTED": str(state), "SDFORMAT_TEST_FORMAT_MARKER": str(marker),
                       "SDFORMAT_TEST_CHANGED": "1", "SDFORMAT_TEST_LIST_COUNTER": str(Path(self.temp.name) / "count")}
        with patch.dict(os.environ, environment), \
             patch("gui.sdformat_gui.os.geteuid", return_value=0), \
             patch.object(QMessageBox, "warning", return_value=QMessageBox.StandardButton.Yes):
            self.window.format_card()
            self.wait_until_idle()
        self.assertFalse(marker.exists())
        self.assertIn("selected card changed", self.window.log.toPlainText())

    @unittest.skipUnless(sys.platform == "darwin", "Formatting preview is macOS-only.")
    def test_unmount_failure_stops_formatting(self):
        state = Path(self.temp.name) / "unmounted"
        marker = Path(self.temp.name) / "formatted"
        environment = {"SDFORMAT_TEST_UNMOUNTED": str(state), "SDFORMAT_TEST_FORMAT_MARKER": str(marker),
                       "SDFORMAT_TEST_FORMAT_FAIL": "1"}
        with patch.dict(os.environ, environment), \
             patch("gui.sdformat_gui.os.geteuid", return_value=0), \
             patch.object(self.window, "find_cards", wraps=self.window.find_cards) as refresh, \
             patch.object(QMessageBox, "warning", return_value=QMessageBox.StandardButton.Yes):
            self.window.format_card()
            self.wait_until_idle()
        self.assertFalse(marker.exists())
        self.assertFalse(state.exists())
        refresh.assert_called_once()
        self.assertIn("Unmount failed", self.window.log.toPlainText())
        self.assertIn("Format failed", self.window.log.toPlainText())


if __name__ == "__main__":
    unittest.main()
