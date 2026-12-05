<h3 align="center">textfetch</h3>

<p align="center">
    <strong>
    Another fetch tool for UNIX systems, written just for fun.
    </strong>
</p>
<p align="center">
    <a href="https://github.com/b1sted/textfetch/actions/workflows/tests.yml">
        <img src="https://img.shields.io/github/actions/workflow/status/b1sted/textfetch/tests.yml?style=flat-square&label=Tests%20and%20Linters" alt="CI Status">
    </a>
    <a href="https://github.com/b1sted/textfetch/releases/latest">
        <img src="https://img.shields.io/github/v/release/b1sted/textfetch?style=flat-square&label=Release" alt="Release Version">
    </a>
    <a href="https://packages.basted.dev/#repositories">
      <img src="https://img.shields.io/badge/Repo-basted_packages-3B82F6?style=flat-square" alt="basted packages">
    </a>
    <a href="https://github.com/b1sted/homebrew-tap">
        <img src="https://img.shields.io/badge/Homebrew-b1sted%2Ftap-FBB040?style=flat-square&logo=homebrew&logoColor=white" alt="Homebrew Tap">
    </a>
    <a href="#license">
        <img src="https://img.shields.io/badge/License-MIT-yellow?style=flat-square" alt="License" />
    </a>
</p>
<p align="center">
    <a href="#features">Features</a> •
    <a href="#output">Output</a> •
    <a href="#battery-health">Battery health</a> •
    <a href="#supported-platforms">Supported Platforms</a> •
    <a href="#installation">Installation</a> •
    <a href="#build-and-run">Build and run</a> •
    <a href="#license">License</a>
</p>
<hr>

A minimal, fast system information tool with no third-party dependencies. Designed to cleanly output hardware and software specifications natively using platform interfaces such as `sysfs`, `procfs`, `sysctl`, and IOKit.

<br>
<p align="center">
  <img src=".github/assets/demo.png" alt="textfetch demo" width="600"/>
  <br>
  <em>textfetch v1.3.0 on macOS</em>
</p>
<br>

## Features

- **CPU**: Topology (physical core and logical thread counts), frequency, and model identification.
- **GPU**: Vendor and device detection via DRM/sysfs (Linux), IOKit (macOS), and the system Vulkan driver (Android).
- **Power**: Battery capacity, charging status, health status, and model (on Linux and macOS).
- **Memory & Storage**: RAM/Swap usage and mounted filesystems with usage, size, and filesystem type.
- **Software**: OS/distribution, kernel, uptime, shell, locale, process and thread counts, and device model.
- **Zero bloat**: No third-party dependencies. Written in C99 with POSIX.1-2008 and platform APIs. Android/Termux uses the system Vulkan loader already present on the device.

## Output

A typical Linux run:

```text
basted@RyzenAT
--------------
OS: Arch Linux x86_64
Device: Lenovo ThinkBook 14 G5+ APO 21J1
Kernel: 7.2.14-arch1-1
Uptime: 2 days, 07:01:52
Processes: 566 (2645 threads)
Shell: zsh 5.9.2
Locale: en_US.UTF-8
CPU: AMD Ryzen 7 7840H (8C / 16T) @ 3.801 GHz
GPU: Advanced Micro Devices, Inc. [AMD/ATI] Phoenix1 [0x15BF]
RAM: 12.00 GiB / 27.09 GiB (44%)
Swap: 0.11 GiB / 32.00 GiB (0%)
Disk (/): 147.42 GiB / 240.00 GiB (61%) [btrfs]
Battery (L21M4PD6): 100% (Full, Health: Good)
```

| Field | Description |
| --- | --- |
| `basted@RyzenAT` | Current username and hostname. |
| `OS` | Distribution or operating system, version, and machine architecture. |
| `Device` | System or device model. Omitted when the platform exposes no model name. |
| `Kernel` | Kernel release string. |
| `Uptime` | Time elapsed since boot. |
| `Processes` | Process count and total thread count reported by the kernel; the thread count is omitted when unavailable. When only system-wide data is available, a `Threads` line replaces it. |
| `Shell` | Active interactive shell and version, resolved through the ancestor process chain. Falls back to `$SHELL` when no shell can be identified or queried. |
| `Locale` | Active locale, preferring `LC_ALL`, `LC_CTYPE`, and `LANG`; on macOS CoreFoundation provides the graphical-session fallback. |
| `CPU` | Model, physical cores (`C`), logical threads (`T`), and the highest available frequency. Missing topology or frequency details are omitted. |
| `GPU` | GPU vendor and device name, with the PCI device ID on Linux. Linux names are resolved from `pci.ids`; the vendor falls back to `Generic GPU` when no matching entry is found. |
| `RAM`, `Swap` | Used / total and percentage used. A system without swap shows `Unused`. |
| `Disk (mount)` | Used / total, percentage used, and filesystem type. Each physical filesystem is shown once; pseudo, loop, FUSE, and EROFS mounts are skipped on Linux, and read-only/internal partitions are skipped on Android. |
| `Battery (model)` | Charge percentage, power state, and health label. See [Battery health](#battery-health). |

The `Processes` line includes the total number of threads in parentheses, so it is normally greater than or equal to the process count. If the two samples are inconsistent or the thread counter is unavailable, only the process count is shown. On Linux the thread total comes from the kernel task counter in `/proc/loadavg` (falling back to `sysinfo()` when `/proc` is unrestricted). On Android, `/proc` uses `hidepid` and `/proc/loadavg` is restricted for ordinary apps, so full counters are used only when they are actually readable, for example when `textfetch` runs as root or from an `adb shell`. Otherwise the partial process count is omitted and a separate `Threads` line reports the system-wide task total from `sysinfo()`. Since `sysinfo.procs` is a 16-bit field, a value at its limit is shown as `65535+` rather than as an exact count. On macOS it is the sum of the thread counts reported for each process, with inaccessible processes contributing one thread as a lower bound.

Fields are omitted when the underlying platform API does not expose the data. Run with `--verbose` to print diagnostics explaining why a value could not be read.

On Linux, install `pciutils` or `hwdata` if the `GPU` line falls back to `Generic GPU`; `textfetch` reads `pci.ids` from the standard system locations.

## Battery health

The `Battery` line shows the current charge level, power state, and a health label. Charge and health are different measurements: a battery can be charged to 100% while its health is `Fair` or `Poor`, because health describes how much capacity the battery has left compared with when it was new.

The power state may be `Charging`, `Discharging`, `Full`, `Not Charging`, or `Unknown`, depending on the platform and battery driver. On Linux it is read directly from `sysfs`; on macOS it is derived from IOKit power-source flags.

On Linux, `textfetch` estimates health from the ratio of the current full-charge capacity (`energy_full` or `charge_full`) to the original design capacity (`energy_full_design` or `charge_full_design`):

| Health | Meaning |
| --- | --- |
| `Good` | The battery still holds at least 80% of its design capacity. |
| `Fair` | The battery holds between 60% and 79% of its design capacity. |
| `Poor` | The battery holds less than 60% of its design capacity. |
| `Unknown` | The kernel does not expose the counters needed to estimate health. |

On macOS, the label comes from IOKit's `kIOPSBatteryHealthKey`, so it reflects Apple's own battery health classification.

Linux battery health is an estimate based on the capacity counters exposed by the kernel; firmware or vendor utilities may report a slightly different value.

## Supported Platforms

`textfetch` natively supports the following architectures and operating systems out-of-the-box:

- **macOS**: Intel (x86_64) on Mac OS X 10.7+ (legacy build) or 10.9+ (modern build), and Apple Silicon (ARM64) on macOS 11.0+.
- **Linux**: x86_64, ARM64, ARMv7, and RISC-V 64. CI builds all four and runs native unit tests on x86_64 and ARM64; the full diagnostics workflow covers RISC-V 64.
- **Android**: Termux (`aarch64`, `armv7`, and `x86_64`) and other Android ABIs supported by the NDK.
- **IoT/Embedded**: Builds for the Luckfox Pico Mini; CI produces the binary but does not run tests.

## Installation

The easiest way to install and keep `textfetch` up to date is via the [basted packages repositories](https://packages.basted.dev/#repositories) or Homebrew. Standalone packages and archives are also attached to every [GitHub Release](https://github.com/b1sted/textfetch/releases).

### Homebrew (macOS & Linux)

```bash
brew install b1sted/tap/textfetch
```

The tap tracks the latest stable release and builds it from source for the current platform.

### Linux repositories (`apt`, `dnf`, `pacman`)

All Linux repositories carry native builds for `amd64`, `arm64`, `armv7`, and `riscv64`, signed with the repository key (`packages.basted.dev/gpg.key`).

#### Debian / Ubuntu (`apt`)

Supports Debian 12+, Ubuntu 22.04+, and compatible derivatives:

```bash
curl -fsSL https://packages.basted.dev/gpg.key \
  | sudo gpg --yes --dearmor -o /usr/share/keyrings/basted.gpg

echo "deb [signed-by=/usr/share/keyrings/basted.gpg] \
https://packages.basted.dev/apt stable main" \
  | sudo tee /etc/apt/sources.list.d/basted.list

sudo apt update
sudo apt install textfetch
```

#### Fedora / RHEL (`dnf`)

Supports Fedora, RHEL 9+, and compatible rebuilds:

```bash
sudo tee /etc/yum.repos.d/basted.repo >/dev/null <<'EOF'
[basted]
name=basted packages
baseurl=https://packages.basted.dev/rpm
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=https://packages.basted.dev/gpg.key
EOF

sudo dnf install textfetch
```

#### Arch Linux (`pacman`)

```bash
curl -fsSL https://packages.basted.dev/gpg.key \
  | sudo pacman-key --add -
sudo pacman-key --lsign-key 3DFD8F2C2444ED194636CED66F19EE24A4124218

printf '\n[basted]\nSigLevel = Required DatabaseOptional\n%s\n' \
  'Server = https://packages.basted.dev/arch/$arch' \
  | sudo tee -a /etc/pacman.conf >/dev/null

sudo pacman -Syu
sudo pacman -S textfetch
```

<details>
<summary>Manual installation from GitHub Release packages (.deb / .rpm / .pkg.tar.zst)</summary>

Download the package for your distribution and architecture from the [GitHub Releases](https://github.com/b1sted/textfetch/releases) page and install it locally:

```bash
# Debian / Ubuntu
sudo apt install ./textfetch_1.3.0_*.deb

# Fedora / RHEL / openSUSE
sudo dnf install ./textfetch-1.3.0.*.rpm

# Arch Linux
sudo pacman -U ./textfetch-1.3.0-*.pkg.tar.zst
```

</details>

### Android (Termux)

Native Termux builds are available for `aarch64`, `arm`, and `x86_64` via the Termux repository:

```bash
pkg install gnupg
mkdir -p "$PREFIX/etc/apt/trusted.gpg.d" "$PREFIX/etc/apt/sources.list.d"
curl -fsSL https://packages.basted.dev/gpg.key \
  | gpg --yes --dearmor -o "$PREFIX/etc/apt/trusted.gpg.d/basted.gpg"
echo "deb https://packages.basted.dev/termux stable main" \
  > "$PREFIX/etc/apt/sources.list.d/basted.list"

pkg update
pkg install textfetch
```

<details>
<summary>Manual installation from GitHub Release (.deb)</summary>

Termux release files use a `textfetch-termux_` filename prefix so they are not confused with the native Linux packages, while the installed package name is `textfetch`:

```bash
pkg install ./textfetch-termux_1.3.0_*.deb
```

</details>

### Prebuilt binaries (`.tar.gz`)

Standalone archives are published for Linux (`amd64`, `arm64`, `armv7`, `riscv64`, and Luckfox ARM), Android/Termux, and macOS (`arm64`, Intel modern, and Intel legacy). Download the archive for your platform, unpack it, and move `textfetch` onto your `PATH`:

```bash
tar -xzf textfetch-linux-amd64.tar.gz
sudo install -m 0755 textfetch /usr/local/bin/textfetch
```

> [!NOTE]
> macOS marks binaries downloaded through a browser as quarantined. Remove the attribute before the first run:
>
> ```bash
> xattr -d com.apple.quarantine ./textfetch
> ```

### Verification

Release assets use a dedicated release signing subkey ([github.com/b1sted.gpg](https://github.com/b1sted.gpg)), while package repositories use the package signing subkey ([packages.basted.dev/gpg.key](https://packages.basted.dev/gpg.key)). Verify downloaded GitHub Release archives with any of the following methods:

```bash
# SHA256 checksums
sha256sum -c SHA256SUMS.txt --ignore-missing

# GPG signature
curl -fsSL https://github.com/b1sted.gpg | gpg --import && \
  gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt

# GitHub build attestation
gh attestation verify textfetch-linux-amd64.tar.gz --repo b1sted/textfetch
```

## Build and run

### Compilation from source
Requires a C99 compiler with a POSIX.1-2008 environment, GNU `make`, and the platform-specific APIs used for hardware discovery: Linux `sysfs`/`procfs`, macOS IOKit/CoreFoundation, and Android Bionic system properties. On macOS, install the Xcode Command Line Tools. On Android/Termux, only `clang` and `make` are needed; GPU detection loads the system Vulkan loader at runtime.

```bash
make
```

Build artifacts are written under `build/` (`build/bin/textfetch`, `build/obj/`), so the source tree stays clean.

### Install from source

```bash
sudo make install
```

`PREFIX` defaults to `/usr/local`; `DESTDIR` is supported for packaging:

```bash
make install PREFIX="$HOME/.local"
make install DESTDIR=/tmp/package PREFIX=/usr
```

### Usage

```bash
./build/bin/textfetch
```

Run `./build/bin/textfetch --help` for the full option list:

| Option | Description |
| --- | --- |
| `-h`, `--human-readable` | Print sizes in human-readable format (default) |
| `-k`, `--kibibytes` | Force kibibytes |
| `-m`, `--mebibytes` | Force mebibytes |
| `-g`, `--gibibytes` | Force gibibytes |
| `-v`, `--verbose` | Explain what is being done |
| `--no-color` | Disable color output |
| `--help` | Display help and exit |
| `-V`, `--version` | Output version information and exit |

Note that `-h` selects human-readable sizes; use `--help` (there is no short form) to print usage.

`-V` prints the build version and machine architecture:

```bash
./build/bin/textfetch -V
# textfetch v1.3.0 (x86_64)
```

Override the version at build time with `make VERSION=<version>`; release builds derive it from the Git tag.

### Formatting and color

Sizes use binary units (`KiB`, `MiB`, `GiB`, and so on). By default they scale automatically based on the largest value in each line. `-k`, `-m`, and `-g` force a fixed unit, while `-h` restores automatic scaling.

Color is enabled only when standard output is a terminal. Set `NO_COLOR` to any value or pass `--no-color` to disable ANSI styling. Verbose diagnostics are written to standard error, so `--verbose` does not contaminate piped output.

`textfetch` exits with status `0` on success and `1` when an unknown option is supplied.

### Testing

The project ships with a self-contained test suite. `make test` builds and runs the regular test binaries; `make leaks` rebuilds the suite under AddressSanitizer and UndefinedBehaviorSanitizer (leak detection is enabled on Linux; Apple's ASan runtime does not support it) and also runs the main binary under the sanitizers:

```bash
make test
make leaks
```

Static analysis and formatting checks are available through `clang-format`, `clang-tidy`, and `cppcheck`:

```bash
make lint
```

`make lint` runs the mechanical style checks, then formatting, and finally both static analyzers. Missing analyzers are skipped for local development but fail the build when `CI=true`. The `Tests and Linters` GitHub Actions workflow runs `make test`, `make leaks`, and `make lint`.

### Continuous integration

CI/CD is built on the reusable [`b1sted/ci`](https://github.com/b1sted/ci) workflows:

- **`Tests and Linters`** (`.github/workflows/tests.yml`) runs the shared `c-ci.yml` pipeline. It builds and tests Linux amd64/ARM64 and macOS arm64/Intel natively, runs the strict `make dev` build, executes QEMU cross-tests for aarch64/armv7/riscv64, and runs the Linux and macOS sanitizer jobs. Project-specific smoke checks run through `tools/verify/linux.sh smoke` and `tools/verify/macos.sh smoke`, and their reports are uploaded as artifacts.
- **`Full diagnostics`** (`.github/workflows/full-diagnostics.yml`) runs the shared `c-verify.yml` workflow on demand. It executes `tools/verify/linux.sh full` and `tools/verify/macos.sh full`, which cover a clean build, unit tests, ASan/UBSan, lint, the CLI contract, resource footprint, benchmarks, and an optional A/B comparison against a baseline git ref.
- **`Release`** (`.github/workflows/release.yml`) reuses `c-release.yml` with every supported release target enabled. The shared pipeline builds the glibc 2.35 Linux baseline, Luckfox and Termux binaries, macOS arm64/Intel binaries, native packages, signed checksums, and attestations.

The verification scripts can be run locally against the current build:

```bash
./tools/verify/linux.sh smoke
./tools/verify/linux.sh full --baseline v1.3.0 --rounds 10
```

Reports are written under `results/<os>-<arch>/`; `summary.log`, `auto.txt`, and `perf-probes.csv` are also rendered by the `c-verify.yml` job summary.

### ARM CPU ID database

ARM implementers and part numbers are stored in `data/arm.ids` and compiled into `include/arm_ids.h`. Edit only the database, then regenerate and verify the header:

```bash
make arm-ids
make validate-ids
make arm-ids-check
```

`make validate-ids` checks the database format, ordering, and duplicates. `make arm-ids-check` fails when the checked-in header does not match the database. The `ARM IDs` workflow runs both checks for pull requests, while the `Refresh ARM IDs` workflow periodically imports missing parts from the Linux kernel's `arch/arm64/include/asm/cputype.h`, opening a pull request against `dev`.

Additional developer targets include `make dev` (strict `-Werror` debug build), `make leaks`, `make style-check`, `make arm-ids`, `make arm-ids-check`, `make validate-ids`, `make format`, `make format-check`, and `make clean`. The `tools/verify/` scripts provide the same smoke and full diagnostics that CI runs.

## License

Distributed under the **MIT License**.

You are free to use, modify, distribute, and sell this software. The only requirement is to preserve the copyright notice and the license file in any substantial portion of the software.

Full text of the license: [LICENSE](./LICENSE).
