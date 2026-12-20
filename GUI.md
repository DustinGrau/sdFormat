# GUI wrapper planning notes

## Status and scope

This document records a plan for a standalone desktop GUI that wraps the `sdFormat` command-line program. Work on the CLI remains the priority; this document does not implement a GUI or change the CLI.

The CLI remains the source of truth for device discovery, inspection, testing, formatting, validation, and exit status. The GUI should invoke the CLI and present its results rather than reimplementing formatter behavior.

## Standalone distribution

The intended download is a per-platform archive containing at most two programs:

- The GUI wrapper.
- The matching `sdFormat` CLI executable.

Users should not need to install Python or GUI libraries. A Python GUI using PySide6/Qt is a reasonable starting point; package the Python runtime, Qt, and GUI dependencies into the GUI program with a tool such as PyInstaller or Nuitka. Keep `sdFormat` as a separate neighboring executable so it can also be run directly.

Build and package separately for each supported OS and architecture. The GUI should locate `sdFormat` beside itself and invoke it with an argument array, not through a shell. The archive may contain platform-required support files, but should not require an installer or a system-wide Python installation. OS-provided components and APIs remain system dependencies; packaging cannot bundle the operating system.

Exact Python, PySide6, and packager versions should be selected and pinned when GUI implementation begins. Prefer producing and testing each platform's release on that platform's CI runner. Signing/notarization and Linux runtime compatibility are distribution concerns to verify per platform.

## CLI integration

Run one CLI operation per process and use its exit code as the authoritative success/failure result. Capture standard output and standard error separately so errors and warnings remain visible in the GUI log. Do not infer success by searching human-readable output.

The planned flow is:

1. Run `sdFormat --list --json` and populate the device selector from the returned card records.
2. On selection, run `sdFormat --info PATH --json` and show the inspection result.
3. On request, run `sdFormat --test PATH --json` and show the speed and verification result. The current CLI resolves a listed device path to a mounted card location; it can also accept a mounted directory. A test writes, verifies, and removes a temporary 256 MiB file. If multiple mounted locations are found, the current CLI uses the first and warns.
4. After an explicit destructive-action confirmation, run the selected format command with `--verbose`; stream captured output and errors into the GUI's local log window. Formatting remains destructive and requires the user to verify the selected whole-card device.

Device enumeration is platform-specific and may omit cards that the OS does not identify as SD media. The GUI should display CLI warnings and errors rather than treating an empty or incomplete list as proof that no card is connected.

## JSON CLI contract to plan for

Add a `--json` output mode to the CLI for `--list`, `--info PATH`, and `--test PATH`. This is a proposed interface, not currently implemented. Keep the existing human-readable mode as the default for terminal users.

For JSON mode:

- Write exactly one complete JSON object to standard output per invocation; do not interleave progress or human-readable text in that stream.
- Include a `schema_version` field so the GUI can validate and evolve with the CLI.
- Use stable field names and types; represent unavailable values as `null`, not as human-readable placeholder strings.
- Include `command` and `ok` fields in every result. On operation failure, return a valid JSON result with `ok: false` and an `error` object, and retain a nonzero process exit code. Standard error may contain supplemental diagnostics.
- Keep formatting output in its existing verbose text mode; the GUI's log window captures that output. JSON formatting output is not part of this initial scope.

Suggested initial result shapes:

```json
{
  "schema_version": 1,
  "command": "list",
  "ok": true,
  "cards": [
    {
      "device": "/dev/example",
      "size_bytes": 32000000000,
      "mounted_volumes": ["/media/example"],
      "mounts_available": true
    }
  ],
  "warnings": []
}
```

```json
{
  "schema_version": 1,
  "command": "info",
  "ok": true,
  "device": "/dev/example",
  "capacity_bytes": 32000000000,
  "sectors_512_bytes": 62500000,
  "logical_sector_size_bytes": 512,
  "partition_table": "MBR",
  "partitions": [
    {
      "number": 1,
      "type": "FAT32",
      "start_lba": 2048,
      "sector_count": 62497952,
      "filesystem": "FAT32"
    }
  ],
  "warnings": []
}
```

```json
{
  "schema_version": 1,
  "command": "test",
  "ok": true,
  "device": "/dev/example",
  "test_directory": "/media/example",
  "bytes_tested": 268435456,
  "write_mib_per_second": 18.5,
  "read_mib_per_second": 42.1,
  "verification_passed": true,
  "temporary_file_removed": true,
  "warnings": []
}
```

Failure results should use the same envelope and include a stable error code plus a user-readable message, for example:

```json
{
  "schema_version": 1,
  "command": "test",
  "ok": false,
  "error": {
    "code": "card_not_mounted",
    "message": "Cannot test the selected card because no mounted location was found."
  },
  "warnings": []
}
```

The exact field set should be finalized alongside the CLI implementation. In particular, include enough structured detail for the GUI to display all detected partitions, warnings, multiple mounted volumes, and test cleanup failures. Keep numeric measurements numeric, and make command-level errors machine-readable without requiring the GUI to parse diagnostic prose.

## Validation checklist for future GUI work

- The packaged GUI starts on each supported OS without a separately installed Python runtime.
- The GUI finds and launches the adjacent CLI, including paths containing spaces.
- List, info, and test results are parsed from JSON; malformed or unsupported schema versions are shown as errors.
- CLI exit codes, standard error, and warnings are surfaced instead of silently discarded.
- Test results identify the location used and whether the temporary file was removed.
- Format requires a clear confirmation and displays verbose CLI output and failures in the local log window.
