#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

S2CP_SKIP_WINE="${S2CP_SKIP_WINE:-0}"

echo "=== [1/7] Host Netcode Policy & Wire Simulation Tests ==="
./build/host/test_netcode_sim

echo "=== [2/7] Host Deterministic Event Director Tests ==="
./build/host/test_event_director

echo "=== [3/7] Depot 777001_1001 Schema & Cross-Reference Validation ==="
python3 tests/test_depot_validation.py

echo "=== [4/7] Static Non-AI / Zero-Token Audit ==="
python3 tests/test_non_ai_audit.py

echo "=== [5/7] PE64 Binary Security Import Allowlist Audit ==="
python3 tests/test_security_imports.py

echo "=== [6/7] Wine x64 version.dll Proxy (16 Exports) & S2CoopPlus.dll Load Test ==="
if [[ "${S2CP_SKIP_WINE}" == "1" ]]; then
    echo "[SKIP] Wine x64 load test skipped (S2CP_SKIP_WINE=1)"
else
    python3 tests/test_wine_load.py
fi

echo "=== [7/7] Text Authenticity, Harshness & Win64 Zip Parity Audit ==="
python3 tests/test_text_and_harshness_audit.py

if [[ "${S2CP_SKIP_WINE}" == "1" ]]; then
    echo "ALL TESTS PASSED (6/7 executed, 1 skipped via S2CP_SKIP_WINE=1)."
else
    echo "ALL TESTS PASSED (7/7)."
fi
