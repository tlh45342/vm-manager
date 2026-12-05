# VM Manager

[![Windows build](https://github.com/tlh45342/vm-manager/actions/workflows/windows-build.yml/badge.svg)](https://github.com/tlh45342/vm-manager/actions/workflows/windows-build.yml)

Windows GUI machine launcher for native T32, ARM7, AArch64, and x86 virtual machines,
with QEMU support for x86 (i386) and x86-64 guests.

Machine definitions live in `%USERPROFILE%\.vmmanager\machines\*.ini`.

VM Manager is now a standalone project.  Its machine-definition parser is owned by
this repository in `src/machine_config.c` and `src/machine_config.h`; it no longer
depends on a machine-config directory in T32 or another VM repository.

Architecture runners:

- `t32` -> `t32-runx --machine <definition.ini> --run`
- `arm7` -> `arm7-runx --machine <definition.ini> --run`
- `aarch64` -> `aarch64-runx --machine <definition.ini> --run`
- `x86` -> `x86-runx --machine <definition.ini> --run`

`--machine` loads/configures the selected VM definition. `--run` tells the runner
to begin execution after successful initialization.

## QEMU support

Select **QEMU** on the Emulator page to launch a PC-compatible virtual machine
using `qemu-system-i386` or `qemu-system-x86_64`. QEMU must be installed and
its executable available to VM Manager.

The initial QEMU profile supports:

- x86 and x86-64 guest architectures.
- Configurable memory and CPU count.
- IDE hard disks and CD-ROM ISO images.
- Disk image format selection inferred from the file extension.
- Optional snapshot, no-reboot and no-shutdown settings.

Existing machine definitions default to the native emulator. QEMU networking
is currently disabled; floppy, custom BIOS and video mapping are not yet
supported by the QEMU profile.

See [QEMU integration notes](docs/qemu-0.0.13.md) for additional details.

## Automated Windows builds

GitHub Actions builds VM Manager on Windows. Download the
`vm-manager-windows-x64` artifact from a successful [workflow run](https://github.com/tlh45342/vm-manager/actions/workflows/windows-build.yml).

## Build

    make

## Install

    make install

The default install location is `%USERPROFILE%\.local\bin\vm-manager.exe`.

## License

Released under the **MIT License**. See [LICENSE](LICENSE) for the complete license text.

## Author

Thomas Hamilton
