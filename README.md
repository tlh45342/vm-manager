# VM Manager

[![Version](https://img.shields.io/github/v/release/tlh45342/vm-manager)](https://github.com/tlh45342/vm-manager/releases/latest)
[![Windows build](https://github.com/tlh45342/vm-manager/actions/workflows/windows-build.yml/badge.svg?branch=main)](https://github.com/tlh45342/vm-manager/actions/workflows/windows-build.yml)
[![License: MIT](https://img.shields.io/github/license/tlh45342/vm-manager)](LICENSE)

Windows graphical virtual machine launcher for native T32, ARM7, AArch64 and x86 emulators, with QEMU support for x86 and x86-64 guests.

## Download

**[Download the latest Windows release](https://github.com/tlh45342/vm-manager/releases/latest)**

The download includes VM Manager, not the emulator executables. Install the desired emulator separately.

## Supported architectures

| Architecture | Native runner | QEMU |
| --- | --- | --- |
| T32 | `t32-runx` | - |
| ARM7 | `arm7-runx` | - |
| AArch64 | `aarch64-runx` | - |
| x86 | `x86-runx` | `qemu-system-i386` |
| x86-64 | - | `qemu-system-x86_64` |

Configure virtual machine memory, processors, storage and hardware through the graphical interface. QEMU supports IDE disks and CD-ROMs, snapshot mode, and optional no-reboot and no-shutdown settings.

## Documentation

- [User guide](docs/USER-GUIDE.md)
- [Building from source](docs/BUILD.md)
- [QEMU integration notes](docs/qemu-0.0.13.md)
- [Development builds](https://github.com/tlh45342/vm-manager/actions)

## License and author

[MIT License](LICENSE) - Thomas Hamilton.
