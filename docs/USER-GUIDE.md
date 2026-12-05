# VM Manager user guide

Install the desired emulator separately and make its executable available on PATH. Launch `vm-manager.exe`, create or select a machine definition, configure its hardware and emulator, then launch the machine.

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

