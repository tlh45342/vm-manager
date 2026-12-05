# VM Manager 0.0.13

Emulator page selects native or qemu. Old INIs default to native. QEMU initial profile is x86/i386 or x86-64, PC machine, memory, CPU count, IDE disks/CD-ROM, format inferred from extension, optional snapshot/no-reboot/no-shutdown. Networking explicitly disabled; floppy, custom BIOS, video mapping, dynamic capabilities and command preview remain pending. Snapshot is opt-in. Up/Down buttons persist absolute machine definition paths in machines/order.txt using temporary file replacement. Drag and drop remains pending. Existing native launch commands unchanged.

Example: select QEMU, x86-64, 128 MB, IDE0 master mem-06-test.vhd, enable snapshot/no-reboot/no-shutdown. Build with make all test-config. GUI and actual guest boot still require validation.
