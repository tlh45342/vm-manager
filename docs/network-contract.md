# Network configuration contract — VM Manager 0.0.8

A VM NIC has a human-friendly `network` name and a numeric 24-bit `vni`. Names are descriptive metadata, not unique keys or security boundaries. The VNI is meaningful only in the context of the network fabric / Switchyard endpoint. Valid VNI range is 0..16777215; 0 is the legacy, unsegmented setting.

Machine definitions are stored under `%USERPROFILE%\.vmmanager\machines\*.ini`. The `[nic0]` section includes `network`, `vni`, `model`, `mac`, `transport`, `remote`, `dstport`, `connected`. The older `[network]` section is retained for existing runners.

**Current limitation:** Switchyard does not enforce VNI separation. Two VMs with different VNIs may still share an effective Layer-2 network today. No isolation or tenant security is implied by these fields.

Future phases may introduce fabric-aware network catalogs, tenant namespaces, policy checks, and an API. None is required for this release. VM Manager remains a single-executable product; the existing `make install` installs only `vm-manager.exe`.
