# VM Manager 0.0.11 UI fixes

- Removed the T32-specific processor note from the CPU page. The existing T32 single-CPU validation on Save remains in effect.
- Network page now says `Network adapter 0` and provides an `Enable network adapter` checkbox. The checkbox round-trips through `[nic0] connected=yes/no` without clearing the configured network identity or transport fields. For legacy machine configurations without an indexed NIC, the initial checkbox is checked.
- Fixed the Windows common file-dialog filter separators for IDE disk, CD-ROM, and floppy browse buttons. They previously used literal `\\0` sequences rather than the required C `\0` escapes, so the default filter did not enumerate matching files. This does not change image format support in the runners.
- Build: `make`; regression suite: `make test-config`.
