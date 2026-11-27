# VM Manager 0.0.12: storage controllers and video

Storage page now has **Enable IDE controller** and **Enable FDC controller** checkboxes. Both default on for newly created machines. If disabled, their corresponding `[ide0]`, `[ide1]`, and/or `[storageN]` attachments are omitted from the saved machine INI. When enabled, `[controllers]` contains `ide=yes` and/or `fdc=yes`; disabled controllers have no entry. Existing IDE paths and floppy paths are retained in the editor when toggling until Save. Legacy INI files with `[ide0]`/`[ide1]` remain recognized as IDE-enabled.

A fifth settings page, **Video**, has a monitor icon and a single-choice dropdown: None, PL111, VirtIO-GPU, Motorola MC6845. None omits the `[video]` section; otherwise `[video] controller=<selected value>` is written. This is declarative configuration only; runner implementation must recognize these values before guest video hardware is available.

Validation: `make` and `make test-config` including `tests/test_hardware_012.c`.
