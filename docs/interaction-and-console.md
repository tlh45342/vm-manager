# VM Manager interaction and console-only definitions

Status: proposed development contract following 0.0.16.

## Mouse and keyboard conventions

| Input | Action |
|---|---|
| Single click | Select machine |
| Click, hold and drag | Reorder machine with insertion indicator |
| Double click | View existing console |
| Right click | Machine context menu |
| Insert | New machine definition |
| Delete | Delete selected definition after confirmation |
| Alt+Enter | Machine settings |
| Ctrl+Up / Ctrl+Down | Move selected machine up / down |
| F5 | Refresh machine status |

Persist ordering in order.txt, retain selection, and allow cancellation without changes.
Keep menu-based ordering for keyboard accessibility. Delete never removes attached disks.
Block deletion of known-running managed machines. Unknown status must not be represented as stopped.

## Emulator and host

Smelter (engine=native), QEMU (engine=qemu), and None (engine=none).
XCP-ng and ESXi remain disabled placeholders. TCG remains experimental.
Host mode is local or remote, with hostname/IP for remote connections.
Keep management address, VNC listener bind address and client connection endpoint distinct.

## Console-only definitions

Engine None describes an externally managed console endpoint, including physical machines.
Require name, host and enabled VNC port for View; do not require guest architecture, BIOS, CPU, memory or disks.
Disable Start and Stop. View connects to an existing console and never launches a VM.
Hide or disable irrelevant hardware settings without silently discarding existing values.
Deleting a console-only entry removes only the local definition.

Proposed INI example:

    [machine]
    name=Remote Linux console

    [emulator]
    engine=none

    [host]
    mode=remote
    address=192.168.1.100

    [vnc]
    enabled=true
    port=5901

For managed VMs, default the VNC listener to loopback and warn about non-loopback exposure.
For console-only entries, VNC enabled means a client connection is configured, not a request to start a server.
Validate ports 1-65535. Do not store credentials in INI files.
An accessible VNC endpoint does not establish VM power state.
Unauthenticated VNC must be restricted to trusted connections or secure tunnels.

## Implementation sequence

1. Preserve unknown INI sections and keys; add host and VNC round-trip tests.
2. Add None engine, host and console controls, and enforce launch restrictions.
3. Add keyboard shortcuts, context menu and persistent drag ordering.
4. Connect View to a standalone VNC viewer; native viewer is a separate development effort.
5. Add reliable backend-specific status discovery and green/stopped-gray/unknown-amber indicators.

These are proposed requirements, not a claim of implemented functionality.
