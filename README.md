# VM Manager 0.0.6

Windows GUI machine launcher for T32, ARM7, and x86 virtual machines.

Machine definitions live in `%USERPROFILE%\.vmmanager\machines\*.ini`.

VM Manager is now a standalone project.  Its machine-definition parser is owned by
this repository in `src/machine_config.c` and `src/machine_config.h`; it no longer
depends on a machine-config directory in T32 or another VM repository.

Architecture runners:

- `t32` -> `t32-runx --machine <definition.ini> --run`
- `arm7` -> `arm7-runx --machine <definition.ini> --run`
- `x86` -> `x86-runx --machine <definition.ini> --run`

`--machine` loads/configures the selected VM definition. `--run` tells the runner
to begin execution after successful initialization.

## Build

    make

## Test

    make test-config

## Install

    make install

The default install location is `%USERPROFILE%\.local\bin\vm-manager.exe`.

## License

Released under the **MIT License**. See [LICENSE](LICENSE) for the complete license text.

## Author

Thomas Hamilton
