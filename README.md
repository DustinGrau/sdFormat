# sdFormat

sdFormat is an SD card formatter being modernized from separate Linux and Windows implementations into a shared C++ codebase targeting Linux, Windows 10/11, and macOS. It selects a FAT or exFAT layout from the card capacity and uses alignment values intended for flash media.

**Status: experimental migration, not production-ready.** The unified formatter and its platform backends have not been validated across all three operating systems or against real cards. Do not rely on it for valuable data. The [SD Association's formatter](https://www.sdcard.org/downloads/formatter/) is available for Windows and macOS.

**Formatting is destructive.** It replaces the selected device's partition and filesystem information. Back up your data, verify the entire device path, and unmount its volumes before any formatting attempt. The current Windows and macOS backends do not provide verified protection against selecting the wrong device or writing to mounted volumes.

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

### Options

| Option | Meaning |
| --- | --- |
| `-l`, `--label` | Set a volume label, subject to filesystem-specific validation |
| `-e`, `--erase` | Request `trim` or `secure`; behavior varies by backend and is not verified |
| `-f`, `--force-fat32` | Select FAT32 instead of exFAT for larger cards |
| `-c`, `--capacity` | Use a smaller capacity in 512-byte sectors when within the accepted range |
| `-b`, `--big-clusters` | With forced FAT32, increase logical sector size on larger cards; compatibility is not guaranteed |
| `-v`, `--verbose` | Display additional information |
| `-h`, `--help` | Display help |

**Do not treat `--erase` as a secure wipe.** The current macOS implementation only requests a cache synchronization, while the Windows implementation requests a volume dismount; neither implements the requested erase operation. Linux discard support depends on the device and driver.

## Tests and CI

After building, run the current test from the build directory:

```sh
cd build
ctest -C Release --output-on-failure
```

The only current test is a type-size smoke test; it does not validate formatted filesystems, platform safety, or hardware compatibility. The [GitHub Actions workflow](.github/workflows/build.yml) attempts builds and this test on Linux, Windows, and macOS for pushes to `main` or `develop` and pull requests targeting `main`. It does not publish binaries. Passing CI would not establish that formatting is safe or SD-compliant.

## Acknowledgements

This project builds on [sdFormatLinux](https://github.com/profi200/sdFormatLinux) by profi200 and [sdFormatWindows](https://github.com/flashcarts/sdFormatWindows), its Windows fork. Thank you to their authors and contributors.

The cross-platform refactoring is a collaboration with GitHub Copilot, an AI coding assistant.

## License

This project is distributed under the [MIT license](LICENSE). Include the license and its copyright notices when distributing copies or substantial portions of the software, including binaries.
