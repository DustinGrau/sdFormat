# Remaining work

Current usage and build instructions are in the [README](README.md); implementation details and verification gaps are in [TECHNICAL.md](TECHNICAL.md).

## Platform safety and validation

- Validate device identification, mounted-volume protection, privilege handling, and error paths on Linux, Windows, and macOS.
- Compare FAT and exFAT output with known-good fixtures and filesystem validators, including capacity boundaries and optional modes. Compare with legacy output where appropriate.
- Perform controlled read/write and interoperability tests on disposable SD cards and representative readers. Validate macOS on Intel and Apple silicon.
- Review the applicable SD specifications, including protected-area handling and OEM parameters.

## GUI

- Add formatting on Linux and Windows with appropriate device and mounted-volume safeguards.
- Provide automatic privilege elevation for operations that require it.
- Validate the GUI and its error handling on all three platforms.

## Distribution and releases

- Package the GUI and matching CLI together for each supported OS and architecture without requiring users to install Python or GUI libraries. Keep the CLI as a separate neighboring executable and include any required platform support files.
- Select and pin a GUI packager. Test packages on their target platforms, including startup without a separate Python installation and CLI paths containing spaces.
- Automate binary releases on version tags and produce a universal macOS binary.
- Verify signing and notarization requirements, Qt licensing obligations, and Linux runtime compatibility.
