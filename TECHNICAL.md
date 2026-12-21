# SD formatting: design and implementation

This document describes what the current unified source attempts to do and where it falls short. It is not a certification or a substitute for the SD Association's specifications. The project is experimental: its output and device handling have not been validated across all targets or against the relevant standards.

## SD Association guidance

The SD Association's [capacity overview](https://www.sdcard.org/developers/sd-standard-overview/capacity-sd-sdhc-sdxc-sduc/) lists these filesystem associations:

| Card family | Published capacity range | Filesystem |
| --- | --- | --- |
| SD | Up to 2 GB | FAT12 or FAT16 |
| SDHC | Over 2 GB to 32 GB | FAT32 |
| SDXC | Over 32 GB to 2 TB | exFAT |
| SDUC | Over 2 TB to 128 TB | exFAT |

The association's [formatter page](https://www.sdcard.org/downloads/formatter/) says its formatter follows the SD File System Specification and recommends it over general-purpose formatters, which may not be optimized for SD cards. It also says the protected area on SD, SDHC, and SDXC cards is not formatted by its formatter; SDUC has no protected area.

The public overview does not establish the exact alignment table or prove this project's compliance. The implementation uses binary MiB/GiB/TiB boundaries based on 512-byte sectors; the table above reproduces the association's published labels, so boundary comparisons must account for units. Protected area handling and conformance to the complete SD File System Specification remain unverified. For filesystem-level details, see Microsoft's [exFAT specification](https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification).

## Formatting pipeline

1. [`main.cpp`](src/main.cpp) parses options and dispatches either read-only device inspection or formatting.
2. [`format.cpp`](src/core/format.cpp) opens the specified device through `BufferedFsWriter`, drops privileges where implemented, and obtains the reported capacity. It rejects capacities below 64 KiB; a valid lower capacity override can limit the layout.
3. The formatter chooses a filesystem, cluster size, alignment, and geometry using its capacity table. It calculates layout parameters and checks some FAT/exFAT size and cluster constraints.
4. It validates an optional label, writes a single MBR partition, and initializes filesystem metadata.
5. [`BufferedFsWriter`](src/core/buffered_fs_writer.h) buffers sequential writes and zero-fills gaps; its close operation writes remaining buffered data and propagates backend flush and close errors. It is an overwriting writer, not a read-modify-write interface.

Formatting destroys existing data by replacing metadata; it does not securely erase every data sector, and the unified CLI has no separate erase or secure-wipe option. A successful format is not evidence that previous data is unrecoverable. The code also does not verify the formatted filesystem by mounting or reading it back.

## Device safety and enumeration

`sdFormat --list` enumerates devices without writing to them. The enumeration is restricted by design to prevent accidental targeting of fixed drives, internal SSDs, or HDDs. Each platform uses independent hardware-level guardrails:

- **Linux:** Only `mmcblk*` devices are enumerated (not `sda`, `nvme0n1`, etc.), and the kernel MMC device type must report `SD`. This excludes all SATA/NVMe internal drives by name and type.
- **macOS:** Disk Arbitration checks three conditions: the device must be a whole disk, **removable** (internal drives report non-removable), and report the protocol as "Secure Digital" (internal drives do not). All three must pass.
- **Windows:** Only devices on `BusTypeSd` or `BusTypeUsb` buses are detected (not SATA or NVMe). Additionally, mounted volumes are only associated with detected SD cards by device number; a fixed drive has a different device number and cannot match.

This enumeration intentionally excludes some USB card readers and prioritizes preventing confusion between SD cards and fixed storage. Mounted-volume paths are best-effort and require matching detected devices to their mount points; detection failure does not block operation but warns the user.

The enumeration is read-only and does not write to any device. However, **the user is responsible for confirming the device before formatting**. The UI should display device names, capacities, and bus types to enable verification, and formatting should require explicit confirmation.

### Read-only device inspection opens the target read-only and reports its capacity, logical sector size, detected MBR or GPT partition entries, and filesystem signatures at partition starts. It recognizes common FAT, exFAT, NTFS, and ext-family signatures. For FAT and exFAT it also reports sector or cluster sizing when available. It can inspect a raw filesystem image file on platforms whose read-only backend supports regular files.

On macOS, a directory passed to `--info` is resolved through `statfs` to its mounted `/dev/` volume. For a `/dev/disk...` block device, the inspection path is its matching `/dev/rdisk...` character device, validated by device number and opened read-only. This inspects the mounted volume itself; reporting the whole card's partition table requires its whole-disk device path. Non-device-backed mounts are rejected, and raw-device access may require elevated privileges.

This is signature inspection, not filesystem validation: corrupted, unusual, encrypted, or unsupported layouts may be reported as unrecognized, and the tool does not mount filesystems, recover labels, or report health. It cannot reliably identify which program created the filesystem. GPT entries are bounded and parsed for display, but their CRCs are not verified. The mode does not write to the target and cannot be combined with formatting options.

## Speed testing

`sdFormat --test PATH` resolves a listed card to its first mounted partition in partition-number order, warning if multiple locations are mounted. It also accepts a mounted directory directly. If mount discovery is incomplete or the card is not mounted, it fails rather than guessing. It creates a uniquely named 64 MiB file exclusively in the selected directory, writes block-specific deterministic data, flushes it, reads it back and verifies it, and removes it. Linux uses `O_DIRECT`, macOS uses `F_NOCACHE`, and Windows uses `FILE_FLAG_NO_BUFFERING`; errors requesting uncached I/O are reported rather than silently falling back. Timed writes include flush, while progress reporting, pattern generation, and read verification are excluded from the respective I/O measurements. Filesystems or storage hardware may still cache data. Cleanup is attempted on errors, but an interrupted process or cleanup failure may leave the test file behind.

### Audio suitability assessment

Beyond sequential throughput, the speed test measures **read latency for 4 KiB blocks**—the actual size used in polyphonic audio streaming. This addresses a critical gap in traditional SD card speed tests: a card can achieve excellent sequential throughput (e.g., 100+ MB/s) while exhibiting intermittent high-latency individual reads that cause audio buffer underruns.

**The problem:** Audio systems typically buffer 2–4 small audio frames (each ~3 ms at 44.1 kHz) in RAM before playback. A single disk read exceeding the available buffer time causes an audible glitch. With polyphonic playback (multiple simultaneous audio streams), each stream competes for the same read bandwidth, reducing the effective buffer margin per stream.

**The 23 millisecond threshold:** This project uses ~23 ms as a margin-of-safety threshold based on:
1. Typical audio buffer depth (128 frames @ 44.1 kHz ≈ 2.9 ms per buffer)
2. Two buffer fills to handle worst-case timing (≈5.8 ms)
3. System scheduling and interrupt latency (≈1–2 ms)
4. Conservative margin for polyphonic load ≈15 ms

A single 4 KiB read exceeding this threshold starves one or more audio streams and causes an audible skip or glitch. Even if most reads are fast, a single outlier can ruin playback.

**Measurement approach:** The test performs four complete passes through the 64 MiB file, reading 4 KiB blocks sequentially. This exercises:
- Flash controller behavior under sustained load
- Wear-leveling and garbage-collection effects (later passes may be slower)
- Real latency distribution, not just sequential throughput

**Interpreting results:** The test reports per-read latencies as:
- **Min:** Best-case read time (not predictive of typical performance)
- **P50 (median):** Typical read time; cards with high P50 are unsuitable regardless of P95
- **P95:** 95th percentile; occasional slow reads; acceptable only if well under 23 ms
- **P99:** 99th percentile; outliers; should be under 23 ms, ideally under 15 ms
- **Max:** Worst-case read; can indicate controller stalls or garbage collection

A card suitable for glitch-free polyphonic audio typically has:
- **P50 < 5 ms** (most reads are fast)
- **P95 < 15 ms** (occasional slower reads are still safe)
- **P99 < 23 ms** (even worst-case outliers stay within margin)

Cards with P95 or P99 near or exceeding 23 ms are likely to glitch during polyphonic playback, depending on voice count and system scheduling.

**Further reading:** Robertsonics has documented real-world measurements and card recommendations:
- [Latency and microSD cards](https://www.robertsonics.com/blog/2021/03/26/latency-and-microsd-cards) — Early analysis and examples of cards that fail latency tests
- [microSD Cards for Audio (2024)](https://www.robertsonics.com/blog/microsd-cards-for-audio-2024) — Updated guidance and specific card testing
- [microSD Cards for Audio](https://www.robertsonics.com/microsd-cards-for-audio) — Comprehensive recommendations and use-case discussion



## Capacity and alignment policy

[`getFormatParams`](src/core/format.cpp) selects the following defaults. Limits are inclusive and use binary units. Alignment is a layout boundary, not a measured card erase-block size; cluster size and alignment are distinct.

| Capacity up to | Filesystem | Cluster size | Alignment |
| --- | --- | --- | --- |
| 8 MiB | FAT12 | 8 KiB | 8 KiB |
| 64 MiB | FAT12 | 16 KiB | 16 KiB |
| 256 MiB | FAT16 | 16 KiB | 32 KiB |
| 1 GiB | FAT16 | 16 KiB | 64 KiB |
| 2 GiB | FAT16 | 32 KiB | 64 KiB |
| 32 GiB | FAT32 | 32 KiB | 4 MiB |
| 128 GiB | exFAT | 128 KiB | 16 MiB |
| 512 GiB | exFAT | 256 KiB | 32 MiB |
| 2 TiB | exFAT | 512 KiB | 64 MiB |

The table does not support capacities above 2 TiB, so SDUC-sized cards are not supported. A capacity override can restrict the size used for formatting, but does not add SDUC support or establish its compatibility.

The layout code attempts to align important filesystem regions to these boundaries. It does not interrogate the card's actual erase geometry, so it cannot guarantee alignment with physical flash or a particular performance or lifespan improvement. FAT12/16 chooses a partition start that aligns the data area; FAT32 aligns the partition and filesystem-area sizes. exFAT places its partition and cluster heap at offsets derived from the alignment. See [`fat.cpp`](src/core/fat.cpp) and [`exfat.cpp`](src/core/exfat.cpp).

`--force-fat32` overrides the default exFAT choice for larger cards. This deviates from the association's SDXC filesystem association and may reduce compatibility. Normally, clusters are capped at 64 KiB in this mode. `--big-clusters` instead increases the filesystem logical sector size to permit larger clusters; some FAT drivers may not support such volumes. Neither option should be treated as SDXC conformance.

## On-disk structures

- **Partitioning:** [`mbr.cpp`](src/core/mbr.cpp) creates an MBR with one inactive partition, a filesystem-dependent partition type, start and length, and boot signature.
- **FAT12/16/32:** [`fat.cpp`](src/core/fat.cpp) calculates a reserved area, two FATs, and a root directory; it writes the boot sector and initializes the FATs. FAT32 also writes FSInfo and backup boot-sector information.
- **exFAT:** [`exfat.cpp`](src/core/exfat.cpp) writes main and backup boot regions and checksums, one FAT, an allocation bitmap, an up-case table, and root-directory entries. It derives an OEM flash parameter from the selected alignment instead of preserving parameters from an existing volume; the source marks preservation as unfinished.
- **Labels:** [`vol_label.cpp`](src/core/vol_label.cpp) validates labels using different FAT and exFAT rules. FAT labels are converted to CP850; exFAT labels are encoded as UTF-16. The code limits labels to 11 characters or UTF-16 code units as appropriate.

These are descriptions of code paths, not proof that all fields or corner cases satisfy the relevant filesystem or SD specifications.

## Build requirements and language features

The unified codebase targets **C++17**, which provides essential features like:

- **C++17 `constexpr if`** for compile-time type dispatch in utility functions
- **C++17 `enable_if_t` and type traits** for compile-time type checking and constraints
- **C++17 Structured bindings** and **fold expressions** where beneficial
- **Standard library support** across Linux, Windows (7+), and macOS

The codebase avoids C++20-specific features (concepts, `<bit>` module, etc.) to maintain broad compatibility with older compilers and runtime libraries, particularly on Windows 7. Bit manipulation uses compiler builtins (`__builtin_clz`, `__builtin_ctz`, etc.) with SFINAE-based dispatch for type safety.

## Platform behavior and limitations

The active formatter uses the `BlockDev` interface in [`src/core/blockdev.h`](src/core/blockdev.h), with platform-specific implementations selected by CMake. The separate proposed interfaces in [`src/platform/`](src/platform/) are not yet wired in.

| Target | Current implementation | Important limitations |
| --- | --- | --- |
| Linux | Uses `lsblk` to screen devices, exclusive open, block-device ioctls, and positioned I/O. | Device screening and exclusive open do not establish complete safety. |
| Windows | Opens a device with Win32 APIs and queries disk geometry. | The backend does not verify removable media or lock volumes before writing. |
| macOS | Claims the selected removable SD card through Disk Arbitration, refuses mount requests for it while formatting, checks mount status and 512-byte sectors, and checks its I/O Registry identity. With `--unmount`, it unmounts the claimed card before opening it. | Disk Arbitration is cooperative; the safeguards and device-removal races still require hardware validation. |

The core assumes 512-byte physical sectors. Platform-specific build, privilege, I/O, flush, mounted-volume, and error-handling behavior needs further validation before hardware use.

## Verification still needed

The current tests cover a type-size smoke check, CLI help and option handling, read-only inspection of a synthetic MBR/FAT16 image, and a small speed-test file. The following work is needed before claiming correctness or compliance:

- Build and test the unified project on each supported toolchain and OS.
- Compare FAT and exFAT output with known-good fixtures and filesystem validators across capacity boundaries and optional modes.
- Check relevant SD File System Specification requirements, including protected-area handling and OEM parameters, against the implementation.
- Test mounted-device protection, device identification, and error paths on each platform.
- Perform controlled read/write and interoperability tests on disposable SD cards and representative readers. CI does not substitute for these tests.

The legacy Linux README reports comparisons with the official formatter for some card sizes and records known differences; those historical observations do not validate the current unified code. See [`legacy/sdFormatLinux/README.md`](legacy/sdFormatLinux/README.md).
