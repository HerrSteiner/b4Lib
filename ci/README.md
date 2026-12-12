# Manual builds for b4Lib

## Setup

Copy `.github/workflows/build.yml` and `ci/` into the repository root. Commit and
push them to `main`. The workflow will not run automatically, even on pushes
or tags. It has read-only repository permissions and requires no secrets.

From the GitHub Actions tab choose **Build b4Lib → Run workflow**, select a
branch, and optionally enter a Deken version (e.g. `0.1.0`). Leave that blank
for ordinary development builds. Workflow dispatch must be present on the
repository's default branch before it can be triggered.

Equivalent commands (with GitHub CLI installed and authenticated):

```sh
gh workflow run build.yml --ref main
gh workflow run build.yml --ref main -f package_version=0.1.0
gh run list --workflow build.yml
gh run watch RUN_ID
gh run download RUN_ID --dir artifacts
```

Download individual artifacts from the run's **Artifacts** section, or all
of them with `gh run download`. Each architecture artifact contains a top-level
`b4Lib/` directory. Extract/copy that directory into a parent on Pd's search
path (not the contents alone). Only one architecture package is needed.
Artifacts expire after 30 days; save release candidates separately.

## Targets and runtime tests

| Target | Runner / compiler | Runtime testing |
| --- | --- | --- |
| linux-amd64 | Ubuntu 22.04 / GCC | Headless Pd compiled from the pinned SDK |
| linux-arm64 | Ubuntu 22.04 / aarch64-linux-gnu GCC | Binary format verification |
| linux-armv7 | Ubuntu 22.04 / arm-linux-gnueabihf GCC | ELF ARM hard-float verification |
| windows-amd64 | Ubuntu 22.04 / x86_64-w64-mingw32 GCC | PE binary format verification |
| macos-universal | macOS 15 ARM64 / Apple Clang | Both slices verified with lipo; native ARM64 headless Pd tests |

All binaries are for ordinary single-precision Pd (32-bit floats); this is
independent of CPU bitness. macOS deployment target is 11.0. Linux cross builds
use Ubuntu 22.04's toolchain to keep the libc baseline older than Debian 12 /
Raspberry Pi OS Bookworm. This is not a guarantee of compatibility with every
older distro. ARMv7 is for Pi 2/3/4-class hardware with 32-bit hard-float userland,
not the original Pi or Pi Zero. Use ARM64 for 64-bit userland (e.g. `getconf LONG_BIT`).

The SDK is pinned to official Pd 0.56-2. The Windows linker uses the actual
`pd.dll` from the official 64-bit portable distribution. Each module uses its
checked-in pd-lib-builder if available, or a copy of the fetched v0.7.0 release.
`BUILD.json` records commit, target, compiler, SDK and builder hashes and test
results. GitHub runner images and system packages are not pinned to exact
revisions, so this is not a bit-for-bit reproducible build.

## Add another external

Give each external its own immediate subdirectory of the repository, with
`Makefile` and source. The build discovers such directories (excluding
`abstractions`, `ci`, `dist`, and `pd-lib-builder`). A conventional Makefile:

```make
lib.name = myobject
class.sources = myobject.c
datafiles = myobject-help.pd README.md
PDLIBBUILDER_DIR ?= pd-lib-builder
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder
```

Each module must support `make clean`, `make all` and `make install` using
pd-lib-builder's `PDLIBDIR` installation convention. Each module's installed
library directory is merged into a common b4Lib namespace. Identical files are
allowed; conflicting files abort the build. Module README and LICENSE files
are renamed to include the module name. Checked-in files from `abstractions/`
are merged relative to that directory, preserving deliberate subdirectories
and supporting data; hidden files and compiled binaries there are ignored.
Do not put unrelated buildable projects in top-level directories.

No existing source or `prebuilt/` binaries are overwritten. Missing per-module
builder directories are populated in the disposable checkout. A fresh checkout
is recommended for local use. The default destination is `dist/b4Lib/`;
remove an earlier `dist/` or use `--output` before rebuilding locally.

The script passes `optimization.flags=-O2` to avoid pd-lib-builder's default
`-ffast-math` changing non-finite float behavior in textmorph and rhythm. On
macOS it passes `cflags=-mmacosx-version-min=11.0` and `arch=x86_64 arm64`. For a
future module needing custom cflags, dependencies, or more tests, extend the
script or workflow accordingly. The existing textmorph `tests/check.py` runs
against native Pd; rhythm's `make test` and `tests/smoke.pd` (including expected
outlet values) run when rhythm is present. `tests/check.py`, `tests/test_core.c`
(with a `make test` target), and `tests/smoke.pd` (must quit Pd) are conventions
for future modules. Cross builds do not execute foreign binaries. Windows,
Intel Mac and physical Raspberry Pi runtime verification remain manual.

Local example (native Linux, after installing the official headers, builder,
and matching Pd runtime):

```sh
export PDINCLUDEDIR=/absolute/path/to/pd/src
export PDLIBBUILDER_DIR=/absolute/path/to/pd-lib-builder
export PD=/absolute/path/to/pd
python3 ci/build.py --target linux-amd64
```

On macOS, use `--target macos-universal` with Apple Clang and an appropriate Pd
SDK/runtime. Cross targets additionally require their specific cross compiler;
Windows requires `PDBINDIR` containing the corresponding official `pd.dll`.

## Optional Deken packaging

When `package_version` is set and all five builds pass, the optional job uses
Deken 0.10.22 to create architecture-specific `.dek` archives and whatever
metadata/checksum files Deken generates. It checks the detected architecture
(including both macOS slices). The generated `b4Lib-deken-packages` artifact
is intended for manual inspection and upload. No account credentials, tag,
GitHub release, or Deken upload are created by this workflow. Deken source-only
packages and automated publishing are deliberately deferred. Use a unique
release version rather than publishing multiple different builds under one
version. See https://deken.readthedocs.io/latest/cmdline/.
