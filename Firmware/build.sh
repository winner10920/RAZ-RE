#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# Resolve CMSIS-Toolbox / Arm Compiler 6 toolchain:
#   1. If cbuild + armclang + ninja are already on PATH (e.g., via
#      `vcpkg-shell activate` or VS Code Arm Environment Manager), use them directly
#      unless VCPKG_ROOT explicitly points to an artifacts hash directory.
#   2. Otherwise, auto-detect the installed vcpkg artifacts directory under
#      $VCPKG_ROOT, $HOME/.vcpkg/artifacts/*, or $HOME/.vcpkg/downloads/artifacts/*
#      (supporting both VS Code Arm Environment Manager and standalone vcpkg-init.sh).
_is_artifacts_root() {
    local dir="$1"
    [[ -d "$dir/tools.open.cmsis.pack.cmsis.toolbox" && -d "$dir/compilers.arm.armclang" ]]
}

_find_vcpkg_artifacts_root() {
    local base candidate
    local -a search_bases=()
    if [[ -n "${VCPKG_ROOT:-}" ]]; then
        if _is_artifacts_root "$VCPKG_ROOT"; then
            printf '%s\n' "$VCPKG_ROOT"
            return 0
        fi
        search_bases+=("$VCPKG_ROOT/artifacts" "$VCPKG_ROOT/downloads/artifacts")
    fi
    search_bases+=("$HOME/.vcpkg/artifacts" "$HOME/.vcpkg/downloads/artifacts")

    # Pass 1: prefer exact pinned versions from vcpkg-configuration.json
    for base in "${search_bases[@]}"; do
        [[ -d "$base" ]] || continue
        for candidate in "$base"/*; do
            if [[ -x "$candidate/tools.open.cmsis.pack.cmsis.toolbox/2.12.0/bin/cbuild" && \
                  -x "$candidate/compilers.arm.armclang/6.24.0/bin/armclang" ]]; then
                printf '%s\n' "$candidate"
                return 0
            fi
        done
    done
    # Pass 2: accept any installed cmsis-toolbox + armclang artifact directory
    for base in "${search_bases[@]}"; do
        [[ -d "$base" ]] || continue
        for candidate in "$base"/*; do
            if _is_artifacts_root "$candidate"; then
                printf '%s\n' "$candidate"
                return 0
            fi
        done
    done
    printf '%s\n' "$HOME/.vcpkg/artifacts/2139c4c6"
}

_prepend_dir() {
    local dir="$1"
    if [[ -d "$dir" ]]; then
        case ":$PATH:" in
            *":$dir:"*) ;;
            *) export PATH="$dir:$PATH" ;;
        esac
    fi
}

_explicit_artifacts=0
if [[ -n "${VCPKG_ROOT:-}" ]] && _is_artifacts_root "$VCPKG_ROOT"; then
    _explicit_artifacts=1
fi

if [[ "$_explicit_artifacts" -eq 1 ]] || ! (command -v cbuild >/dev/null 2>&1 && command -v armclang >/dev/null 2>&1 && command -v ninja >/dev/null 2>&1); then
    _ARTIFACTS_ROOT="$(_find_vcpkg_artifacts_root)"

    if [[ -d "$_ARTIFACTS_ROOT" ]]; then
        _ac6_bin="$_ARTIFACTS_ROOT/compilers.arm.armclang/6.24.0/bin"
        _gcc_bin="$_ARTIFACTS_ROOT/compilers.arm.arm.none.eabi.gcc/14.3.1/bin"
        _cmsis_bin="$_ARTIFACTS_ROOT/tools.open.cmsis.pack.cmsis.toolbox/2.12.0/bin"
        _mdk_bin="$_ARTIFACTS_ROOT/tools.arm.mdk.toolbox/1.1.0/bin"
        _ninja_dir="$_ARTIFACTS_ROOT/tools.ninja.build.ninja/1.13.2"

        _prepend_dir "$_gcc_bin"
        _prepend_dir "$_ninja_dir"
        _prepend_dir "$_mdk_bin"
        _prepend_dir "$_ac6_bin"
        _prepend_dir "$_cmsis_bin"

        # Add vcpkg-managed CMake if present and cmake is not already on PATH
        if ! command -v cmake >/dev/null 2>&1 && [[ -d "$_ARTIFACTS_ROOT/tools.kitware.cmake" ]]; then
            for _cmake_bin in "$_ARTIFACTS_ROOT/tools.kitware.cmake"/*/bin; do
                _prepend_dir "$_cmake_bin"
            done
        fi

        [[ -d "$_ac6_bin" ]] && export AC6_TOOLCHAIN_6_24_0="${AC6_TOOLCHAIN_6_24_0:-$_ac6_bin/}"
        [[ -d "$_gcc_bin" ]] && export GCC_TOOLCHAIN_14_3_1="${GCC_TOOLCHAIN_14_3_1:-$_gcc_bin}"
        [[ -x "$_ninja_dir/ninja" ]] && export ninja="${ninja:-$_ninja_dir/ninja}"
    fi
fi

# Ensure AC6_TOOLCHAIN_6_24_0 is populated when armclang is already on PATH
if [[ -z "${AC6_TOOLCHAIN_6_24_0:-}" ]] && command -v armclang >/dev/null 2>&1; then
    export AC6_TOOLCHAIN_6_24_0="$(dirname "$(command -v armclang)")/"
fi

for _tool in cbuild armclang ninja cmake; do
    if ! command -v "$_tool" >/dev/null 2>&1; then
        echo "ERROR: Required build tool '$_tool' not found on PATH (or under \$HOME/.vcpkg/artifacts/)." >&2
        echo "See Firmware/README.md ('Development Environment Setup') for installation instructions." >&2
        exit 1
    fi
done

# Arm armlink 6.x can OOM-kill (exit 137) when RLIMIT_NOFILE is set to ~1e9+
# (common default in Docker/Podman/systemd containers). Cap soft limit safely.
_nofile="$(ulimit -n 2>/dev/null || echo 1024)"
if [[ "$_nofile" =~ ^[0-9]+$ ]] && (( _nofile > 65536 )); then
    ulimit -n 65536 2>/dev/null || true
fi

SOLUTION="$REPO_ROOT/Firmware/keil-mdk/MDK-ARM/ReFlasher.csolution.yml"
OUT_BIN="$REPO_ROOT/Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin"
OUT_AXF="${OUT_BIN%.bin}.axf"

cbuild "$SOLUTION" --active RAZ --packs "$@"

if [[ -f "$OUT_BIN" ]]; then
    ls -lh "$OUT_BIN"
fi

python3 "$REPO_ROOT/Tools/flash_tools/verify_sram_copier.py" "$OUT_AXF"
