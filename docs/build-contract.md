# VM Manager — Build and Version Contract

## 1. Version identity

The application version consists of three non-negative integers: major, minor and patch. A separate positive integer identifies the build.

The canonical human-readable application title is:

```text
VM Manager 0.0.26 (build 1)
```

Do not prefix the version with `v`. Do not zero-pad the build number. Keep the build number separate from the three-part release version.

## 2. Version progression

- Major: significant architectural changes.
- Minor: new capabilities.
- Patch: incremental development and fixes.
- Build: increment independently for each new application build. Do not reset it when major, minor or patch changes.

The initial adoption point is version 0.0.26, build 1. Example progression:

```text
0.0.26 (build 1)
0.0.26 (build 2)
0.0.26 (build 3)
0.0.27 (build 4)
```

## 3. Build system requirements

Maintain one authoritative source for the release version and build number. Derive the application title and build information from it rather than maintaining independent literals in C source and Makefile.

A new application build must receive the next build number. A no-op make invocation or installation of an already-built executable must not increment the build number. Preserve the identity of the executable when copying or distributing it.

Recommended implementation: serialize build-number allocation and persist it across clean builds. Failed builds may consume a number; never reuse an allocated number. Coordinate local and CI builds before claiming globally unique build numbers.

## 4. Verification

Before declaring a build ready, verify the displayed version/build against build metadata, run configuration regression tests, and confirm that the installed executable matches the built executable. Report failures or unverified checks explicitly.

## 5. Scope

This contract applies to VM Manager. It does not impose a version scheme on Smelter runners, vmctl, or other independent projects. Existing release tags are not retroactively renamed.

The contract records the agreed convention; build-system enforcement begins with the 0.0.26 implementation. The allocation and CI coordination details above are implementation recommendations, not existing functionality.
