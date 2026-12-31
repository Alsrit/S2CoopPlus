#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

echo "=== [1/6] Host Netcode Policy & Wire Simulation Tests ==="
./build/host/test_netcode_sim

echo "=== [2/6] Host Deterministic Event Director Tests ==="
./build/host/test_event_director

echo "=== [3/6] Depot 777001_1001 Schema & Cross-Reference Validation ==="
python3 tests/test_depot_validation.py

echo "=== [4/6] Static Non-AI / Zero-Token Audit ==="
python3 tests/test_non_ai_audit.py

echo "=== [5/6] Wine x64 version.dll Proxy (16 Exports) & S2CoopPlus.dll Load Test ==="
python3 tests/test_wine_load.py

echo "=== [6/6] Text Authenticity, Harshness & Win64 Zip Parity Audit ==="
python3 tests/test_text_and_harshness_audit.py

echo "ALL TESTS PASSED (6/6)."
