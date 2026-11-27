# VM Manager 0.0.4 - Hardware Settings Phase 1

This phase changes the settings architecture without changing virtual hardware behavior.

- Settings is now a two-pane hardware editor.
- The left pane contains CPU, Memory, Storage, and Network with native GDI-drawn icons.
- Machine name, architecture, machine icon, and BIOS remain machine-level settings.
- `machine-config` now has CPU count plus storage/NIC collection structures.
- Existing IDE and Switchyard fields remain as a compatibility view so current T32/ARM7/x86 runners continue to consume existing machine files.
- Saved files include `[storageN]` and `[nicN]` descriptions as a migration view while the legacy sections remain authoritative in Phase 1.
- T32 validates `cpus=1`.
- Add Device/Add NIC controls intentionally announce the next phase rather than creating hardware the current runners cannot consume.

## Regression

`make test-config` round-trips the machine configuration and verifies that legacy Disk0/network fields populate the new storage/NIC collections.
