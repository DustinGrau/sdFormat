# GUI wrapper planning notes

## Status and scope

The GUI is a source-only preview that wraps the `sdFormat` command-line program. It can list cards, show information, and test speed when the current user has access. On macOS it also offers formatting after confirmation, including unmounting when needed. It does not elevate privileges; standalone packaging and automatic elevation remain planned.

The CLI remains the source of truth for device discovery, inspection, testing, formatting, validation, and exit status. The GUI should invoke the CLI and present its results rather than reimplementing formatter behavior.

## Standalone distribution

The intended download is a per-platform archive containing at most two programs:

- The GUI wrapper.
- The matching `sdFormat` CLI executable.

Users should not need to install Python or GUI libraries. A Python GUI using PySide6/Qt is a reasonable starting point; package the Python runtime, Qt, and GUI dependencies into the GUI program with a tool such as PyInstaller or Nuitka. Keep `sdFormat` as a separate neighboring executable so it can also be run directly.

Build and package separately for each supported OS and architecture. The GUI should locate `sdFormat` beside itself and invoke it with an argument array, not through a shell. The archive may contain platform-required support files, but should not require an installer or a system-wide Python installation. OS-provided components and APIs remain system dependencies; packaging cannot bundle the operating system.

The preview targets Python 3.10 or later and pins PySide6 in its requirements file. Select and pin the packager when packaging is implemented. Prefer producing and testing each platform's release on that platform's CI runner. Signing/notarization, Qt licensing obligations, and Linux runtime compatibility are distribution concerns to verify per platform.

## CLI integration

Run one CLI operation per process and use its exit code as the authoritative success/failure result. Capture standard output and standard error separately so errors and warnings remain visible in the GUI log. Do not infer success by searching human-readable output.

The planned flow is:

1. Run `sdFormat --list --json` and populate the device selector from the returned card records.
2. On selection, run `sdFormat --info PATH --json` and show the inspection result.
3. On request, run `sdFormat --test PATH --json` and show the speed and verification result. The current CLI resolves a listed device path to a mounted card location; it can also accept a mounted directory. A test writes, verifies, and removes a temporary 64 MiB file. If multiple mounted locations are found, the current CLI uses the first and warns.
4. On macOS, after an explicit destructive-action confirmation, run the format command with `--verbose` and the selected card's I/O Registry identity. When the card is mounted, request unmounting within the CLI's disk claim. Stream captured output and errors into the GUI's local log window. Formatting remains destructive and requires the user to verify the selected card.

Device enumeration is platform-specific and may omit cards that the OS does not identify as SD media. The GUI displays that reader warning when no cards are found; other CLI warnings and errors remain visible.

## Validation checklist for future GUI work

- The packaged GUI starts on each supported OS without a separately installed Python runtime.
- The GUI finds and launches the adjacent CLI, including paths containing spaces.
- List, info, and test results are parsed from JSON; malformed or unsupported schema versions are shown as errors.
- CLI exit codes, standard error, and warnings are surfaced instead of silently discarded.
- Test results identify the location used and whether the temporary file was removed.
- Format requires a clear confirmation and displays verbose CLI output and failures in the local log window.
