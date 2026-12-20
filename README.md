# sdFormat

sdFormat is an SD card formatter being modernized from separate Linux and Windows implementations into a shared C++ codebase targeting Linux, Windows 10/11, and macOS. It selects a FAT or exFAT layout from the card capacity and uses alignment values intended for flash media.

**Status: experimental migration, not production-ready.** The unified formatter and its platform backends have not been validated across all three operating systems or against real cards. Do not rely on it for valuable data. The [SD Association's formatter](https://www.sdcard.org/downloads/formatter/) is available for Windows and macOS.

**Formatting destroys existing data on the selected device.** It replaces the partition and filesystem information but does not securely erase data. Back up your data, verify the entire device path, and unmount its volumes before any formatting attempt. The current Windows and macOS backends do not provide verified protection against selecting the wrong device or writing to mounted volumes.

## How it works

The command-line program accepts a device path and formatting options. The formatter opens the device, obtains its capacity, selects a filesystem and layout, validates selected parameters, and writes a new partition table and filesystem metadata through a buffered writer. Platform-specific code handles device I/O and privileges.

The code currently uses a capacity-based alignment table, not a measurement of the card's internal flash geometry. The migration's design, exact layout choices, SD Association guidance, and known gaps are described in [TECHNICAL.md](TECHNICAL.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| [`src/main.cpp`](src/main.cpp) | Command-line entry point |
| [`src/core/`](src/core/) | Shared format selection, FAT/exFAT layout, metadata writing, and current device interface |
| [`src/impl/`](src/impl/) | Linux, Windows, and macOS device and privilege implementations |
| [`src/platform/`](src/platform/) | Proposed platform interfaces; not yet connected to the formatter |
| [`tests/`](tests/) | Initial CTest smoke test |
| [`legacy/`](legacy/) | Original Linux and Windows versions, retained for reference |
| [`REMAINING.md`](REMAINING.md) | Remaining development and validation work |

The unified command-line program does not include the legacy Windows GUI. A separate, source-only GUI preview is available; legacy sources are not automatically synchronized with the shared core.

## GUI preview

The preview lists cards, displays information, and tests speed using the CLI. On macOS it also offers formatting after confirmation and unmounts the card when needed; this new formatting path has not yet been validated on hardware. It does not request elevation: operations requiring administrator access will fail with a visible error unless the GUI was launched with that access. Formatting in the GUI is not yet available on Linux or Windows, and standalone packaging is not yet available.

Python 3.10 or later is required. From the repository root, create a virtual environment and install the pinned GUI dependency:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r gui/requirements.txt
```

On macOS/Linux, start the preview with `.venv/bin/python gui/sdformat_gui.py --cli ./build/sdFormat`. On Windows, use `py -3 -m venv .venv` to create the environment, then use `.venv\Scripts\python.exe` instead of `.venv/bin/python` and pass the path to `sdFormat.exe` with `--cli`. The GUI runs the CLI directly without a shell.

Warnings and errors appear in the GUI log. When no cards are found, it notes that some readers do not identify their media as SD. For remaining GUI work, see [REMAINING.md](REMAINING.md).

## Building

CMake 3.16 or later and a C++20 compiler are required. In a terminal, change to the repository's root directory—the one containing `CMakeLists.txt`—before running these commands:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The first command configures the project and generates build files in the `build` directory. The second builds the `sdFormat` executable in Release mode. With a single-configuration generator, find it at `build/sdFormat` on Linux or macOS, or `build/sdFormat.exe` on Windows. With Visual Studio's multi-configuration generator, find it at `build/Release/sdFormat.exe`. Run the executable with `--help` to display its options; `--help` does not format a device.

## Using the command line

Open Terminal on macOS/Linux or PowerShell on Windows, and change to the folder containing the executable. Run `./sdFormat --list` on macOS/Linux or `.\sdFormat.exe --list` on Windows. The output shows each card's `PATH` and commands to inspect or test it.

| Command | Action |
| --- | --- |
| `sdFormat --list` | Find cards. |
| `sdFormat --info PATH` | Show card information without modifying it. |
| `sdFormat --test PATH` | Test speed using a temporary file. |
| `sdFormat [OPTIONS...] PATH` | Format the card, destroying existing data. |

Use the **same PATH from `--list`** for each command. Card access may require `sudo` on macOS/Linux or an administrator PowerShell on Windows. The test needs the card mounted; formatting requires it unmounted. The current formatter's mounted-card safeguards are not verified.

On macOS, close files on the card and run `diskutil unmountDisk PATH` before formatting, replacing `PATH` with the card path from `--list`. This unmounts the card without ejecting it.

The list includes only cards the operating system identifies as SD; some USB readers may not be recognized. For compatibility, `--test` also accepts a writable mounted folder. Formatting must use the card PATH, not a folder or partition.

Card paths can change after reconnecting. Check `--list` and back up your data before formatting. On macOS/Linux, if the executable cannot run, use `chmod +x ./sdFormat`.

### Options

| Option | Meaning |
| --- | --- |
| `--list` | List SD cards identified by the operating system |
| `--json` | Return structured results for `--list`, `--info`, or `--test` |
| `-l`, `--label` | Set a volume label, subject to filesystem-specific validation |
| `-f`, `--force-fat32` | Select FAT32 instead of exFAT for larger cards |
| `-c`, `--capacity` | Use a smaller capacity in 512-byte sectors when within the accepted range |
| `-b`, `--big-clusters` | With forced FAT32, increase logical sector size on larger cards; compatibility is not guaranteed |
| `-v`, `--verbose` | Display additional information |
| `-h`, `--help` | Display help |

The unified CLI does not offer a separate erase or secure-wipe option.

Use `--json` with `--list`, `--info PATH`, or `--test PATH` for one versioned JSON result on standard output. Errors use a nonzero exit code and may include additional diagnostics on standard error. Formatting does not support JSON.

### Read-only device inspection

Use `sdFormat --info PATH` to report the device's capacity, logical sector size, detected MBR/GPT partition table, partition extents, and recognizable filesystem signatures such as FAT, exFAT, NTFS, or ext-family. On Windows, disk image paths must be absolute. This is a read-only inspection; filesystem identification is signature-based and may be reported as unrecognized. It cannot reliably identify which program created the filesystem, measure transfer speed, or determine filesystem health.

On macOS, a mounted volume path also works, for example `./sdFormat --info /Volumes/SDCARD`. The program uses the corresponding raw device for read-only inspection, which can avoid a "Resource busy" error on a mounted block device. This inspects that volume, not the whole card's partition table. Access to the underlying device may require `sudo`; use the whole-disk device path to inspect the card's partitions.

### Speed test

Run `sdFormat --test PATH` using the card PATH from `--list`. The card must be mounted; if multiple locations are mounted, the test reports that it uses the first. The test creates a new 64 MiB temporary file, writes known data, flushes it, reads and verifies the contents, reports sequential write and read speeds, then deletes the file. It shows progress during writing and reading. It needs at least 64 MiB of free space and does not format the card. File creation and writes do modify the filesystem and consume flash write cycles.

The test requests uncached I/O and reports an error if the operating system rejects that request. Write speed includes flushing; read speed excludes data verification. Pattern generation is excluded from both measurements. Filesystem, device, or controller caching may still affect results. If interrupted or cleanup fails, the reported temporary file may need manual removal.

## Tests and CI

After building, run the current test from the build directory:

```sh
cd build
ctest -C Release --output-on-failure
```

The current tests cover a type-size smoke check, CLI help and option handling, SD listing output and Linux discovery fixtures, read-only inspection of a synthetic MBR/FAT16 image, and a small speed-test file. They do not validate formatted filesystems, platform safety, or hardware compatibility. The [GitHub Actions workflow](.github/workflows/build.yml) runs builds and these tests on Linux, Windows, and macOS for pushes to `main` or `develop` and pull requests targeting `main`. Passing CI would not establish that formatting is safe or SD-compliant.

### Downloading test binaries

1. On the GitHub repository page, select **Actions**.
2. Select **Build & Test**, then select a successful workflow run.
3. On the run's **Summary** page, scroll down to **Artifacts**.
4. Select `sdFormat-linux`, `sdFormat-macos`, or `sdFormat-windows` to download its ZIP file, then extract it.

Sign in to GitHub to download artifacts. They expire according to the repository's artifact retention settings. After extraction, Linux and macOS binaries may need `chmod +x sdFormat` before they can run.

## Acknowledgements

This project builds on [sdFormatLinux](https://github.com/profi200/sdFormatLinux) by profi200 and [sdFormatWindows](https://github.com/flashcarts/sdFormatWindows), its Windows fork. Thank you to their authors and contributors.

The cross-platform refactoring is a collaboration with GitHub Copilot, an AI coding assistant.

## License

This project is distributed under the [MIT license](LICENSE). Include the license and its copyright notices when distributing copies or substantial portions of the software, including binaries.
