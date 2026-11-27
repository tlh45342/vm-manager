# VM Manager 0.0.7 — storage assumptions

Only installed product: vm-manager.exe. Build with `make`, test with `make test-config`, install with `make install`.

## Current guest storage model
- IDE controller 0 and 1, master/slave each. Four unique IDE slots.
- Each IDE slot is either an HDD (`type=disk`) or optical (`type=cdrom`). The image extension is not the guest device type.
- CD-ROM media is read-only and uses 2048-byte logical blocks in the X86 backend. VM Manager configures attachments only.
- Two independent floppy drives: FD0 and FD1. First-pass indexed representation: `type=floppy`, `bus=floppy`, `controller=0`, `unit=0` or `unit=1`. **X86 runner must confirm this convention before floppy runtime support.**
- The Windows file picker uses ISO filters for optical media, disk image filters for HDD, and floppy image filters for floppy.
- The typed indexed sections `[storage0]` through `[storage7]` are the canonical attachments. No `format`, `readonly`, or `boot_order` keys have been added.

## Compatibility and limits
Legacy `[ide0]` and `[ide1]` sections remain as path-only mirrors for existing runners. They cannot express CD-ROM roles, so updated runners must consume indexed entries. Legacy-only configurations synthesize hard-disk entries; explicit typed entries take precedence.

The first UI pass deliberately keeps four fixed IDE positions and adds per-slot Disk/CD-ROM selectors and two floppy rows, rather than a controller tree. This minimizes UI disruption while establishing the complete schema. A tree can follow once round-trip behavior is proven.

VM Manager does not create images, verify ISO bootability, or implement BIOS/El Torito. The X86 backend owns media handling and boot behavior.

## Regression checks
Run `make test-config`. Verify loading and saving HDD-only legacy configurations, mixed HDD/CD-ROM, FD0/FD1, and repeated save/reopen. Also verify changing the device role does not silently convert it back to HDD.
