#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Shared verification entry point for textfetch.
#
# The reusable b1sted/ci workflows run this script through
# tools/verify/linux.sh or tools/verify/macos.sh:
#
#   smoke  CLI and output contract checks against an existing build.
#   full   Clean build, unit tests, sanitizers, CLI checks, resource
#          footprint, benchmarks, and an optional A/B comparison.
#
# Usage:
#   tools/verify/linux.sh [smoke|full] [--baseline REF] [--rounds N]
#
# Environment:
#   BIN_PATH      Binary to verify (default: build/bin/textfetch).
#   RESULTS_PATH  Report root (default: results).
#
# The report directory is ${RESULTS_PATH}/${os}-${arch}; c-verify.yml
# summarizes env.txt, auto.txt, summary.log, and perf-probes.csv from there.

set -eu

usage() {
    cat <<'EOF'
usage: tools/verify/linux.sh [smoke|full] [--baseline REF] [--rounds N]

  smoke          Run the CLI and output contract checks.
  full           Clean build, tests, sanitizers, benchmarks, and optional A/B.
  --baseline REF Compare against a git ref (full mode only).
  --rounds N     Benchmark rounds per target (default: 10).
EOF
}

mode=""
baseline_ref=""
rounds=10

while [ "$#" -gt 0 ]; do
    case "$1" in
        smoke|full)
            mode=$1
            shift
            ;;
        --baseline)
            [ "$#" -ge 2 ] || { echo "error: --baseline needs a value" >&2; exit 2; }
            baseline_ref=$2
            shift 2
            ;;
        --rounds)
            [ "$#" -ge 2 ] || { echo "error: --rounds needs a value" >&2; exit 2; }
            rounds=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

mode=${mode:-smoke}
case "$rounds" in
    ''|*[!0-9]*|0)
        echo "error: --rounds must be a positive integer" >&2
        exit 2
        ;;
esac

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH='' cd -- "$script_dir/../.." && pwd)
cd "$repo_root"

bin_path=${BIN_PATH:-build/bin/textfetch}
results_root=${RESULTS_PATH:-results}

os=$(uname -s | tr '[:upper:]' '[:lower:]')
machine=$(uname -m)
case "$machine" in
    x86_64|amd64) arch=amd64 ;;
    aarch64|arm64) arch=arm64 ;;
    riscv64) arch=riscv64 ;;
    *) arch=$machine ;;
esac
target="${os}-${arch}"
report_dir="${results_root}/${target}"
mkdir -p "$report_dir"

log="$report_dir/verify.log"
summary="$report_dir/summary.log"
auto="$report_dir/auto.txt"
env_file="$report_dir/env.txt"
: > "$log"
: > "$summary"
: > "$auto"

jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || true)
case "$jobs" in
    ''|*[!0-9]*) jobs=1 ;;
esac

failures=0

say() {
    printf '%s\n' "$*" | tee -a "$log"
}

note() {
    printf 'NOTE: %s\n' "$*" | tee -a "$log" >/dev/null
}

fail() {
    failures=$((failures + 1))
    printf 'FAIL: %s\n' "$*" | tee -a "$log" >/dev/null
    printf 'FAIL: %s\n' "$*" >> "$summary"
}

record_summary() {
    printf '%s\n' "$*" >> "$summary"
}

run_logged() {
    label=$1
    shift
    say "== ${label} =="
    if "$@" >> "$log" 2>&1; then
        record_summary "${label}: pass"
        return 0
    fi
    rc=$?
    record_summary "${label}: fail (exit ${rc})"
    fail "${label} failed (exit ${rc})"
    return "$rc"
}

check_ok0() {
    label=$1
    shift
    rc=0
    "$@" >/dev/null 2>"$report_dir/check.err" || rc=$?
    if [ "$rc" -ne 0 ]; then
        fail "${label}: expected exit 0, got ${rc}"
        sed -n '1,20p' "$report_dir/check.err" >> "$log"
    fi
}

check_fail1() {
    label=$1
    shift
    rc=0
    out=$("$@" 2>"$report_dir/check.err") || rc=$?
    if [ "$rc" -ne 1 ]; then
        fail "${label}: expected exit 1, got ${rc}"
    fi
    if [ -n "$out" ]; then
        fail "${label}: wrote to stdout on an expected error"
    fi
    if [ ! -s "$report_dir/check.err" ]; then
        fail "${label}: wrote no diagnostics to stderr"
    fi
}

write_environment() {
    {
        echo "=== uname ==="
        uname -a
        if [ -r /etc/os-release ]; then
            echo "=== os-release ==="
            cat /etc/os-release
        fi
        if command -v lscpu >/dev/null 2>&1; then
            echo "=== lscpu ==="
            lscpu
        fi
        if [ -r /proc/cpuinfo ]; then
            echo "=== /proc/cpuinfo ==="
            cat /proc/cpuinfo
        fi
        if [ "$os" = darwin ] && command -v sysctl >/dev/null 2>&1; then
            echo "=== sysctl ==="
            sysctl -n machdep.cpu.brand_string 2>/dev/null || true
            sysctl -n hw.ncpu 2>/dev/null || true
            sysctl -n hw.memsize 2>/dev/null || true
        fi
        echo "=== toolchain ==="
        cc --version 2>/dev/null | head -n 1 || true
        clang --version 2>/dev/null | head -n 1 || true
        make --version 2>/dev/null | head -n 1 || true
        python3 --version 2>/dev/null || true
        echo "=== source ==="
        git rev-parse HEAD 2>/dev/null || true
        git describe --tags --always 2>/dev/null || true
        echo "=== verification ==="
        echo "mode=${mode}"
        echo "target=${target}"
        echo "binary=${bin_path}"
    } > "$env_file" 2>&1
}

ensure_build() {
    if [ "$mode" = full ]; then
        run_logged "clean" make clean || finish
        run_logged "build" make -j"$jobs" || finish
    elif [ ! -x "$bin_path" ]; then
        run_logged "build" make -j"$jobs" || finish
    fi

    if [ ! -x "$bin_path" ]; then
        fail "binary not found: ${bin_path}"
        finish
    fi
}

run_smoke() {
    say "== CLI contract =="
    smoke_failures_before=$failures

    "$bin_path" -V > "$report_dir/version.txt" 2>&1 || fail "-V failed"
    if ! grep -Eq '^textfetch v[0-9]+\.[0-9]+' "$report_dir/version.txt"; then
        fail "-V does not start with 'textfetch v<version>'"
    fi
    if ! grep -q "($(uname -m))" "$report_dir/version.txt"; then
        fail "-V does not report the native machine '$(uname -m)'"
    fi

    "$bin_path" --help > "$report_dir/help.txt" 2>&1 || fail "--help failed"
    if ! grep -q 'Usage:' "$report_dir/help.txt"; then
        fail "--help does not contain Usage:"
    fi
    for opt in --human-readable --kibibytes --mebibytes --gibibytes \
               --verbose --no-color --help --version; do
        if ! grep -q -e "$opt" "$report_dir/help.txt"; then
            fail "--help does not document ${opt}"
        fi
    done

    check_ok0 "--version" "$bin_path" --version
    check_ok0 "-h" "$bin_path" -h
    check_ok0 "-k" "$bin_path" -k
    check_ok0 "-m" "$bin_path" -m
    check_ok0 "-g" "$bin_path" -g
    check_ok0 "--no-color" "$bin_path" --no-color
    check_fail1 "--definitely-invalid" "$bin_path" --definitely-invalid

    "$bin_path" --no-color > "$report_dir/output.txt" 2> "$report_dir/output.err" \
        || fail "--no-color failed"
    if [ ! -s "$report_dir/output.txt" ]; then
        fail "--no-color produced empty stdout"
    fi
    if grep -q "$(printf '\033')" "$report_dir/output.txt"; then
        fail "--no-color emitted ANSI escapes"
    fi
    if ! head -n 1 "$report_dir/output.txt" | grep -Eq '^[^@[:space:]]+@[^[:space:]]+$'; then
        fail "first line is not user@host"
    fi
    if ! sed -n '2p' "$report_dir/output.txt" | grep -Eq '^[-]+$'; then
        fail "second line is not the dashed separator"
    fi
    for field in OS Kernel Uptime Processes CPU RAM Swap; do
        if ! grep -q "^${field}: " "$report_dir/output.txt"; then
            fail "required field missing: ${field}"
        fi
    done
    if ! grep -Eq '^RAM: .*%' "$report_dir/output.txt"; then
        fail "RAM line does not contain a usage percentage"
    fi

    "$bin_path" > "$report_dir/piped.txt" 2> "$report_dir/piped.err" || true
    if grep -q "$(printf '\033')" "$report_dir/piped.txt"; then
        fail "piped output emitted ANSI escapes"
    fi

    for unit in k m g; do
        "$bin_path" "-${unit}" --no-color > "$report_dir/unit-${unit}.txt" \
            2> "$report_dir/unit-${unit}.err" || fail "-${unit} failed"
    done
    if ! grep -Eq '^RAM: .*KiB' "$report_dir/unit-k.txt"; then
        fail "-k did not produce KiB"
    fi
    if ! grep -Eq '^RAM: .*MiB' "$report_dir/unit-m.txt"; then
        fail "-m did not produce MiB"
    fi
    if ! grep -Eq '^RAM: .*GiB' "$report_dir/unit-g.txt"; then
        fail "-g did not produce GiB"
    fi

    "$bin_path" -v --no-color > "$report_dir/verbose.out" 2> "$report_dir/verbose.err" \
        || fail "-v failed"
    if [ ! -s "$report_dir/verbose.out" ]; then
        fail "-v produced empty stdout"
    fi
    if [ -s "$report_dir/verbose.err" ]; then
        sed -n '1,40p' "$report_dir/verbose.err" >> "$log"
    else
        note "-v produced no diagnostics on this host"
    fi

    if command -v script >/dev/null 2>&1; then
        run_pty_checks
    else
        note "script(1) is unavailable; PTY color checks skipped"
    fi

    rm -f "$report_dir"/tty_*.out "$report_dir"/unit-*.err \
        "$report_dir"/piped.err "$report_dir"/output.err "$report_dir"/check.err

    if [ "$failures" -eq "$smoke_failures_before" ]; then
        record_summary "CLI contract: pass"
    else
        record_summary "CLI contract: fail"
    fi
}

run_pty_checks() {
    if [ "$os" = darwin ]; then
        script -q /dev/null "$bin_path" > "$report_dir/tty_default.out" 2>&1 \
            || fail "PTY default run failed"
        script -q /dev/null "$bin_path" --no-color > "$report_dir/tty_nocolor.out" 2>&1 \
            || fail "PTY --no-color run failed"
        script -q /dev/null env NO_COLOR=1 "$bin_path" > "$report_dir/tty_env_nocolor.out" 2>&1 \
            || fail "PTY NO_COLOR=1 run failed"
        script -q /dev/null env NO_COLOR= "$bin_path" > "$report_dir/tty_env_empty.out" 2>&1 \
            || fail "PTY NO_COLOR='' run failed"
    else
        script -q -e -c "$bin_path" /dev/null > "$report_dir/tty_default.out" 2>&1 \
            || fail "PTY default run failed"
        script -q -e -c "$bin_path --no-color" /dev/null > "$report_dir/tty_nocolor.out" 2>&1 \
            || fail "PTY --no-color run failed"
        script -q -e -c "NO_COLOR=1 $bin_path" /dev/null > "$report_dir/tty_env_nocolor.out" 2>&1 \
            || fail "PTY NO_COLOR=1 run failed"
        script -q -e -c "NO_COLOR='' $bin_path" /dev/null > "$report_dir/tty_env_empty.out" 2>&1 \
            || fail "PTY NO_COLOR='' run failed"
    fi

    if ! grep -q "$(printf '\033')" "$report_dir/tty_default.out"; then
        fail "PTY default output has no ANSI escapes"
    fi
    if grep -q "$(printf '\033')" "$report_dir/tty_nocolor.out"; then
        fail "--no-color emitted ANSI escapes in a PTY"
    fi
    if grep -q "$(printf '\033')" "$report_dir/tty_env_nocolor.out"; then
        fail "NO_COLOR=1 emitted ANSI escapes in a PTY"
    fi
    if grep -q "$(printf '\033')" "$report_dir/tty_env_empty.out"; then
        fail "NO_COLOR='' emitted ANSI escapes in a PTY"
    fi
}

run_full_checks() {
    run_logged "unit tests" make -j"$jobs" test || true
    run_logged "sanitizers" make -j"$jobs" leaks || true

    if command -v clang-format >/dev/null 2>&1; then
        if clang-format --version | grep -q 'version 18\.'; then
            run_logged "lint" env CI=false make lint CLANG_FORMAT=clang-format || true
        else
            note "clang-format 18 not available; skipping lint"
        fi
    else
        note "clang-format not available; skipping lint"
    fi

    {
        echo "=== file ==="
        file "$bin_path" 2>/dev/null || true
        echo "=== bytes ==="
        wc -c < "$bin_path" 2>/dev/null || true
        echo "=== size ==="
        size "$bin_path" 2>/dev/null || true
        echo "=== shared libraries ==="
        if [ "$os" = darwin ]; then
            otool -L "$bin_path" 2>/dev/null || true
        else
            ldd "$bin_path" 2>/dev/null || true
        fi
    } > "$report_dir/resource.txt" 2>&1

    run_benchmarks
    run_profile
    run_optional_profiles
    run_ab
}

run_profile() {
    say "== profile build =="
    if ! make -j"$jobs" PROFILE=1 >> "$log" 2>&1; then
        note "profile build failed; phase profile skipped"
        return 0
    fi
    record_summary "profile build: pass"
    profile_bin="build/bin/textfetch-profile"
    if [ ! -x "$profile_bin" ]; then
        note "profile binary missing; phase profile skipped"
        return 0
    fi
    "$profile_bin" --no-color > /dev/null 2> "$report_dir/profile.txt" || true
    if [ -s "$report_dir/profile.txt" ]; then
        record_summary "profile: pass (see profile.txt)"
    else
        note "profile binary produced no timing lines"
    fi
}

run_optional_profiles() {
    if command -v perf >/dev/null 2>&1; then
        if perf stat -e task-clock,cycles,instructions \
            -o "$report_dir/perf-stat.txt" -- "$bin_path" --no-color \
            >/dev/null 2>&1; then
            record_summary "perf stat: pass (see perf-stat.txt)"
        else
            note "perf stat is unavailable or not permitted; skipping"
        fi
    fi

    if command -v valgrind >/dev/null 2>&1; then
        if valgrind --tool=massif \
            --massif-out-file="$report_dir/massif.out" \
            "$bin_path" --no-color >/dev/null 2>&1; then
            if command -v ms_print >/dev/null 2>&1; then
                ms_print "$report_dir/massif.out" > "$report_dir/massif.txt" 2>&1 || true
            fi
            record_summary "Massif: pass (see massif.out)"
        else
            note "Valgrind Massif failed; skipping"
        fi
    fi

    if command -v strace >/dev/null 2>&1; then
        if strace -c -o "$report_dir/strace-summary.txt" \
            "$bin_path" --no-color >/dev/null 2>&1; then
            record_summary "strace: pass (see strace-summary.txt)"
        else
            note "strace failed; skipping"
        fi
    fi
}

run_benchmarks() {
    if ! command -v python3 >/dev/null 2>&1; then
        note "python3 is unavailable; skipping benchmarks"
        return 0
    fi

    if python3 - "$bin_path" "$rounds" "$report_dir" <<'PY'
import statistics
import subprocess
import sys
import time
from pathlib import Path

binary = sys.argv[1]
rounds = int(sys.argv[2])
report = Path(sys.argv[3])

targets = (
    ("startup", ["-V"]),
    ("help", ["--help"]),
    ("full", ["--no-color"]),
)

rows = []
lines = [f"rounds={rounds}", ""]
lines.append(f"{'target':<10}{'runs':>6}{'median ms':>12}{'min ms':>10}{'p90 ms':>10}")
for name, args in targets:
    samples = []
    for _ in range(rounds):
        start = time.perf_counter()
        subprocess.run(
            [binary, *args],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
        samples.append((time.perf_counter() - start) * 1000.0)
    ordered = sorted(samples)
    median = statistics.median(ordered)
    p90 = ordered[int(0.9 * (len(ordered) - 1))]
    rows.append((name, len(ordered), median, ordered[0], p90))
    lines.append(f"{name:<10}{len(ordered):>6}{median:>12.3f}{ordered[0]:>10.3f}{p90:>10.3f}")

(report / "bench.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
with (report / "perf-probes.csv").open("w", encoding="utf-8", newline="") as handle:
    handle.write("target,runs,median_ms,min_ms,p90_ms\n")
    for name, runs, median, minimum, p90 in rows:
        handle.write(f"{name},{runs},{median:.3f},{minimum:.3f},{p90:.3f}\n")
PY
    then
        record_summary "benchmarks: pass"
    else
        record_summary "benchmarks: fail"
        fail "benchmark harness failed"
    fi
}

run_ab() {
    [ -n "$baseline_ref" ] || return 0
    [ "$mode" = full ] || return 0

    if ! git rev-parse --verify "${baseline_ref}^{commit}" >/dev/null 2>&1; then
        # c-verify checks out a shallow tree, so a baseline tag may not be
        # present locally. Fetch tags before giving up.
        git fetch --tags --depth=1 origin >/dev/null 2>&1 || true
    fi
    if ! git rev-parse --verify "${baseline_ref}^{commit}" >/dev/null 2>&1; then
        note "baseline ref not found: ${baseline_ref}; A/B skipped"
        return 0
    fi
    if ! command -v python3 >/dev/null 2>&1; then
        note "python3 is unavailable; A/B skipped"
        return 0
    fi

    baseline_dir=$(mktemp -d "${TMPDIR:-/tmp}/textfetch-ab.XXXXXX")
    # shellcheck disable=SC2329  # invoked by the EXIT trap below
    cleanup_baseline() {
        rm -rf "$baseline_dir"
    }
    trap cleanup_baseline EXIT HUP INT TERM

    if ! git archive "$baseline_ref" | tar -x -C "$baseline_dir"; then
        note "cannot export baseline ${baseline_ref}; A/B skipped"
        return 0
    fi
    if ! make -C "$baseline_dir" -j"$jobs" > "$report_dir/ab-build.txt" 2>&1; then
        note "baseline build failed; see ab-build.txt"
        return 0
    fi

    baseline_bin="$baseline_dir/$bin_path"
    if [ ! -x "$baseline_bin" ] && [ -x "$baseline_dir/bin/textfetch" ]; then
        baseline_bin="$baseline_dir/bin/textfetch"
    fi
    if [ ! -x "$baseline_bin" ]; then
        note "baseline binary missing; A/B skipped"
        return 0
    fi

    if python3 - "$bin_path" "$baseline_bin" "$rounds" "$report_dir" <<'PY'
import statistics
import subprocess
import sys
import time
from pathlib import Path

current = sys.argv[1]
baseline = sys.argv[2]
rounds = int(sys.argv[3])
report = Path(sys.argv[4])

targets = (
    ("startup", ["-V"]),
    ("help", ["--help"]),
    ("full", ["--no-color"]),
)


def measure(binary, args):
    start = time.perf_counter()
    subprocess.run(
        [binary, *args],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    return (time.perf_counter() - start) * 1000.0


lines = [f"baseline rounds={rounds}, alternating order", ""]
lines.append(f"{'target':<10}{'baseline':>12}{'current':>12}{'delta':>10}")
for name, args in targets:
    base = []
    curr = []
    for run in range(rounds):
        if run % 2 == 0:
            base.append(measure(baseline, args))
            curr.append(measure(current, args))
        else:
            curr.append(measure(current, args))
            base.append(measure(baseline, args))
    base_median = statistics.median(base)
    curr_median = statistics.median(curr)
    delta = (curr_median / base_median - 1.0) * 100.0 if base_median else float("nan")
    lines.append(
        f"{name:<10}{base_median:>12.3f}{curr_median:>12.3f}{delta:>9.1f}%"
    )

(report / "ab.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
PY
    then
        record_summary "A/B: pass (see ab.txt)"
    else
        note "A/B comparison failed"
    fi
}

finish() {
    {
        echo "target=${target}"
        echo "os=${os}"
        echo "arch=${arch}"
        echo "mode=${mode}"
        echo "binary=${bin_path}"
        echo "rounds=${rounds}"
        echo "failures=${failures}"
        if [ "$failures" -eq 0 ]; then
            echo "result=pass"
        else
            echo "result=fail"
        fi
    } > "$auto"

    {
        echo "textfetch verification (${mode})"
        echo "target: ${target}"
        echo "binary: ${bin_path}"
        echo
        cat "$summary"
        echo
        echo "result: $([ "$failures" -eq 0 ] && echo pass || echo fail)"
        echo "failures: ${failures}"
    } > "${summary}.tmp"
    mv "${summary}.tmp" "$summary"

    if [ "$failures" -ne 0 ]; then
        say "verification failed: ${failures} check(s)"
        exit 1
    fi
    say "verification passed"
    exit 0
}

write_environment
ensure_build
run_smoke

if [ "$mode" = full ]; then
    run_full_checks
fi

finish
