#!/usr/bin/env bash
set -euo pipefail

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

Cleanly uninstalls S2CoopPlus from Synthetik 2 (Linux Steam / Proton) and restores
DepotSelection.json and user.reg from backups. Never touches Synthetik2.exe,
GameAssembly.dll, or NetFix* files.
EOF
            exit 0
            ;;
        *)
            echo "ERROR: Unknown argument: $arg" >&2
            exit 1
            ;;
    esac
done

is_game_running() {
    pgrep -u "$(id -u)" -x 'Synthetik2.exe' >/dev/null 2>&1 \
        || pgrep -u "$(id -u)" -f -i '^([A-Z]:\\|[^[:space:]]*[/\\])SYNTHETIK 2[/\\]Synthetik2\.exe' >/dev/null 2>&1
}

if is_game_running; then
    echo "ERROR: Synthetik2.exe is currently running. Please close the game before uninstalling." >&2
    exit 1
fi

BACKUP_ROOT="${S2_APPDATA_DIR}/.s2coopplus_backup"
DEPOT_DST="${S2_APPDATA_DIR}/Depots/777001_1001"
DEPOT_SEL="${S2_APPDATA_DIR}/DepotSelection.json"
USER_REG="${S2_PREFIX_DIR}/user.reg"

echo "[uninstall_linux] Target game dir : ${S2_GAME_DIR}"
echo "[uninstall_linux] Target AppData  : ${S2_APPDATA_DIR}"
echo "[uninstall_linux] Target user.reg : ${USER_REG}"

if [[ "${DRY_RUN}" -eq 1 ]]; then
    echo "[uninstall_linux] DRY-RUN mode: no files will be modified."
    echo "  - Would remove version.dll, S2CoopPlus.dll, S2CoopPlus.ini, S2CoopPlus.log, S2CoopPlus-prev.log from ${S2_GAME_DIR}/"
    echo "  - Would remove ${DEPOT_DST}"
    echo "  - Would restore ${DEPOT_SEL} and ${USER_REG} from ${BACKUP_ROOT}/ (or strip S2CoopPlus entries)"
    exit 0
fi

rm -f "${S2_GAME_DIR}/version.dll" \
      "${S2_GAME_DIR}/S2CoopPlus.dll" \
      "${S2_GAME_DIR}/S2CoopPlus.ini" \
      "${S2_GAME_DIR}/S2CoopPlus.log" \
      "${S2_GAME_DIR}/S2CoopPlus-prev.log"

rm -rf "${DEPOT_DST}"

# Restore DepotSelection.json from pristine backup if available, else remove 777001_1001 entry
if [[ -f "${BACKUP_ROOT}/DepotSelection.json.orig" ]]; then
    cp -p "${BACKUP_ROOT}/DepotSelection.json.orig" "${DEPOT_SEL}"
elif [[ -f "${DEPOT_SEL}" ]]; then
    python3 - "${DEPOT_SEL}" <<'PYEOF'
import json, sys
from pathlib import Path
p = Path(sys.argv[1])
data = json.loads(p.read_text(encoding="utf-8-sig"))
depots = data.get("SelectedDepots", [])
data["SelectedDepots"] = [
    d for d in depots
    if not (
        ((d.get("ID") or {}).get("CreatorID") == 777001 and (d.get("ID") or {}).get("ID") == 1001)
        or d.get("DepotName") == "S2CoopPlus"
    )
]
p.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
PYEOF
fi

# Restore user.reg from pristine backup if available, else remove "version"="native,builtin"
# (and prune the Synthetik2.exe\DllOverrides section if it becomes empty).
if [[ -f "${BACKUP_ROOT}/user.reg.orig" ]]; then
    cp -p "${BACKUP_ROOT}/user.reg.orig" "${USER_REG}"
elif [[ -f "${USER_REG}" ]]; then
    python3 - "${USER_REG}" <<'PYEOF'
import sys
from pathlib import Path
p = Path(sys.argv[1])
raw = p.read_text(encoding="utf-8", errors="surrogateescape")
line_sep = "\r\n" if "\r\n" in raw else "\n"
lines = raw.splitlines()
prefix = "[Software\\\\Wine\\\\AppDefaults\\\\Synthetik2.exe\\\\DllOverrides]"

out = []
i = 0
n = len(lines)
while i < n:
    line = lines[i]
    if line.startswith(prefix):
        j = i + 1
        while j < n and not lines[j].startswith("["):
            j += 1
        sec_body = [
            ln for ln in lines[i + 1 : j]
            if not ln.startswith('"version"=')
        ]
        has_entries = any(
            ln.strip() and not ln.startswith("#")
            for ln in sec_body
        )
        if has_entries:
            out.append(line)
            out.extend(sec_body)
        elif out and out[-1] == "":
            out.pop()
        i = j
        continue
    out.append(line)
    i += 1

p.write_text(line_sep.join(out) + (line_sep if out else ""), encoding="utf-8", errors="surrogateescape")
PYEOF
fi

echo "[uninstall_linux] S2CoopPlus cleanly removed. Stock binaries and NetFix* files untouched."
