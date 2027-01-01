#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

HOST_OUT="${REPO_ROOT}/build/host"
WIN64_OUT="${REPO_ROOT}/build/win64"
DIST_OUT="${REPO_ROOT}/dist"

mkdir -p "${HOST_OUT}" "${WIN64_OUT}" "${DIST_OUT}"

# Pick host C17 compiler
if command -v clang >/dev/null 2>&1; then
    HOST_CC="clang"
elif command -v gcc >/dev/null 2>&1; then
    HOST_CC="gcc"
else
    echo "ERROR: Neither clang nor gcc found in PATH." >&2
    exit 1
fi

COMMON_SRCS=(
    "src/common/protocol.c"
    "src/common/config.c"
    "src/common/netcode_policy.c"
    "src/common/s2cp_json.c"
    "src/common/event_director.c"
    "src/common/chest_director.c"
    "src/common/rival_contractor.c"
)

CFLAGS_COMMON=(-std=c17 -O2 -Wall -Wextra -Werror -Isrc/common)

echo "[build] Compiling host Linux test binaries with ${HOST_CC}..."
"${HOST_CC}" "${CFLAGS_COMMON[@]}" \
    "${COMMON_SRCS[@]}" tests/test_netcode_sim.c \
    -lm -o "${HOST_OUT}/test_netcode_sim"

"${HOST_CC}" "${CFLAGS_COMMON[@]}" \
    "${COMMON_SRCS[@]}" tests/test_event_director.c \
    -lm -o "${HOST_OUT}/test_event_director"

"${HOST_CC}" "${CFLAGS_COMMON[@]}" \
    src/common/config.c src/common/config_schema.c tests/test_config_editor.c \
    -lm -o "${HOST_OUT}/test_config_editor"

echo "[build] Compiling Windows PE64 DLLs via zig cc (x86_64-windows-gnu)..."
if command -v zig >/dev/null 2>&1; then
    ZIG_CC=(zig cc -target x86_64-windows-gnu)
elif python3 -c "import ziglang" >/dev/null 2>&1; then
    ZIG_CC=(python3 -m ziglang cc -target x86_64-windows-gnu)
elif command -v uv >/dev/null 2>&1; then
    ZIG_CC=(uv run --offline --with ziglang python -m ziglang cc -target x86_64-windows-gnu)
else
    echo "ERROR: Neither 'zig', 'python3 -m ziglang', nor 'uv' (with ziglang) found." >&2
    echo "       Install via: pip install ziglang" >&2
    exit 1
fi

"${ZIG_CC[@]}" "${CFLAGS_COMMON[@]}" -shared \
    src/native/version_proxy.c \
    -o "${WIN64_OUT}/version.dll"

"${ZIG_CC[@]}" "${CFLAGS_COMMON[@]}" -Isrc/native -shared \
    "${COMMON_SRCS[@]}" \
    src/common/config_schema.c \
    src/native/hook_x64.c \
    src/native/il2cpp_bridge.c \
    src/native/net_hooks.c \
    src/native/gameplay_hooks.c \
    src/native/config_ui.c \
    src/native/dllmain.c \
    -lm -o "${WIN64_OUT}/S2CoopPlus.dll"

cp -f "${REPO_ROOT}/assets/S2CoopPlus.ini" "${WIN64_OUT}/S2CoopPlus.ini"

echo "[build] Packaging crossplay distribution archives in dist/..."
if [[ ! -f "${REPO_ROOT}/depot/777001_1001/S2CoopPlus_events.json" ]]; then
    echo "WARN: depot/777001_1001/S2CoopPlus_events.json not found yet (DLL will use 12 built-in fallback events)." >&2
fi
STAGE_ROOT="$(mktemp -d)"
trap 'rm -rf "${STAGE_ROOT}"' EXIT

# 1. Windows crossplay package
WIN_STAGE="${STAGE_ROOT}/S2CoopPlus-Win64"
mkdir -p "${WIN_STAGE}/game" "${WIN_STAGE}/Depots/777001_1001" "${WIN_STAGE}/docs"
cp -f "${WIN64_OUT}/version.dll" "${WIN_STAGE}/game/version.dll"
cp -f "${WIN64_OUT}/S2CoopPlus.dll" "${WIN_STAGE}/game/S2CoopPlus.dll"
cp -f "${WIN64_OUT}/S2CoopPlus.ini" "${WIN_STAGE}/game/S2CoopPlus.ini"
cp -a "${REPO_ROOT}/depot/777001_1001/." "${WIN_STAGE}/Depots/777001_1001/"
cp -f "${REPO_ROOT}/packaging/windows/install_windows.ps1" "${WIN_STAGE}/install_windows.ps1"
cp -f "${REPO_ROOT}/packaging/windows/install_windows.bat" "${WIN_STAGE}/install_windows.bat"
cp -f "${REPO_ROOT}/packaging/windows/uninstall_windows.ps1" "${WIN_STAGE}/uninstall_windows.ps1"
cp -f "${REPO_ROOT}/packaging/windows/uninstall_windows.bat" "${WIN_STAGE}/uninstall_windows.bat"
cp -f "${REPO_ROOT}/packaging/windows/collect_logs_windows.ps1" "${WIN_STAGE}/collect_logs_windows.ps1"
cp -f "${REPO_ROOT}/packaging/windows/collect_logs_windows.bat" "${WIN_STAGE}/collect_logs_windows.bat"
cp -f "${REPO_ROOT}/packaging/windows/INSTALL_WINDOWS.txt" "${WIN_STAGE}/INSTALL_WINDOWS.txt"
if [[ -f "${REPO_ROOT}/docs/NETCODE_FIX_EXPLANATION.md" ]]; then
    cp -f "${REPO_ROOT}/docs/NETCODE_FIX_EXPLANATION.md" "${WIN_STAGE}/docs/NETCODE_FIX_EXPLANATION.md"
fi

rm -f "${DIST_OUT}/S2CoopPlus-Win64.zip"
(
    cd "${WIN_STAGE}"
    zip -rq "${DIST_OUT}/S2CoopPlus-Win64.zip" .
)

# 2. Linux crossplay package
LIN_STAGE="${STAGE_ROOT}/S2CoopPlus-Linux"
mkdir -p "${LIN_STAGE}/game" "${LIN_STAGE}/Depots/777001_1001" "${LIN_STAGE}/docs"
cp -f "${WIN64_OUT}/version.dll" "${LIN_STAGE}/game/version.dll"
cp -f "${WIN64_OUT}/S2CoopPlus.dll" "${LIN_STAGE}/game/S2CoopPlus.dll"
cp -f "${WIN64_OUT}/S2CoopPlus.ini" "${LIN_STAGE}/game/S2CoopPlus.ini"
cp -a "${REPO_ROOT}/depot/777001_1001/." "${LIN_STAGE}/Depots/777001_1001/"
cp -f "${REPO_ROOT}/scripts/install_linux.sh" "${LIN_STAGE}/install_linux.sh"
cp -f "${REPO_ROOT}/scripts/uninstall_linux.sh" "${LIN_STAGE}/uninstall_linux.sh"
cp -f "${REPO_ROOT}/scripts/collect_logs_linux.sh" "${LIN_STAGE}/collect_logs_linux.sh"
chmod +x "${LIN_STAGE}/install_linux.sh" "${LIN_STAGE}/uninstall_linux.sh" "${LIN_STAGE}/collect_logs_linux.sh"
if [[ -f "${REPO_ROOT}/docs/NETCODE_FIX_EXPLANATION.md" ]]; then
    cp -f "${REPO_ROOT}/docs/NETCODE_FIX_EXPLANATION.md" "${LIN_STAGE}/docs/NETCODE_FIX_EXPLANATION.md"
fi

rm -f "${DIST_OUT}/S2CoopPlus-Linux.tar.gz"
tar -czf "${DIST_OUT}/S2CoopPlus-Linux.tar.gz" -C "${LIN_STAGE}" .

echo "[build] Generating dist/SHA256SUMS.txt..."
python3 - "${DIST_OUT}" "${WIN64_OUT}" <<'PYEOF'
import hashlib
import sys
from pathlib import Path

dist_out = Path(sys.argv[1])
win64_out = Path(sys.argv[2])

entries = [
    ("S2CoopPlus-Win64.zip", dist_out / "S2CoopPlus-Win64.zip"),
    ("S2CoopPlus-Linux.tar.gz", dist_out / "S2CoopPlus-Linux.tar.gz"),
    ("game/version.dll", win64_out / "version.dll"),
    ("game/S2CoopPlus.dll", win64_out / "S2CoopPlus.dll"),
]

lines = []
for label, path in entries:
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    lines.append(f"{digest}  {label}\n")

(dist_out / "SHA256SUMS.txt").write_text("".join(lines), encoding="utf-8")
PYEOF

echo "[build] Done:"
ls -lh "${HOST_OUT}/test_netcode_sim" "${HOST_OUT}/test_event_director" "${HOST_OUT}/test_config_editor" \
       "${WIN64_OUT}/version.dll" "${WIN64_OUT}/S2CoopPlus.dll" "${WIN64_OUT}/S2CoopPlus.ini" \
       "${DIST_OUT}/S2CoopPlus-Win64.zip" "${DIST_OUT}/S2CoopPlus-Linux.tar.gz" "${DIST_OUT}/SHA256SUMS.txt"
