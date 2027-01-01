#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

S2_GAME_DIR="${S2_GAME_DIR:-/home/vaniab/Games/SteamLibrary/steamapps/common/SYNTHETIK 2}"
S2_COMPAT_DATA="${S2_COMPAT_DATA:-/home/vaniab/Games/SteamLibrary/steamapps/compatdata/1471410}"
S2_PREFIX_DIR="${S2_PREFIX_DIR:-${S2_COMPAT_DATA}/pfx}"
S2_APPDATA_DIR="${S2_APPDATA_DIR:-${S2_PREFIX_DIR}/drive_c/users/steamuser/AppData/LocalLow/FlowFire/Synthetik2}"
STEAM_CLIENT_DIR="${STEAM_CLIENT_DIR:-/home/vaniab/.local/share/Steam}"
PROTON_DIR="${PROTON_DIR:-${STEAM_CLIENT_DIR}/steamapps/common/Proton - Experimental}"
PROTON_BIN="${PROTON_DIR}/proton"
PROTON_WINESERVER="${PROTON_DIR}/files/bin/wineserver"
VERIFY_DIR="${REPO_ROOT}/build/verify"
TIMEOUT_SEC="${VERIFY_TIMEOUT_SEC:-90}"

is_game_running() {
    pgrep -u "$(id -u)" -x 'Synthetik2.exe' >/dev/null 2>&1 \
        || pgrep -u "$(id -u)" -f -i '^([A-Z]:\\|[^[:space:]]*[/\\])SYNTHETIK 2[/\\]Synthetik2\.exe' >/dev/null 2>&1
}

kill_game_processes() {
    pkill -TERM -u "$(id -u)" -x 'Synthetik2.exe' >/dev/null 2>&1 || true
    pkill -TERM -u "$(id -u)" -f -i '^([A-Z]:\\|[^[:space:]]*[/\\])SYNTHETIK 2[/\\]Synthetik2\.exe' >/dev/null 2>&1 || true
}

if is_game_running; then
    echo "ERROR: Synthetik2.exe is already running. Aborting headless verification." >&2
    exit 1
fi

for req in \
    "${S2_GAME_DIR}/Synthetik2.exe" \
    "${S2_GAME_DIR}/version.dll" \
    "${S2_GAME_DIR}/S2CoopPlus.dll" \
    "${S2_GAME_DIR}/S2CoopPlus.ini" \
    "${S2_APPDATA_DIR}/Depots/777001_1001/Configurations/777001_1001.json" \
    "${S2_APPDATA_DIR}/Depots/777001_1001/S2CoopPlus_events.json" \
    "${PROTON_BIN}"
do
    if [[ ! -e "${req}" ]]; then
        echo "ERROR: Missing prerequisite: ${req}" >&2
        exit 1
    fi
done

mkdir -p "${VERIFY_DIR}"
LOG_BACKUP_DIR="$(mktemp -d)"
XVFB_PID=""
PROTON_PID=""
DID_RESTORE=0

restore_user_logs() {
    if [[ "${DID_RESTORE}" -eq 1 ]]; then
        return
    fi
    DID_RESTORE=1

    # Terminate only our spawned game & prefix wineserver (never touch zapret-synthetik2 or Steam)
    if is_game_running; then
        kill_game_processes
        sleep 1
        pkill -KILL -u "$(id -u)" -x 'Synthetik2.exe' >/dev/null 2>&1 || true
        pkill -KILL -u "$(id -u)" -f -i '^([A-Z]:\\|[^[:space:]]*[/\\])SYNTHETIK 2[/\\]Synthetik2\.exe' >/dev/null 2>&1 || true
    fi
    if [[ -n "${PROTON_PID}" ]] && kill -0 "${PROTON_PID}" 2>/dev/null; then
        kill -TERM "${PROTON_PID}" >/dev/null 2>&1 || true
    fi
    if [[ -x "${PROTON_WINESERVER}" ]]; then
        WINEPREFIX="${S2_PREFIX_DIR}" "${PROTON_WINESERVER}" -k >/dev/null 2>&1 || true
    fi
    if [[ -n "${XVFB_PID}" ]] && kill -0 "${XVFB_PID}" 2>/dev/null; then
        kill -TERM "${XVFB_PID}" >/dev/null 2>&1 || true
        wait "${XVFB_PID}" 2>/dev/null || true
    fi

    # Restore original user logs if they existed before verification
    if [[ -f "${LOG_BACKUP_DIR}/Player.log" ]]; then
        cp -p "${LOG_BACKUP_DIR}/Player.log" "${S2_APPDATA_DIR}/Player.log"
    else
        rm -f "${S2_APPDATA_DIR}/Player.log"
    fi
    if [[ -f "${LOG_BACKUP_DIR}/Player-prev.log" ]]; then
        cp -p "${LOG_BACKUP_DIR}/Player-prev.log" "${S2_APPDATA_DIR}/Player-prev.log"
    else
        rm -f "${S2_APPDATA_DIR}/Player-prev.log"
    fi
    if [[ -f "${LOG_BACKUP_DIR}/S2CoopPlus.log" ]]; then
        cp -p "${LOG_BACKUP_DIR}/S2CoopPlus.log" "${S2_GAME_DIR}/S2CoopPlus.log"
    else
        rm -f "${S2_GAME_DIR}/S2CoopPlus.log"
    fi
    if [[ -f "${LOG_BACKUP_DIR}/S2CoopPlus.ini" ]]; then
        cp -p "${LOG_BACKUP_DIR}/S2CoopPlus.ini" "${S2_GAME_DIR}/S2CoopPlus.ini"
    fi

    rm -rf "${LOG_BACKUP_DIR}"
}
trap restore_user_logs EXIT INT TERM

# Back up user's existing logs and S2CoopPlus.ini
if [[ -f "${S2_APPDATA_DIR}/Player.log" ]]; then
    cp -p "${S2_APPDATA_DIR}/Player.log" "${LOG_BACKUP_DIR}/Player.log"
fi
if [[ -f "${S2_APPDATA_DIR}/Player-prev.log" ]]; then
    cp -p "${S2_APPDATA_DIR}/Player-prev.log" "${LOG_BACKUP_DIR}/Player-prev.log"
fi
if [[ -f "${S2_GAME_DIR}/S2CoopPlus.log" ]]; then
    cp -p "${S2_GAME_DIR}/S2CoopPlus.log" "${LOG_BACKUP_DIR}/S2CoopPlus.log"
fi
cp -p "${S2_GAME_DIR}/S2CoopPlus.ini" "${LOG_BACKUP_DIR}/S2CoopPlus.ini"
PRE_INI_SHA256="$(sha256sum "${S2_GAME_DIR}/S2CoopPlus.ini" | awk '{print $1}')"

# Clear logs so verification reads strictly this fresh run
rm -f "${S2_APPDATA_DIR}/Player.log" "${S2_GAME_DIR}/S2CoopPlus.log"

# Select an unused Xvfb display
DISP=""
for cand in 99 98 97 96 95; do
    if [[ ! -e "/tmp/.X${cand}-lock" && ! -S "/tmp/.X11-unix/X${cand}" ]]; then
        DISP="${cand}"
        break
    fi
done
if [[ -z "${DISP}" ]]; then
    echo "ERROR: No free X display (:95-:99) for Xvfb." >&2
    exit 1
fi

echo "[verify] Starting headless Xvfb :${DISP}..."
Xvfb ":${DISP}" -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
XVFB_PID=$!

for _ in $(seq 1 50); do
    if [[ -S "/tmp/.X11-unix/X${DISP}" ]]; then
        break
    fi
    sleep 0.1
done
if [[ ! -S "/tmp/.X11-unix/X${DISP}" ]]; then
    echo "ERROR: Xvfb :${DISP} failed to start." >&2
    exit 1
fi

echo "[verify] Launching Synthetik2.exe via Proton Experimental (-batchmode, S2CP_SELFTEST=1, timeout=${TIMEOUT_SEC}s)..."
(
    cd "${S2_GAME_DIR}"
    exec env \
        STEAM_COMPAT_DATA_PATH="${S2_COMPAT_DATA}" \
        STEAM_COMPAT_CLIENT_INSTALL_PATH="${STEAM_CLIENT_DIR}" \
        SteamAppId="1471410" \
        SteamGameId="1471410" \
        DISPLAY=":${DISP}" \
        S2CP_SELFTEST="1" \
        WINEDLLOVERRIDES="version=n,b" \
        WINEDEBUG="-all" \
        "${PROTON_BIN}" run "${S2_GAME_DIR}/Synthetik2.exe" -batchmode \
        >"${VERIFY_DIR}/proton_stdout.log" 2>&1
) &
PROTON_PID=$!

READY_MOD=0
READY_DEPOT=0
READY_SELFTEST=0
DEADLINE=$(( $(date +%s) + TIMEOUT_SEC ))
while [[ $(date +%s) -lt ${DEADLINE} ]]; do
    if [[ -f "${S2_GAME_DIR}/S2CoopPlus.log" ]]; then
        if grep -q "S2CoopPlus READY" "${S2_GAME_DIR}/S2CoopPlus.log"; then
            READY_MOD=1
        fi
        if grep -qE "S2CP_SELFTEST (PASS|FAIL)" "${S2_GAME_DIR}/S2CoopPlus.log"; then
            READY_SELFTEST=1
        fi
    fi
    if [[ -f "${S2_APPDATA_DIR}/Player.log" ]] && grep -qE "777001_1001|S2CoopPlus" "${S2_APPDATA_DIR}/Player.log"; then
        READY_DEPOT=1
    fi
    if [[ "${READY_MOD}" -eq 1 && "${READY_DEPOT}" -eq 1 && "${READY_SELFTEST}" -eq 1 ]]; then
        # Give Unity 2 more seconds to finish initial depot registration & log flush cleanly
        sleep 2
        break
    fi
    if ! kill -0 "${PROTON_PID}" 2>/dev/null; then
        break
    fi
    sleep 0.5
done

# Gracefully terminate game & prefix wineserver before capturing verification copies
if is_game_running; then
    kill_game_processes
    sleep 1
    pkill -KILL -u "$(id -u)" -x 'Synthetik2.exe' >/dev/null 2>&1 || true
    pkill -KILL -u "$(id -u)" -f -i '^([A-Z]:\\|[^[:space:]]*[/\\])SYNTHETIK 2[/\\]Synthetik2\.exe' >/dev/null 2>&1 || true
fi
if [[ -x "${PROTON_WINESERVER}" ]]; then
    WINEPREFIX="${S2_PREFIX_DIR}" "${PROTON_WINESERVER}" -k >/dev/null 2>&1 || true
fi
wait "${PROTON_PID}" 2>/dev/null || true
PROTON_PID=""

if [[ -f "${S2_GAME_DIR}/S2CoopPlus.log" ]]; then
    cp -f "${S2_GAME_DIR}/S2CoopPlus.log" "${VERIFY_DIR}/S2CoopPlus.log"
fi
if [[ -f "${S2_APPDATA_DIR}/Player.log" ]]; then
    cp -f "${S2_APPDATA_DIR}/Player.log" "${VERIFY_DIR}/Player.log"
fi
POST_INI_SHA256=""
if [[ -f "${S2_GAME_DIR}/S2CoopPlus.ini" ]]; then
    POST_INI_SHA256="$(sha256sum "${S2_GAME_DIR}/S2CoopPlus.ini" | awk '{print $1}')"
fi

# Restore user's original logs and S2CoopPlus.ini immediately
restore_user_logs

# Assertions on captured verification logs
echo "[verify] Checking build/verify/S2CoopPlus.log and build/verify/Player.log..."
if [[ ! -f "${VERIFY_DIR}/S2CoopPlus.log" ]]; then
    echo "FAIL: S2CoopPlus.log was not created during Proton launch." >&2
    exit 1
fi
if [[ ! -f "${VERIFY_DIR}/Player.log" ]]; then
    echo "FAIL: Player.log was not created during Proton launch." >&2
    exit 1
fi

grep -q "S2CoopPlus v1.3 initializing" "${VERIFY_DIR}/S2CoopPlus.log" || {
    echo "FAIL: Missing v1.3 initialization banner in S2CoopPlus.log" >&2
    exit 1
}
grep -q "S2CoopPlus READY" "${VERIFY_DIR}/S2CoopPlus.log" || {
    echo "FAIL: Missing 'S2CoopPlus READY' in S2CoopPlus.log" >&2
    cat "${VERIFY_DIR}/S2CoopPlus.log" >&2
    exit 1
}
grep -q "S2CoopPlus READY.*events=30" "${VERIFY_DIR}/S2CoopPlus.log" || {
    echo "FAIL: S2CoopPlus READY did not report events=30" >&2
    cat "${VERIFY_DIR}/S2CoopPlus.log" >&2
    exit 1
}
grep -q "net_hooks=OK" "${VERIFY_DIR}/S2CoopPlus.log" || {
    echo "FAIL: net_hooks did not report OK" >&2
    exit 1
}
grep -q "gameplay_hooks=OK" "${VERIFY_DIR}/S2CoopPlus.log" || {
    echo "FAIL: gameplay_hooks did not report OK" >&2
    exit 1
}
for hook_pat in \
    "Hooked CompendiumCollection\.Set" \
    "Hooked CompendiumCollectionAvailableOptionsTab\.Initialize" \
    "Hooked CompendiumUI\.ShowCompendium" \
    "Hooked CompendiumEntryUIBase\.Show" \
    "Hooked CompendiumEntryStatOccurence\.GetValue" \
    "Hooked Synthetik2Constants\.\.ctor" \
    "Hooked S2PlayerProfile\.InitializeProfile" \
    "Hooked S2LobbyDiffModMgr\.InitSelectedWithLastLoaded" \
    "Hooked S2LobbyDiffModMgr\.GetSwappableDiffModifiers" \
    "Hooked SteamP2PConnector\.ScheduleConnectRetry" \
    "Hooked S2LobbyManager\.JoinOtherMultiplayerLobby"
do
    grep -qE "${hook_pat}" "${VERIFY_DIR}/S2CoopPlus.log" || {
        echo "FAIL: Missing v1.3 hook initialization matching /${hook_pat}/ in S2CoopPlus.log" >&2
        cat "${VERIFY_DIR}/S2CoopPlus.log" >&2
        exit 1
    }
done
if grep -q "S2CP_SELFTEST FAIL" "${VERIFY_DIR}/S2CoopPlus.log"; then
    echo "FAIL: S2CP_SELFTEST FAIL reported in S2CoopPlus.log:" >&2
    grep -E "S2CP_SELFTEST" "${VERIFY_DIR}/S2CoopPlus.log" >&2
    exit 1
fi
grep -q "S2CP_SELFTEST PASS" "${VERIFY_DIR}/S2CoopPlus.log" || {
    echo "FAIL: Missing 'S2CP_SELFTEST PASS' in S2CoopPlus.log" >&2
    cat "${VERIFY_DIR}/S2CoopPlus.log" >&2
    exit 1
}
if grep -qiE "VEH CAUGHT|VEH caught|FATAL|\[ERR \]|Managed exception|N4 Caught" "${VERIFY_DIR}/S2CoopPlus.log"; then
    echo "FAIL: Errors/VEH/exception faults found in S2CoopPlus.log:" >&2
    grep -iE "VEH CAUGHT|VEH caught|FATAL|\[ERR \]|Managed exception|N4 Caught" "${VERIFY_DIR}/S2CoopPlus.log" >&2
    exit 1
fi

grep -qE "777001_1001|S2CoopPlus" "${VERIFY_DIR}/Player.log" || {
    echo "FAIL: Depot 777001_1001 / S2CoopPlus not seen in Player.log" >&2
    exit 1
}
if grep -qE "Crash!!!|SIGSEGV|Got a SIGABRT|InvalidOperationException|MissingMethodException|MissingFieldException|TypeLoadException|EntryPointNotFoundException" "${VERIFY_DIR}/Player.log"; then
    echo "FAIL: Crash or managed exception signature detected in Player.log:" >&2
    grep -E "Crash!!!|SIGSEGV|Got a SIGABRT|InvalidOperationException|MissingMethodException|MissingFieldException|TypeLoadException|EntryPointNotFoundException" "${VERIFY_DIR}/Player.log" >&2
    exit 1
fi
if grep -qiE "(777001_1001.*(exception|error|failed to load|could not deserialize)|(exception|error|failed to load|could not deserialize).*777001_1001)" "${VERIFY_DIR}/Player.log"; then
    echo "FAIL: Depot 777001_1001 deserialization/load error detected in Player.log:" >&2
    grep -iE "(777001_1001.*(exception|error|failed to load|could not deserialize)|(exception|error|failed to load|could not deserialize).*777001_1001)" "${VERIFY_DIR}/Player.log" >&2
    exit 1
fi
if [[ -z "${POST_INI_SHA256}" || "${POST_INI_SHA256}" != "${PRE_INI_SHA256}" ]]; then
    echo "FAIL: S2CoopPlus.ini SHA-256 changed during S2CP_SELFTEST (pre=${PRE_INI_SHA256}, post=${POST_INI_SHA256:-missing})" >&2
    exit 1
fi

echo "[verify] PASS: Headless Proton Experimental launch verified (S2CoopPlus READY, S2CP_SELFTEST PASS, S2CoopPlus.ini SHA-256 preserved=${PRE_INI_SHA256})!"
echo "--- Key lines from build/verify/S2CoopPlus.log ---"
grep -E "initializing|Net hooks|Gameplay hooks|Compendium|DifficultyModifiersSwitchableSlots|Synthetik2Constants|S2LobbyDiffModMgr|READY|S2CP_SELFTEST" "${VERIFY_DIR}/S2CoopPlus.log" || cat "${VERIFY_DIR}/S2CoopPlus.log"
echo "--- Key lines from build/verify/Player.log ---"
grep -E "777001_1001|S2CoopPlus|Depot" "${VERIFY_DIR}/Player.log" | head -n 20 || true
