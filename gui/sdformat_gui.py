#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

import argparse
import codecs
import json
import math
import os
from pathlib import Path
import sys

from PySide6.QtCore import QProcess
from PySide6.QtGui import QCloseEvent
from PySide6.QtWidgets import (
    QApplication,
    QComboBox,
    QHBoxLayout,
    QLabel,
    QMainWindow,
    QMessageBox,
    QPlainTextEdit,
    QPushButton,
    QVBoxLayout,
    QWidget,
)

READER_WARNING = "Some card readers do not identify their media as SD and may not appear."


def adjacent_cli() -> Path:
    if getattr(sys, "frozen", False):
        directory = Path(sys.executable).resolve().parent
        if (
            directory.name == "MacOS"
            and directory.parent.name == "Contents"
            and directory.parent.parent.suffix == ".app"
        ):
            directory = directory.parent.parent.parent
    else:
        directory = Path(__file__).resolve().parent
    return directory / ("sdFormat.exe" if os.name == "nt" else "sdFormat")


def json_result(output: bytes, command: str) -> dict:
    def invalid_number(value: str) -> None:
        raise ValueError(f"Invalid JSON number: {value}")

    try:
        result = json.loads(output.decode("utf-8"), parse_constant=invalid_number)
    except (UnicodeDecodeError, ValueError) as error:
        raise ValueError(f"Invalid JSON from sdFormat: {error}") from error
    if not isinstance(result, dict):
        raise ValueError("sdFormat returned a JSON value instead of an object.")
    if type(result.get("schema_version")) is not int or result["schema_version"] != 1:
        raise ValueError("Unsupported sdFormat JSON schema version.")
    if result.get("command") != command or type(result.get("ok")) is not bool:
        raise ValueError("sdFormat returned an unexpected result.")
    warnings = result.get("warnings")
    if not isinstance(warnings, list) or not all(isinstance(item, str) for item in warnings):
        raise ValueError("sdFormat returned invalid warnings.")
    if not result["ok"]:
        error = result.get("error")
        if (
            not isinstance(error, dict)
            or not isinstance(error.get("code"), str)
            or not isinstance(error.get("message"), str)
        ):
            raise ValueError("sdFormat returned invalid error details.")
    return result


def card_records(result: dict) -> list[dict]:
    cards = result.get("cards")
    if not isinstance(cards, list):
        raise ValueError("sdFormat returned an invalid card list.")
    for card in cards:
        if not isinstance(card, dict) or not isinstance(card.get("device"), str) or not card["device"]:
            raise ValueError("sdFormat returned an invalid card path.")
        size = card.get("size_bytes")
        if size is not None and (type(size) is not int or size < 0):
            raise ValueError("sdFormat returned an invalid card size.")
        mounts = card.get("mounted_volumes")
        if not isinstance(mounts, list) or not all(isinstance(item, str) for item in mounts):
            raise ValueError("sdFormat returned invalid mounted card locations.")
        if type(card.get("mounts_available")) is not bool:
            raise ValueError("sdFormat returned an invalid mounted card status.")
        media_id = card.get("media_id")
        if media_id is not None and (not isinstance(media_id, str) or not media_id.isascii() or not media_id.isdigit()):
            raise ValueError("sdFormat returned an invalid card identity.")
    return cards


def information_text(result: dict) -> str:
    capacity = result.get("capacity_bytes")
    sectors = result.get("sectors_512_bytes")
    sector_size = result.get("logical_sector_size_bytes")
    partitions = result.get("partitions")
    table = result.get("partition_table")
    if (
        type(capacity) is not int
        or capacity < 0
        or type(sectors) is not int
        or sectors < 0
        or type(sector_size) is not int
        or sector_size <= 0
        or not isinstance(partitions, list)
        or (table is not None and not isinstance(table, str))
    ):
        raise ValueError("sdFormat returned invalid card information.")
    lines = [
        f"Capacity: {capacity:,} bytes",
        f"Capacity: {sectors:,} 512-byte sectors",
        f"Sector size: {sector_size:,} bytes",
        f"Partition table: {table or 'not recognized'}",
    ]
    whole_filesystem = result.get("whole_device_filesystem")
    whole_status = result.get("whole_device_filesystem_status")
    whole_sector = result.get("whole_device_filesystem_sector_size_bytes")
    whole_cluster = result.get("whole_device_cluster_size_bytes")
    if whole_filesystem is not None and not isinstance(whole_filesystem, str):
        raise ValueError("sdFormat returned invalid filesystem information.")
    if (
        not isinstance(whole_status, str)
        or (whole_sector is not None and (type(whole_sector) is not int or whole_sector < 0))
        or (whole_cluster is not None and (type(whole_cluster) is not int or whole_cluster < 0))
    ):
        raise ValueError("sdFormat returned invalid filesystem information.")
    if whole_filesystem:
        lines.append(f"Filesystem: {whole_filesystem}")
        if whole_status != "recognized":
            lines.append(f"Filesystem status: {whole_status.replace('_', ' ')}")
        if whole_sector is not None:
            lines.append(f"Filesystem sector size: {whole_sector:,} bytes")
        if whole_cluster is not None:
            lines.append(f"Cluster size: {whole_cluster:,} bytes")
    for partition in partitions:
        if not isinstance(partition, dict):
            raise ValueError("sdFormat returned invalid partition information.")
        number = partition.get("number")
        filesystem = partition.get("filesystem")
        status = partition.get("filesystem_status")
        kind = partition.get("type")
        start = partition.get("start_lba")
        sector_count = partition.get("sector_count")
        filesystem_sector = partition.get("filesystem_sector_size_bytes")
        cluster_size = partition.get("cluster_size_bytes")
        if (
            type(number) is not int
            or number < 1
            or (filesystem is not None and not isinstance(filesystem, str))
            or not isinstance(status, str)
            or not isinstance(kind, str)
            or type(start) is not int
            or start < 0
            or type(sector_count) is not int
            or sector_count < 0
            or (
                filesystem_sector is not None
                and (type(filesystem_sector) is not int or filesystem_sector < 0)
            )
            or (cluster_size is not None and (type(cluster_size) is not int or cluster_size < 0))
        ):
            raise ValueError("sdFormat returned invalid partition information.")
        name = filesystem or status.replace("_", " ")
        lines.append(f"Location {number}: {name} ({kind})")
        if filesystem and status != "recognized":
            lines.append(f"  Filesystem status: {status.replace('_', ' ')}")
        lines.append(f"  Start: sector {start:,}; size: {sector_count:,} sectors")
        if filesystem_sector is not None:
            lines.append(f"  Filesystem sector size: {filesystem_sector:,} bytes")
        if cluster_size is not None:
            lines.append(f"  Cluster size: {cluster_size:,} bytes")
    if not partitions and not whole_filesystem:
        lines.append("No filesystem recognized.")
    return "\n".join(lines)


def speed_text(result: dict) -> str:
    directory = result.get("test_directory")
    size = result.get("bytes_tested")
    write = result.get("write_mib_per_second")
    read = result.get("read_mib_per_second")
    if (
        not isinstance(directory, str)
        or type(size) is not int
        or size <= 0
        or type(write) not in (int, float)
        or type(read) not in (int, float)
        or not math.isfinite(write)
        or not math.isfinite(read)
        or write <= 0
        or read <= 0
        or result.get("verification_passed") is not True
        or result.get("temporary_file_removed") is not True
    ):
        raise ValueError("sdFormat returned invalid test results.")
    return (
        f"Test location: {directory}\n"
        f"Data tested: {size / 1024 / 1024:g} MiB\n"
        f"Write speed: {write:.2f} MiB/s\n"
        f"Read speed: {read:.2f} MiB/s\n"
        "Data verification passed. Temporary file removed."
    )


class MainWindow(QMainWindow):
    def __init__(self, cli: Path):
        super().__init__()
        self.cli = cli
        self.process: QProcess | None = None
        self.command = ""
        self.output = bytearray()
        self.diagnostics = bytearray()
        self.process_error_message = ""
        self.format_target: dict | None = None
        self.stdout_decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
        self.stderr_decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
        self.setWindowTitle("sdFormat")

        self.cards = QComboBox()
        self.refresh_button = QPushButton("Find cards")
        self.test_button = QPushButton("Test speed")
        self.format_button = QPushButton("Format card")
        self.status = QLabel("Find an SD card to begin.")
        self.details = QPlainTextEdit()
        self.details.setReadOnly(True)
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.setPlaceholderText("Warnings and errors appear here.")

        actions = QHBoxLayout()
        actions.addWidget(self.refresh_button)
        actions.addWidget(self.test_button)
        if sys.platform == "darwin":
            actions.addWidget(self.format_button)
        layout = QVBoxLayout()
        layout.addWidget(QLabel("SD card"))
        layout.addWidget(self.cards)
        layout.addLayout(actions)
        layout.addWidget(self.status)
        layout.addWidget(QLabel("Card information and test results"))
        layout.addWidget(self.details)
        layout.addWidget(QLabel("Warnings and errors"))
        layout.addWidget(self.log)
        layout.addWidget(QLabel("Administrator access may be required. Formatting destroys all card data."))
        root = QWidget()
        root.setLayout(layout)
        self.setCentralWidget(root)
        self.resize(680, 520)

        self.refresh_button.clicked.connect(self.find_cards)
        self.test_button.clicked.connect(self.test_card)
        self.format_button.clicked.connect(self.format_card)
        self.cards.currentIndexChanged.connect(self.card_selected)
        self.update_controls()
        self.find_cards()

    def update_controls(self) -> None:
        busy = self.process is not None or self.format_target is not None
        card = self.cards.currentData()
        self.refresh_button.setEnabled(not busy)
        self.cards.setEnabled(not busy and self.cards.count() > 0)
        self.test_button.setEnabled(
            not busy
            and isinstance(card, dict)
            and card["mounts_available"]
            and bool(card["mounted_volumes"])
        )
        self.format_button.setEnabled(
            not busy
            and sys.platform == "darwin"
            and isinstance(card, dict)
            and card["mounts_available"]
            and bool(card.get("media_id"))
            and type(card.get("size_bytes")) is int
            and card["size_bytes"] > 0
        )

    def find_cards(self) -> None:
        if self.process is not None:
            return
        self.cards.blockSignals(True)
        self.cards.clear()
        self.cards.blockSignals(False)
        self.details.clear()
        self.run_cli("list", ["--list", "--json"])

    def card_selected(self) -> None:
        card = self.cards.currentData()
        self.details.clear()
        self.update_controls()
        if isinstance(card, dict) and self.process is None:
            self.run_cli("info", ["--info", card["device"], "--json"])

    def test_card(self) -> None:
        card = self.cards.currentData()
        if self.process is not None or not isinstance(card, dict):
            return
        self.details.clear()
        self.run_cli("test", ["--test", card["device"], "--json"])

    def format_card(self) -> None:
        card = self.cards.currentData()
        if self.process is not None or self.format_target is not None or not self.format_button.isEnabled():
            return
        if not isinstance(card, dict):
            return
        if os.geteuid() != 0:
            self.report_error("Formatting requires administrator access. Restart the GUI with administrator access.")
            return
        self.format_target = dict(card)
        self.update_controls()
        self.run_cli("format_precheck", ["--list", "--json"])

    def run_cli(self, command: str, arguments: list[str]) -> None:
        self.run_process(command, self.cli, arguments)

    def run_process(self, command: str, program: Path, arguments: list[str]) -> None:
        if self.process is not None:
            return
        self.command = command
        self.output.clear()
        self.diagnostics.clear()
        self.process_error_message = ""
        self.stdout_decoder.reset()
        self.stderr_decoder.reset()
        self.process = QProcess(self)
        self.process.readyReadStandardOutput.connect(self.read_stdout)
        self.process.readyReadStandardError.connect(self.read_stderr)
        self.process.errorOccurred.connect(self.process_error)
        self.process.finished.connect(self.process_finished)
        self.status.setText({
            "list": "Finding cards...",
            "info": "Reading card information...",
            "test": "Testing speed with a temporary 64 MiB file; this may take a few minutes...",
            "format_precheck": "Checking the selected card...",
            "format_recheck": "Checking the selected card...",
            "format": "Formatting the card...",
        }[command])
        self.update_controls()
        self.process.start(str(program), arguments)

    def read_stdout(self) -> None:
        if self.process is not None:
            data = bytes(self.process.readAllStandardOutput())
            self.output.extend(data)
            if self.command == "format" and data:
                self.log.insertPlainText(self.stdout_decoder.decode(data))

    def read_stderr(self) -> None:
        if self.process is not None:
            data = bytes(self.process.readAllStandardError())
            self.diagnostics.extend(data)
            if self.command == "format" and data:
                self.log.insertPlainText(self.stderr_decoder.decode(data))

    def process_error(self, error: QProcess.ProcessError) -> None:
        if self.process is not None:
            self.process_error_message = self.process.errorString()
            if error == QProcess.ProcessError.FailedToStart:
                self.finish_process()
                self.format_target = None
                self.update_controls()
                self.report_error(f"Could not start sdFormat: {self.process_error_message}")

    def finish_process(self) -> None:
        process = self.process
        self.process = None
        if process is not None:
            process.deleteLater()
        self.update_controls()

    def report_error(self, message: str) -> None:
        self.status.setText("Operation failed. See warnings and errors.")
        self.log.appendPlainText(message)

    def process_finished(self, exit_code: int, exit_status: QProcess.ExitStatus) -> None:
        self.read_stdout()
        self.read_stderr()
        diagnostics = self.diagnostics.decode("utf-8", errors="replace").strip()
        if self.command == "format":
            self.log.insertPlainText(self.stdout_decoder.decode(b"", final=True))
            self.log.insertPlainText(self.stderr_decoder.decode(b"", final=True))
        elif diagnostics:
            self.log.appendPlainText(diagnostics)
        command = self.command
        self.finish_process()
        if exit_status != QProcess.ExitStatus.NormalExit:
            self.format_target = None
            self.update_controls()
            self.report_error("sdFormat terminated unexpectedly.")
            return
        if self.process_error_message:
            self.format_target = None
            self.update_controls()
            self.report_error(f"Could not communicate with sdFormat: {self.process_error_message}")
            return
        try:
            if command == "format":
                if exit_code != 0:
                    self.format_target = None
                    self.update_controls()
                    self.report_error(f"Format failed (exit {exit_code}).")
                    self.find_cards()
                else:
                    self.format_target = None
                    self.log.appendPlainText("Formatting completed successfully.")
                    self.find_cards()
                return
            result = json_result(bytes(self.output), "list" if command.startswith("format_") else command)
            for warning in result["warnings"]:
                if (
                    warning == READER_WARNING
                    and result["command"] == "list"
                    and result["ok"]
                    and exit_code == 0
                    and isinstance(result.get("cards"), list)
                    and result["cards"]
                ):
                    continue
                self.log.appendPlainText(f"Warning: {warning}")
            if exit_code != 0:
                if result["ok"]:
                    raise ValueError(f"sdFormat failed with exit code {exit_code}.")
                error = result["error"]
                self.format_target = None
                self.update_controls()
                self.report_error(f'{error["message"]} ({error["code"]})')
                if result.get("temporary_file_removed") is False:
                    self.log.appendPlainText(f'Temporary file may remain: {result.get("temporary_file", "unknown")}')
                return
            if not result["ok"]:
                raise ValueError("sdFormat reported an error with a successful exit code.")
            if command in ("format_precheck", "format_recheck"):
                self.handle_format_check(card_records(result), command == "format_recheck")
                return
            if command in ("info", "test"):
                card = self.cards.currentData()
                if not isinstance(card, dict) or result.get("device") != card["device"]:
                    raise ValueError("sdFormat returned results for a different card.")
            if command == "list":
                cards = card_records(result)
                self.cards.blockSignals(True)
                self.cards.clear()
                for card in cards:
                    size = card.get("size_bytes")
                    label = card["device"] if size is None else f'{card["device"]} - {size / 1_000_000_000:.1f} GB'
                    self.cards.addItem(label, card)
                self.cards.blockSignals(False)
                self.update_controls()
                if cards:
                    self.card_selected()
                else:
                    self.details.clear()
                    self.status.setText("No SD cards found.")
            elif command == "info":
                text = information_text(result)
                card = self.cards.currentData()
                if isinstance(card, dict):
                    if not card["mounts_available"]:
                        text += "\nCard location unavailable; speed testing is disabled."
                    elif not card["mounted_volumes"]:
                        text += "\nMount the card to enable speed testing."
                self.details.setPlainText(text)
                self.status.setText("Card information ready.")
            else:
                self.details.setPlainText(speed_text(result))
                self.status.setText("Speed test complete.")
        except ValueError as error:
            self.format_target = None
            self.update_controls()
            self.report_error(str(error))

    def handle_format_check(self, cards: list[dict], confirmed: bool) -> None:
        selected = self.format_target
        matches = [card for card in cards if selected and card["device"] == selected["device"]]
        if (
            selected is None or len(matches) != 1
            or matches[0].get("media_id") != selected.get("media_id")
            or matches[0].get("size_bytes") != selected.get("size_bytes")
            or not matches[0]["mounts_available"]
        ):
            raise ValueError("The selected card changed or its status is unavailable. Find the card again.")
        card = matches[0]
        if confirmed:
            if card["mounted_volumes"] and not selected["mounted_volumes"]:
                raise ValueError("The card was mounted after confirmation; formatting stopped.")
            arguments = ["--verbose", "--expected-media-id", card["media_id"]]
            if selected["mounted_volumes"]:
                arguments.append("--unmount")
            arguments.append(card["device"])
            self.run_cli("format", arguments)
            return
        self.format_target = dict(card)
        answer = QMessageBox.warning(
            self, "Format card",
            f'Format {card["device"]} ({card["size_bytes"]:,} bytes)?\n\n'
            "All data on this card will be destroyed. This does not securely erase it.\n"
            + ("The card will be unmounted first.\n" if card["mounted_volumes"] else "")
            +
            "Do not remove or replace the card during formatting.",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            QMessageBox.StandardButton.No,
        )
        if answer != QMessageBox.StandardButton.Yes:
            self.format_target = None
            self.update_controls()
            self.status.setText("Formatting canceled.")
        else:
            self.run_cli("format_recheck", ["--list", "--json"])

    def closeEvent(self, event: QCloseEvent) -> None:
        if self.process is not None:
            QMessageBox.warning(self, "Operation in progress", "Wait for the current operation to finish before closing.")
            event.ignore()
            return
        event.accept()


def main() -> int:
    parser = argparse.ArgumentParser(description="sdFormat desktop preview")
    parser.add_argument("--cli", type=Path, default=adjacent_cli(), help="path to the sdFormat executable")
    args = parser.parse_args()
    app = QApplication(sys.argv[:1])
    window = MainWindow(args.cli.resolve())
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
