#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd -- "${SCRIPT_DIR}/../../.." && pwd)"
BUILD_DIR="${VOLT_BUILD_DIR:-${REPO_ROOT}/build/termux-host}"
JOBS="${VOLT_JOBS:-2}"

for tool in clang++ cmake ninja; do
    if ! command -v "${tool}" >/dev/null 2>&1; then
        printf 'Missing required tool: %s\n' "${tool}" >&2
        printf 'Install with: pkg install clang cmake ninja\n' >&2
        exit 2
    fi
done

printf 'Configuring Volt Lang host tools...\n'
cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER="$(command -v clang++)"

printf 'Building Volt Lang tools (parallel jobs: %s)...\n' "${JOBS}"
cmake --build "${BUILD_DIR}" --parallel "${JOBS}" \
    --target volt-compiler volt-check volt volt-game-check

for tool in volt-compiler volt-check volt volt-game-check; do
    if [[ ! -x "${BUILD_DIR}/${tool}" ]]; then
        printf 'Build did not produce executable: %s\n' "${BUILD_DIR}/${tool}" >&2
        exit 1
    fi
done

printf '\nVolt Lang host tools are ready:\n'
printf '  %s/volt --help\n' "${BUILD_DIR}"
printf '  %s/volt-compiler --help\n' "${BUILD_DIR}"
printf '\nNote: volt-compiler emits Gravity Kernel RV64 .exl payloads; Android/ARM64 cannot run those payloads natively.\n'
