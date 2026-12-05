# Building VM Manager

VM Manager is a Windows application built with MinGW-w64 GCC and GNU Make. Use a Windows command prompt with the tools on PATH.

```bat
make
make test-config
make install
```

The executable is `bin/vm-manager.exe`. The default install location is `%USERPROFILE%\.local\bin\vm-manager.exe`.

GitHub Actions builds and tests pushes and pull requests. Development artifacts are available from the [Windows build workflow](https://github.com/tlh45342/vm-manager/actions/workflows/windows-build.yml).

## Publishing a release

Ensure the version in the Makefile and `src/main.c` agrees. Commit the changes, then create and push an annotated tag matching the version, for example `v0.0.14`. The Windows workflow validates the tag, builds and tests the application, and publishes a ZIP archive to GitHub Releases.
