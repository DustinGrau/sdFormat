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
| [`UPGRADE.md`](UPGRADE.md) | Modernization proposal and future phases |

The unified command-line program does not currently include the legacy Windows GUI. Legacy sources are not automatically synchronized with the shared core.

## Building

CMake 3.16 or later and a C++20 compiler are required. The CMake configuration selects an implementation for the target operating system. These commands describe the intended build; a successful build on every platform is not yet verified.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

With a single-configuration generator, the executable is typically `build/sdFormat` on Linux or macOS and `build/sdFormat.exe` on Windows. With Visual Studio's multi-configuration generator it is typically `build/Release/sdFormat.exe`. Run the executable with `--help` to display its options; `--help` does not format a device.

## Using the command line

Open Terminal on macOS/Linux or PowerShell on Windows, and change to the directory containing the downloaded executable. The examples below assume that directory; `./sdFormat` and `.\sdFormat.exe` mean “run the executable in the current directory.”

On macOS/Linux, if the executable lacks permission to run, use `chmod +x ./sdFormat` first.

| Action | Path to supply |
| --- | --- |
| `--list` | No path needed. Lists devices positively identified as SD cards. |
| Format | The **whole card's raw device**, not its mounted folder or a partition. This destroys existing data. |
| `--info` | A raw device or disk image; on macOS, a mounted volume directory is also accepted. This does not write to the target. |
| `--test` | A writable directory on the **mounted** card. The test writes and removes a temporary file. |

### Find your card

Run `./sdFormat --list` on macOS/Linux or `.\sdFormat.exe --list` in Windows PowerShell. This read-only command lists identified SD cards with their device paths, sizes, and detected mounted card folders. It also shows commands for inspecting each card and testing each mounted folder. Use the card device for whole-card `--info` or formatting, and a mounted card folder for `--test`. Listing does not open cards for writing or format them.

The list includes only devices the operating system identifies as SD cards. Some readers present cards as generic USB storage, so a card may not appear. An empty list does not prove that no card is connected. Mounted paths may also be unavailable, depending on the operating system and permissions.

Alternatively, use the system's device listing to identify your card by its size and mount point. **The examples use placeholders, not actual device names. Device numbers and letters can change.** Verify the whole card carefully; choosing a different disk for formatting can destroy its data.

| OS | Find devices | Example whole-card raw device | Example mounted directory |
| --- | --- | --- | --- |
| macOS | `diskutil list` | `/dev/diskN` | `/Volumes/SDCARD` |
| Linux | `lsblk -o NAME,SIZE,TYPE,MOUNTPOINTS` | `/dev/sdX` or `/dev/mmcblkN` | `/media/USER/SDCARD` |
| Windows PowerShell | `Get-Disk` and `Get-Partition` | `\\.\PhysicalDriveN` | `E:\` |

Replace `N`, `X`, `USER`, `SDCARD`, and `E:` with your actual card's identifiers. For example, macOS `/dev/diskN` is the whole disk; `/dev/diskNs1` is one partition, and `/Volumes/SDCARD` is a mounted folder. On Windows, `E:\` is a mounted drive letter, not the whole raw disk.

Raw device inspection and formatting may require administrator/root privileges. Formatting requires all volumes on the card to be unmounted; the current Windows and macOS implementations do not have verified mounted-volume safeguards.

### Examples

These are inspection and speed-test examples, not formatting commands. Replace each path with your card's actual path.

```sh
# macOS: inspect the mounted volume (sudo may be needed for device access)
sudo ./sdFormat --info "/Volumes/SDCARD"
# macOS: speed-test the mounted volume
./sdFormat --test "/Volumes/SDCARD"

# Linux: inspect the whole raw card and test its mounted filesystem
sudo ./sdFormat --info /dev/sdX
./sdFormat --test "/media/USER/SDCARD"
```

```powershell
# Windows PowerShell: run device inspection as administrator
.\sdFormat.exe --info '\\.\PhysicalDriveN'
# Test a writable directory on the card's mounted drive
.\sdFormat.exe --test 'E:\'
```

### Options

| Option | Meaning |
| --- | --- |
| `--list` | List SD cards identified by the operating system |
| `-l`, `--label` | Set a volume label, subject to filesystem-specific validation |
| `-f`, `--force-fat32` | Select FAT32 instead of exFAT for larger cards |
| `-c`, `--capacity` | Use a smaller capacity in 512-byte sectors when within the accepted range |
| `-b`, `--big-clusters` | With forced FAT32, increase logical sector size on larger cards; compatibility is not guaranteed |
| `-v`, `--verbose` | Display additional information |
| `-h`, `--help` | Display help |

The unified CLI does not offer a separate erase or secure-wipe option.

### Read-only device inspection

Use `sdFormat --info PATH` to report the device's capacity, logical sector size, detected MBR/GPT partition table, partition extents, and recognizable filesystem signatures such as FAT, exFAT, NTFS, or ext-family. On Windows, disk image paths must be absolute. This is a read-only inspection; filesystem identification is signature-based and may be reported as unrecognized. It cannot reliably identify which program created the filesystem, measure transfer speed, or determine filesystem health.

On macOS, a mounted volume path also works, for example `./sdFormat --info /Volumes/SDCARD`. The program uses the corresponding raw device for read-only inspection, which can avoid a "Resource busy" error on a mounted block device. This inspects that volume, not the whole card's partition table. Access to the underlying device may require `sudo`; use the whole-disk device path to inspect the card's partitions.

### Speed test

Run `sdFormat --test DIRECTORY`, where `DIRECTORY` is a writable directory on the mounted card. The test creates a new 256 MiB temporary file, writes known data, flushes it, reads and verifies the contents, reports sequential write and read speeds, then deletes the file. It needs at least 256 MiB of free space and does not format the card. File creation and writes do modify the filesystem and consume flash write cycles.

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
