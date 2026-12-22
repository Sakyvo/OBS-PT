# Build Output Contract

All project-controlled generated output lives under the project-root `.target/`.
No legacy roots (`build/`, `target/`, `dist/`, `out/`) exist or may be created.

## Product and build identity

The product version is `X.Y.Z`. An optional `+N` suffix is a build identifier
only: it does not change release ordering or updater comparison. Keep the
product version in updater inputs, installer `DisplayVersion`, release/tag
identity, and Windows numeric version resources. Show the full build identity
in About, runtime version strings, installer filename and window title, and
Windows file-version string metadata. A build identifier must not make the
updater treat a build as newer than the same product version.

## Subtrees

- `.target/` (root) — CMake/VS2022 build tree (`cmake -B .target`), including
  `rundir/RelWithDebInfo/` with the runnable unpacked build.
- `.target/_pkg/OBS-PT/` — staging root refreshed from `rundir` plus the
  shipped `UI/data/obspt-defaults/` tree (see `.docs/obspt-bootstrap.md` §4).
- `!delivery/installer/OBS-PT-<version>-Installer.exe` — NSIS installer output
  (`OutFile` in `UI/installer/obspt-setup.nsi`). The current release sits here;
  `OBS-PT-1.1.0-Installer.exe` is retained deliberately as a prior-release
  reference and must not be removed by a layout-convergence pass.
- `.target/Testing/` (including capture integration logs and windowless test peers), per-test binaries — validation evidence; keep only the
  latest run per issue, clean at batch wrap-up.
- `.target/_history/OBS-PT-<version>/` — complete prior app trees that are not the rollback for the currently accepted app. Keep the whole tree and its provenance here; never overwrite it during app refresh. Historical trees are moved here only after their own product version is verified from the primary executable and their complete file manifest has been compared across the move.
- `.target/_amf-sdk/` — staged AMF SDK headers (stable build input cache).
- `.target/_vcam32/` — the separate Win32 virtual-camera-filter build tree.
  Its DLL is a **manual** copy into staging and is guarded at package time:
  `makensis` refuses to build when `obs-virtualcam-module32.dll` is not in
  staging, because the installer registers both architectures.

## Release/package entry

`cmake --install .target --config RelWithDebInfo --prefix .target/_pkg/OBS-PT`,
then copy the Win32 virtual-camera module in from `.target/_vcam32/`, then
exactly one `makensis.exe UI/installer/obspt-setup.nsi` (verify no prior
makensis process; wait for normal exit; then `7z t`, SHA-256, timestamp, file
count, and a real launch to the `OBS-PT <version> 安装` window).

## Primary form and entry

The installer EXE above is the form delivered to downstream users. The
day-to-day runnable form on this machine is `!delivery/app/`, refreshed from the
same staging root. To compare the two, unpack the installer (`7z x`) and check
that its `bin/OBS-PT.exe` matches the staging `bin/OBS-PT.exe` byte-for-byte —
they are built from one staging root, and the fresh-install `[BasicWindow]
DockState` equals the shipped template byte-for-byte.

The tree is flat (`bin/`, not `bin/64bit/`) — issue 049 removed the 64-bit
subdirectory, and `libobs`/`window-basic-main.cpp` resolve modules from `/bin`
and `../obs-plugins`.

## Refresh points

Any change affecting an EXE or plugin DLL: after build verification, refresh
staging AND the installer (AGENTS.md 常驻法则). Packaging runs with
`BUILD_TESTS=OFF` so test plugins never enter staging.

## Build-input set

`UI/`, `libobs/`, `libobs-*/`, `plugins/`, `cmake/`, `CMakeLists.txt`,
`deps2019/`, `C:/Qt/5.15.2/msvc2019_64` (external), NSIS script. Provenance is
recorded per candidate via installer timestamp + SHA-256 + `7z t` file count.

## Budget / shortcut

No budget override: default thresholds apply (report at ≥20 GiB, approval for
second full cache at ≥50 GiB).
Shortcut `K:/Projects/distribution/OBS-PT.lnk` points at the project's
`!delivery/` folder.


## Candidate/public-release applicability

Both modes are supported explicitly. CMake uses `OBSPT_BUILD_MODE=candidate|public-release`
(default candidate), NSIS uses `/DBUILD_MODE=...`, and refresh uses `-BuildMode ...`.
The authoritative base is OBS_VERSION_OVERRIDE=1.3.0; OBS_BUILD_IDENTIFIER=+16
retains deliveryRevision 16. Candidate projects 1.3.0+16; public-release projects
1.3.0 on About/runtime/PE FileVersion/installer filename and title. Numeric PE
versions remain 1.3.0.0; plugin compatibility identities remain independent.
See K:/Projects/.docs/spec/release-version-modes.md.

Public GitHub release: Sakyvo/OBS-PT, tag 1.3.0, title OBS-PT 1.3.0,
asset OBS-PT-1.3.0-Installer.exe. Existing updater consumes stable GitHub latest.
Publishing requires review of the exact source commit, tag movement, asset hash
and bilingual notes. Candidate installers remain alongside public installers.
Receipt retains baseVersion, deliveryRevision, buildMode, sourceCommit, input
fingerprint and hashes, with previous candidate receipt in history.
User confirmed local startup/recording/Stats acceptance for this release;
repeated app foreground checks are skipped, without claiming the previous
automated graphics initialization failure was fixed. Performance and untested
hardware remain unverified.