# Distribution matrix evidence

Status: all four target distributions PASSED on 2026-11-01. That run predates
the Phase 8 worker privilege drop and does not reproduce on the current tree
from a root container — see "Re-run after the worker privilege drop" below,
which records the failure, the harness fix, and the one distribution re-run
afterwards. This document is the evidence record for the Phase 9 claim that the
tree builds and tests on Ubuntu, Debian, Arch, and Fedora, and the decision
record for what the matrix does and does not establish.

Reproduce with:

```
scripts/check-distro-build.sh
```

The script builds in `ubuntu:26.04`, `debian:trixie`, `archlinux:latest`, and
`fedora:latest` in turn. Each container gets that distribution's build
toolchain, Qt 6 development packages, and its packaged TSK and libewf, then
runs `cargo test --workspace`, `cargo clippy --workspace --all-targets --
-D warnings`, `cmake -G Ninja -S apps/desktop -B /work/build`,
`cmake --build /work/build`, and `ctest --test-dir /work/build
--output-on-failure`.
Logs are written to `packaging/build/distro/` (git-ignored).

## Result

| Distribution | `cargo test --workspace` | `cmake configure apps/desktop` | Log |
|---|---|---|---|
| `ubuntu:26.04` | 70 suites, 182 passed, 0 failed | exit 0 | `ubuntu_26.04.log` |
| `debian:trixie` | 70 suites, 182 passed, 0 failed | exit 0 | `debian_trixie.log` |
| `archlinux:latest` | 70 suites, 182 passed, 0 failed | exit 0 | `archlinux_latest.log` |
| `fedora:latest` | 70 suites, 182 passed, 0 failed | exit 0 | `fedora_latest.log` |

The counts are identical to the reference host, so no distribution needed a
test skipped, a feature disabled, or a package substituted.

## Native library versions

The matrix is also the measurement of which TSK and libewf each distribution
actually ships, because the tree links both.

| Distribution | TSK | libewf | rustc |
|---|---|---|---|
| `ubuntu:26.04` | `libtsk-dev 4.12.1+dfsg-3build1` | `libewf-dev 20140816-2build1` | 1.93.1 |
| `debian:trixie` | `libtsk-dev 4.12.1+dfsg-3` | `libewf-dev 20140816-1+b1` | 1.93.1 |
| `archlinux:latest` | `sleuthkit 4.15.0-1` | `libewf 20140816-1` | 1.93.1 |
| `fedora:latest` | `sleuthkit-devel 4.15.0-2.fc44` | `libewf-devel 20140608-33.fc44` | 1.93.1 |

Two facts fall out, and both are decisions this matrix was run to support.

**TSK differs by a minor series.** Debian and Ubuntu carry the 4.12 line;
Arch and Fedora carry 4.15. The suite passes on both, which is the evidence
that the partition and filesystem code does not depend on a behavior that
changed between them. A future failure that appears on only one side of this
divide should be read as a TSK version difference first, not as a packaging
problem — that is what the split looks like here.

**libewf is the same legacy line everywhere.** Every distribution packages
20140816 or older (Fedora is 20140608), which is `README.md`'s claim under
"E01 acquisition requires a pinned, tested build of libewf" — the distribution
packages are old, and the pinned build is the supported path for E01 work. The
matrix is independent confirmation of that sentence: it is not one
distribution lagging, it is all four.

## Re-run after the worker privilege drop (2026-12-10)

`scripts/check-distro-build.sh --image ubuntu:26.04` was re-run on a macOS host
driving Docker, and failed on the first attempt:

```
test result: FAILED. 18 passed; 4 failed
  acquisition_job_writes_reports_and_verification_job_verifies_output
  directory_extraction_job_writes_reports
  ewf_acquisition_and_verification_run_through_the_parser_worker
  preview_and_extraction_jobs_return_bounded_results
  "message":"Io: unable to create staging directory: Permission denied (os error 13)"
```

The cause is the worker's privilege drop, not the code under test.
`worker-sandbox` drops to an unprivileged identity only when the worker starts
as root (SEC-009); the container's default user is root, so the dropped worker
was handed a root-owned `/work` staging directory and every job that creates
one failed with `EACCES` before parsing. The 2026-11-01 matrix run predates that
control, which is why it passed.

Two harness defects were fixed in `scripts/check-distro-build.sh`:

- The in-container check now runs as an unprivileged `ofi` user created in the
  image, with the Rust install under `/opt/ofi` and `sbin` on `PATH` (the
  fixture helpers shell out to `mke2fs` and `debugfs`). `su -` alone was not
  enough: a login shell's default `PATH` omits `/usr/sbin`, and all 13
  `extraction` tests failed with a raw `NotFound` until it was added.
- The 5400 s bound used `timeout`, which is GNU coreutils and absent on macOS.
  It now falls back to `gtimeout` and then to no bound, so a macOS host can run
  the matrix and a hung package manager is still bounded where `timeout` exists.

`packaging/tests/test_packaging_architecture.sh` asserts both properties, so
the root-run regression cannot return silently.

Re-run after the fix:

```
scripts/check-distro-build.sh --image ubuntu:26.04
ubuntu:26.04: PASSED (cargo test, clippy, desktop build, ctest)
```

Debian, Arch, and Fedora were **not** re-run on 2026-12-10. Their 2026-11-01
line in the table above remains the only evidence for those three, and it
carries the same root-container caveat until they are re-run.

### Scope widened to the lints and the Qt suite (2026-12-10)

The matrix used to stop at `cmake -G Ninja`: it configured the Qt application
but never built it or ran its tests, so the QML sources were executed nowhere,
and `cargo clippy` — required by CONTRIBUTING, and impossible to run on the
macOS host because its lints cover Linux-only code — was run nowhere at all.
The in-container check now runs clippy, `cmake --build`, and `ctest`.

The widened run passed on `ubuntu:26.04`:

| Step | Result |
|---|---|
| `cargo test --workspace` | 68 suites, 192 passed, 0 failed |
| `cargo clippy --workspace --all-targets -- -D warnings` | exit 0 |
| `cmake --build /work/build` | exit 0 |
| `ctest --test-dir /work/build` | 4 of 4 passed |

Running those steps for the first time found three defects, all fixed rather
than recorded as known failures:

- `openforensic-imager-tests` constructed a `QApplication` with no
  `QT_QPA_PLATFORM`, so it aborted on any headless host with `could not connect
  to display`. It now runs offscreen like the self-tests.
- The QML suite hardcoded `qmltestrunner` at `/usr/lib/qt6/bin/qmltestrunner`.
  The test now resolves the runner with `find_program` at configure time, and a
  missing runner fails the configure instead of silently removing the test.
- `cargo clippy` failed with `items_after_test_module` in `worker-sandbox` and
  `needless_borrow` in `acquisition`. Both are fixed; neither changed behavior,
  and the affected crates' 31 tests still pass.

`packaging/tests/test_packaging_architecture.sh` asserts the new steps so they
cannot be dropped silently.

## What this establishes

- The workspace builds and its whole test suite passes on the four
  distributions the project claims to support.
- `cargo clippy --workspace --all-targets -- -D warnings` is clean there. It is
  the only place it can run: running the matrix on a macOS host, the lints
  cover Linux-only code that host never compiles.
- The Qt desktop builds against each distribution's Qt 6 without a
  distribution-specific CMake branch, and its test suite — the C++ model tests,
  both offscreen self-tests, and `qmltestrunner` over `ui/qml/tests` — passes
  there.
- The TSK 4.12 / 4.15 split and the uniform legacy libewf are measured, not
  assumed.

## What this does not establish

- **Not a clean-machine test.** Each container installs the build dependencies
  first. A distribution's *runtime* dependencies are exercised by the package
  artifacts, not here; the DEB, AppImage, and Flatpak are checked by
  `scripts/verify-reproducible-packages.sh` and their own artifact tests.
- **No distribution-version coverage beyond the named tags.** `ubuntu:26.04`
  and `debian:trixie` are the current releases at the time of writing;
  `archlinux:latest` and `fedora:latest` are rolling and will drift. A re-run
  that fails should be dated before it is treated as a regression.
- **No arm64 and no VM.** This is x86_64 in a container, not a virtual
  machine, so it says nothing about kernel-version-dependent behavior —
  Landlock, seccomp, and the resource-limit paths are exercised by the host
  suite, not here.
- **The desktop is configured, not built or launched.** `cmake` configure is
  the step the plan names; a full Qt build and a headless launch are not part
  of this matrix.

## Package name differences

Three names differ from the Debian spelling, and getting them wrong is silent:
on Arch a single unknown name makes `pacman` abort the batch with exit 1 while
having already installed the earlier names in it, so a wrong `gdisk`/`fdisk`
dropped most of the set without a clear error.

| Tool | Debian/Ubuntu | Arch | Fedora |
|---|---|---|---|
| `sgdisk`, `sfdisk` | `gdisk`, `util-linux` | `gptfdisk`, `util-linux` | `gdisk`, `util-linux` |
| EWF tools (`ewfacquire`, `ewfverify`) | `libewf-dev` | `libewf` | `libewf-tools` |
| NTFS tools (`mkntfs`, `ntfscp`) | `ntfs-3g` | `ntfsprogs` | `ntfsprogs` |

On Arch, `ntfs-3g` is the driver package and does not contain `mkntfs`;
`ntfsprogs` is the one that does. The test suite shells out to the filesystem
creation tools (`mke2fs`, `debugfs`, `mkfs.vfat`, `mcopy`, `mkntfs`, `ntfscp`,
`mkfs.exfat`) and to `ewfacquire`/`ewfverify`, so a missing name surfaces as a
raw `NotFound` from a fixture rather than as a packaging error — which is why
each name above was verified by installing it and confirming the binary exists,
not by reading documentation.
