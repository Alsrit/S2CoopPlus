#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ -f "${SCRIPT_DIR}/../build/win64/version.dll" ]]; then
    SRC_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
    BIN_DIR="${SRC_ROOT}/build/win64"
    DEPOT_SRC="${SRC_ROOT}/depot/777001_1001"
elif [[ -f "${SCRIPT_DIR}/game/version.dll" ]]; then
    SRC_ROOT="${SCRIPT_DIR}"
    BIN_DIR="${SRC_ROOT}/game"
    DEPOT_SRC="${SRC_ROOT}/Depots/777001_1001"
else
    echo "ERROR: Could not locate version.dll / S2CoopPlus.dll in build/win64/ or game/." >&2
    exit 1
fi

S2_GAME_DIR="${S2_GAME_DIR:-/home/vaniab/Games/SteamLibrary/steamapps/common/SYNTHETIK 2}"
S2_PREFIX_DIR="${S2_PREFIX_DIR:-/home/vaniab/Games/SteamLibrary/steamapps/compatdata/1471410/pfx}"
S2_APPDATA_DIR="${S2_APPDATA_DIR:-${S2_PREFIX_DIR}/drive_c/users/steamuser/AppData/LocalLow/FlowFire/Synthetik2}"

DRY_RUN=0
for arg in "$@"; do
    case "$arg" in
        --dry-run)
            DRY_RUN=1
            ;;
        -h|--help)
            cat <<EOF
Usage: $(basename "$0") [--dry-run]

Installs S2CoopPlus into the real Linux Steam Synthetik 2 installation and Proton prefix.
Does NOT modify Synthetik2.exe, GameAssembly.dll, or NetFix* files.

Environment overrides:
  S2_GAME_DIR     (default: ${S2_GAME_DIR})
  S2_PREFIX_DIR   (default: ${S2_PREFIX_DIR})
  S2_APPDATA_DIR  (default: ${S2_APPDATA_DIR})
EOF
            exit 0
            ;;
        *)
            echo "ERROR: Unknown argument: $arg" >&2
            exit 1
            ;;
    esac
done

# Safety check: refuse to modify while Synthetik2.exe is running (never matches bash wrappers or zapret-synthetik2)
is_game_running() {
    pgrep -u "$(id -u)" -x 'Synthetik2.exe' >/dev/null 2>&1 \
        || pgrep -u "$(id -u)" -f -i '^([A-Z]:\\|[^[:space:]]*[/\\])SYNTHETIK 2[/\\]Synthetik2\.exe' >/dev/null 2>&1
}

if is_game_running; then
    echo "ERROR: Synthetik2.exe is currently running. Please close the game before installing." >&2
    exit 1
fi

for req in "${BIN_DIR}/version.dll" "${BIN_DIR}/S2CoopPlus.dll" "${BIN_DIR}/S2CoopPlus.ini" "${DEPOT_SRC}/Configurations/777001_1001.json" "${DEPOT_SRC}/S2CoopPlus_events.json"; do
    if [[ ! -f "${req}" ]]; then
        echo "ERROR: Missing source artifact: ${req}" >&2
        exit 1
    fi
done

if [[ ! -f "${S2_GAME_DIR}/Synthetik2.exe" || ! -f "${S2_GAME_DIR}/GameAssembly.dll" ]]; then
    echo "ERROR: Synthetik 2 installation not found at: ${S2_GAME_DIR}" >&2
    exit 1
fi
if [[ ! -f "${S2_PREFIX_DIR}/user.reg" ]]; then
    echo "ERROR: Proton user.reg not found at: ${S2_PREFIX_DIR}/user.reg" >&2
    exit 1
fi

BACKUP_ROOT="${S2_APPDATA_DIR}/.s2coopplus_backup"
DEPOT_DST="${S2_APPDATA_DIR}/Depots/777001_1001"
DEPOT_SEL="${S2_APPDATA_DIR}/DepotSelection.json"
USER_REG="${S2_PREFIX_DIR}/user.reg"

echo "[install_linux] Target game dir : ${S2_GAME_DIR}"
echo "[install_linux] Target AppData  : ${S2_APPDATA_DIR}"
echo "[install_linux] Target user.reg : ${USER_REG}"
if [[ "${DRY_RUN}" -eq 1 ]]; then
    echo "[install_linux] DRY-RUN mode: no files will be modified."
    echo "  - Would back up DepotSelection.json & user.reg to ${BACKUP_ROOT}/"
    echo "  - Would copy version.dll, S2CoopPlus.dll, S2CoopPlus.ini -> ${S2_GAME_DIR}/"
    echo "  - Would install Depot 777001_1001 -> ${DEPOT_DST}/"
    echo "  - Would register 777001_1001 (LoadedLocationType=20) in ${DEPOT_SEL}"
    echo "  - Would set [Software\\\\Wine\\\\AppDefaults\\\\Synthetik2.exe\\\\DllOverrides] \"version\"=\"native,builtin\" in ${USER_REG}"
    exit 0
fi

TS="$(date +%Y%m%d_%H%M%S)"
SNAP_DIR="${BACKUP_ROOT}/${TS}"
mkdir -p "${BACKUP_ROOT}" "${SNAP_DIR}" "${S2_APPDATA_DIR}/Depots"

if [[ -f "${DEPOT_SEL}" ]]; then
    cp -p "${DEPOT_SEL}" "${SNAP_DIR}/DepotSelection.json"
    if [[ ! -f "${BACKUP_ROOT}/DepotSelection.json.orig" ]]; then
        cp -p "${DEPOT_SEL}" "${BACKUP_ROOT}/DepotSelection.json.orig"
    fi
fi
if [[ -f "${USER_REG}" ]]; then
    cp -p "${USER_REG}" "${SNAP_DIR}/user.reg"
    if [[ ! -f "${BACKUP_ROOT}/user.reg.orig" ]]; then
        cp -p "${USER_REG}" "${BACKUP_ROOT}/user.reg.orig"
    fi
fi

# Install proxy + mod DLL + config (never touching Synthetik2.exe, GameAssembly.dll, or NetFix*)
install -m 0755 "${BIN_DIR}/version.dll" "${S2_GAME_DIR}/version.dll"
install -m 0755 "${BIN_DIR}/S2CoopPlus.dll" "${S2_GAME_DIR}/S2CoopPlus.dll"
if [[ -f "${S2_GAME_DIR}/S2CoopPlus.ini" ]]; then
    cp -p "${S2_GAME_DIR}/S2CoopPlus.ini" "${SNAP_DIR}/S2CoopPlus.ini"
    python3 - "${BIN_DIR}/S2CoopPlus.ini" "${S2_GAME_DIR}/S2CoopPlus.ini" <<'PYEOF'
import re, shutil, sys
from pathlib import Path

src, dst = Path(sys.argv[1]), Path(sys.argv[2])
old_map = {}
sec = ""
for line in dst.read_text(encoding="utf-8-sig", errors="replace").splitlines():
    t = line.strip()
    m_sec = re.match(r"^\[([^\]]+)\]$", t)
    if m_sec:
        sec = m_sec.group(1).strip().lower()
    else:
        m_kv = re.match(r"^([^;#=\s]+)\s*=\s*(.*)$", t)
        if m_kv:
            old_map[(sec, m_kv.group(1).strip().lower())] = m_kv.group(2).strip()

tpl_raw = src.read_text(encoding="utf-8")
eol = "\r\n" if "\r\n" in tpl_raw else "\n"
sec = ""
out_lines = []
preserved = 0
for line in tpl_raw.splitlines():
    t = line.strip()
    m_sec = re.match(r"^\[([^\]]+)\]$", t)
    if m_sec:
        sec = m_sec.group(1).strip().lower()
        out_lines.append(line)
        continue
    m_kv = re.match(r"^([^;#=\s]+)\s*=\s*(.*)$", t)
    if m_kv:
        k_orig, def_val = m_kv.group(1).strip(), m_kv.group(2).strip()
        prev = old_map.get((sec, k_orig.lower()))
        if prev is not None and prev != def_val:
            out_lines.append(f"{k_orig}={prev}")
            preserved += 1
            continue
    out_lines.append(line)

if preserved > 0:
    trailing = eol if tpl_raw.endswith(("\n", "\r\n")) else ""
    dst.write_text(eol.join(out_lines) + trailing, encoding="utf-8")
    print(f"[install_linux] Preserved {preserved} custom setting(s) in S2CoopPlus.ini")
else:
    shutil.copyfile(src, dst)
PYEOF
    chmod 0644 "${S2_GAME_DIR}/S2CoopPlus.ini"
else
    install -m 0644 "${BIN_DIR}/S2CoopPlus.ini" "${S2_GAME_DIR}/S2CoopPlus.ini"
fi

# Install Depot 777001_1001 cleanly
rm -rf "${DEPOT_DST}"
mkdir -p "${DEPOT_DST}"
cp -a "${DEPOT_SRC}/." "${DEPOT_DST}/"

# Idempotently update DepotSelection.json and Wine user.reg
python3 - "${DEPOT_SEL}" "${USER_REG}" <<'PYEOF'
import json
import sys
import time
from pathlib import Path

depot_sel_path = Path(sys.argv[1])
user_reg_path = Path(sys.argv[2])

# 1. Update DepotSelection.json
if depot_sel_path.is_file():
    sel_data = json.loads(depot_sel_path.read_text(encoding="utf-8-sig"))
else:
    sel_data = {
        "$type": "FlowFire.Framework.AssetManagement.Depots.DepotSelectorModel, Framework",
        "SelectedDepots": [],
    }

depots = sel_data.setdefault("SelectedDepots", [])
new_entry = {
    "$type": "FlowFire.Framework.AssetManagement.Depots.DepotSelection, Framework",
    "ID": {
        "$type": "FlowFire.Framework.AssetManagement.DepotID, Framework",
        "CreatorID": 777001,
        "ID": 1001,
    },
    "DepotName": "S2CoopPlus",
    "Selected": True,
    "Valid": True,
    "LoadedLocationType": 20,
}

replaced = False
for i, item in enumerate(depots):
    item_id = item.get("ID") or {}
    if (
        (item_id.get("CreatorID") == 777001 and item_id.get("ID") == 1001)
        or item.get("DepotName") == "S2CoopPlus"
    ):
        depots[i] = new_entry
        replaced = True
        break

if not replaced:
    depots.append(new_entry)

depot_sel_path.write_text(json.dumps(sel_data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

# 2. Idempotently update Wine user.reg
section_prefix = "[Software\\\\Wine\\\\AppDefaults\\\\Synthetik2.exe\\\\DllOverrides]"
now_sec = int(time.time())
filetime = (now_sec + 11644473600) * 10000000
time_line = f"#time={filetime:x}"

reg_raw = user_reg_path.read_text(encoding="utf-8", errors="surrogateescape")
line_sep = "\r\n" if "\r\n" in reg_raw else "\n"
lines = reg_raw.splitlines()

sec_idx = None
for idx, line in enumerate(lines):
    if line.startswith(section_prefix):
        sec_idx = idx
        break

if sec_idx is not None:
    end_idx = len(lines)
    for j in range(sec_idx + 1, len(lines)):
        if lines[j].startswith("["):
            end_idx = j
            break

    ver_idx = None
    for j in range(sec_idx + 1, end_idx):
        if lines[j].startswith('"version"='):
            ver_idx = j
            break

    if ver_idx is not None:
        lines[ver_idx] = '"version"="native,builtin"'
    else:
        insert_at = sec_idx + 1
        while insert_at < end_idx and lines[insert_at].startswith("#time="):
            insert_at += 1
        lines.insert(insert_at, '"version"="native,builtin"')
else:
    if lines and lines[-1] != "":
        lines.append("")
    lines.append(f"{section_prefix} {now_sec}")
    lines.append(time_line)
    lines.append('"version"="native,builtin"')

out_text = line_sep.join(lines) + line_sep
user_reg_path.write_text(out_text, encoding="utf-8", errors="surrogateescape")
PYEOF

echo "[install_linux] S2CoopPlus installed successfully."
echo "[install_linux] You can now launch Synthetik 2 normally from Steam."
echo "[install_linux] In-game settings menu: press [F8] (or click the corner settings button in menus) for the bilingual (RU / EN) S2CoopPlus.ini editor."
