# AArch64 runner integration (VM Manager 0.0.10)

VM Manager now offers `aarch64` as an architecture and an optional machine icon. The machine INI stores `architecture=aarch64` in `[machine]`. Start builds `aarch64-runx --machine "<machine.ini>" --run`, consistent with the other VM Manager runner commands.

**Compatibility warning (verified 2026-11-04):** `O:\aarch64\vm\aarch64-runx.c` currently expects exactly one positional `ROM.bin` argument and does not accept `--machine` or `--run`. Consequently, VM Manager's new Start command is wired but is not yet compatible with that runner implementation. Updating the AArch64 runner's CLI and machine INI loading is a separate task. VM Manager does not modify the AArch64 emulator.

Build: `make`. Configuration regression tests: `make test-config`. The install target still installs only `vm-manager.exe`.
