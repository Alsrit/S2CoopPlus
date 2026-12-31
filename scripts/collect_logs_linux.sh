#!/usr/bin/env bash
set -euo pipefail

APP_ID="1471410"
MAX_CRASH_BYTES=$((25 * 1024 * 1024))
MAX_CRASH_DIRS=3

GAME_DIR="${SYNTHETIK2_GAME_DIR:-${S2_GAME_DIR:-}}"
APPDATA_DIR="${SYNTHETIK2_APPDATA_DIR:-${S2_APPDATA_DIR:-}}"
PREFIX_DIR="${S2_PREFIX_DIR:-}"
OUTPUT_PATH=""
DRY_RUN=0

usage() {
    cat <<'EOF'
Usage: collect_logs_linux.sh [OPTIONS]

Collects S2CoopPlus and Synthetik 2 diagnostic logs into a .tar.gz archive
for troubleshooting (Linux Steam / Proton).

Options:
  -o, --output <path>       Output archive path
                            (default: ./S2CoopPlus-Logs-YYYYMMDD-HHMMSS.tar.gz)
      --game-dir <path>     Override SYNTHETIK 2 install directory
      --appdata-dir <path>  Override Proton FlowFire/Synthetik2 AppData directory
      --dry-run             Show detected paths and files without creating an archive
  -h, --help                Show this help message

Environment overrides:
  SYNTHETIK2_GAME_DIR / S2_GAME_DIR
  SYNTHETIK2_APPDATA_DIR / S2_APPDATA_DIR
  S2_PREFIX_DIR
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        -o|--output)
            if [[ $# -lt 2 ]]; then
                echo "ERROR: $1 requires a file path argument." >&2
                exit 1
            fi
            OUTPUT_PATH="$2"
            shift 2
            ;;
        --game-dir)
            if [[ $# -lt 2 ]]; then
                echo "ERROR: $1 requires a directory path argument." >&2
                exit 1
            fi
            GAME_DIR="$2"
            shift 2
            ;;
        --appdata-dir)
            if [[ $# -lt 2 ]]; then
                echo "ERROR: $1 requires a directory path argument." >&2
                exit 1
            fi
            APPDATA_DIR="$2"
            shift 2
            ;;
        --dry-run)
            DRY_RUN=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "ERROR: Unknown argument: $1" >&2
            usage >&2
            exit 1
            ;;
    esac
done

redact_path() {
    local p="$1"
    if [[ -n "${HOME:-}" && "${p}" == "${HOME}"* ]]; then
        printf '~%s' "${p#"${HOME}"}"
    else
        printf '%s' "${p}"
    fi
}

# Build deduplicated list of candidate Steam steamapps directories
STEAMAPPS_CANDIDATES=()
add_steamapps_candidate() {
    local dir="$1"
    [[ -d "${dir}" ]] || return 0
    local existing
    for existing in "${STEAMAPPS_CANDIDATES[@]:-}"; do
        [[ "${existing}" == "${dir}" ]] && return 0
    done
    STEAMAPPS_CANDIDATES+=("${dir}")
}

discover_steamapps() {
    local root sa vdf lib
    local steam_roots=(
        "${HOME}/.local/share/Steam"
        "${HOME}/.steam/steam"
        "${HOME}/.steam/root"
        "${HOME}/.var/app/com.valvesoftware.Steam/.local/share/Steam"
        "${HOME}/snap/steam/common/.local/share/Steam"
        "${HOME}/Games/SteamLibrary"
    )
    for root in "${steam_roots[@]}"; do
        sa="${root}/steamapps"
        add_steamapps_candidate "${sa}"
        vdf="${sa}/libraryfolders.vdf"
        if [[ -f "${vdf}" ]]; then
            while IFS= read -r lib; do
                [[ -n "${lib}" ]] || continue
                add_steamapps_candidate "${lib}/steamapps"
            done < <(sed -nE 's/^[[:space:]]*"path"[[:space:]]+"([^"]+)".*$/\1/p' "${vdf}" | sed 's|\\\\|/|g')
        fi
    done
}

extract_acf_value() {
    local acf="$1"
    local key="$2"
    [[ -f "${acf}" ]] || return 0
    sed -nE "s/^[[:space:]]*\"${key}\"[[:space:]]+\"([^\"]+)\".*$/\1/p" "${acf}" | head -n 1
}

discover_steamapps

STEAMAPPS_FOUND=""
if [[ -z "${GAME_DIR}" ]]; then
    for sa in "${STEAMAPPS_CANDIDATES[@]:-}"; do
        acf="${sa}/appmanifest_${APP_ID}.acf"
        if [[ -f "${acf}" ]]; then
            inst="$(extract_acf_value "${acf}" "installdir")"
            if [[ -n "${inst}" && -f "${sa}/common/${inst}/Synthetik2.exe" ]]; then
                GAME_DIR="${sa}/common/${inst}"
                STEAMAPPS_FOUND="${sa}"
                break
            fi
        fi
        if [[ -f "${sa}/common/SYNTHETIK 2/Synthetik2.exe" ]]; then
            GAME_DIR="${sa}/common/SYNTHETIK 2"
            STEAMAPPS_FOUND="${sa}"
            break
        fi
    done
else
    maybe_sa="$(dirname "$(dirname "${GAME_DIR}")")"
    if [[ -d "${maybe_sa}" && ( -f "${maybe_sa}/appmanifest_${APP_ID}.acf" || -d "${maybe_sa}/compatdata/${APP_ID}" ) ]]; then
        STEAMAPPS_FOUND="${maybe_sa}"
    fi
fi

COMPAT_DIR=""
if [[ -n "${PREFIX_DIR}" && -d "${PREFIX_DIR}" ]]; then
    COMPAT_DIR="$(dirname "${PREFIX_DIR}")"
elif [[ -n "${APPDATA_DIR}" && "${APPDATA_DIR}" == */compatdata/"${APP_ID}"/pfx/* ]]; then
    COMPAT_DIR="${APPDATA_DIR%%/pfx/*}"
    PREFIX_DIR="${COMPAT_DIR}/pfx"
else
    if [[ -n "${STEAMAPPS_FOUND}" && -d "${STEAMAPPS_FOUND}/compatdata/${APP_ID}/pfx" ]]; then
        COMPAT_DIR="${STEAMAPPS_FOUND}/compatdata/${APP_ID}"
        PREFIX_DIR="${COMPAT_DIR}/pfx"
    else
        for sa in "${STEAMAPPS_CANDIDATES[@]:-}"; do
            if [[ -d "${sa}/compatdata/${APP_ID}/pfx" ]]; then
                COMPAT_DIR="${sa}/compatdata/${APP_ID}"
                PREFIX_DIR="${COMPAT_DIR}/pfx"
                break
            fi
        done
    fi
fi

if [[ -z "${APPDATA_DIR}" && -n "${PREFIX_DIR}" ]]; then
    APPDATA_DIR="${PREFIX_DIR}/drive_c/users/steamuser/AppData/LocalLow/FlowFire/Synthetik2"
fi

if [[ -z "${STEAMAPPS_FOUND}" ]]; then
    for sa in "${STEAMAPPS_CANDIDATES[@]:-}"; do
        if [[ -f "${sa}/appmanifest_${APP_ID}.acf" ]]; then
            STEAMAPPS_FOUND="${sa}"
            break
        fi
    done
fi

if [[ -z "${GAME_DIR}" && -z "${APPDATA_DIR}" ]]; then
    echo "ERROR: Could not auto-detect Synthetik 2 or its Proton prefix." >&2
    echo "Re-run with --game-dir <path> and/or --appdata-dir <path> (or set SYNTHETIK2_GAME_DIR / SYNTHETIK2_APPDATA_DIR)." >&2
    exit 1
fi

TS_UTC="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
TS_FILE="$(date +%Y%m%d-%H%M%S)"
BUNDLE_NAME="S2CoopPlus-Logs-${TS_FILE}"
if [[ -z "${OUTPUT_PATH}" ]]; then
    OUTPUT_PATH="./${BUNDLE_NAME}.tar.gz"
fi

# Collect primary file list: "src_path|archive_rel_path"
COLLECT_ITEMS=()
MISSING_ITEMS=()

check_collect_file() {
    local src="$1"
    local rel="$2"
    if [[ -n "${src}" && -f "${src}" ]]; then
        COLLECT_ITEMS+=("${src}|${rel}")
    else
        MISSING_ITEMS+=("${rel}")
    fi
}

check_collect_file "${GAME_DIR:+${GAME_DIR}/S2CoopPlus.log}" "S2CoopPlus.log"
check_collect_file "${GAME_DIR:+${GAME_DIR}/S2CoopPlus-prev.log}" "S2CoopPlus-prev.log"
check_collect_file "${GAME_DIR:+${GAME_DIR}/S2CoopPlus.ini}" "S2CoopPlus.ini"
check_collect_file "${APPDATA_DIR:+${APPDATA_DIR}/Player.log}" "Player.log"
check_collect_file "${APPDATA_DIR:+${APPDATA_DIR}/Player-prev.log}" "Player-prev.log"
check_collect_file "${APPDATA_DIR:+${APPDATA_DIR}/DepotSelection.json}" "DepotSelection.json"

# Scan recent Unity crash folders (text reports <=25MB only; metadata only for crash.dmp / >25MB files)
CRASH_META_LINES=()
scan_crash_root() {
    local root="$1"
    local tag="$2"
    [[ -d "${root}" ]] || return 0
    local count=0
    local cdir cname f fbase fsize fmtime
    while IFS= read -r cdir; do
        [[ -n "${cdir}" && -d "${cdir}" ]] || continue
        count=$((count + 1))
        [[ "${count}" -le "${MAX_CRASH_DIRS}" ]] || break
        cname="$(basename "${cdir}")"
        while IFS= read -r f; do
            [[ -n "${f}" && -f "${f}" ]] || continue
            fbase="$(basename "${f}")"
            fsize="$(stat -c %s "${f}" 2>/dev/null || wc -c < "${f}")"
            fmtime="$(date -u -r "${f}" +%Y-%m-%dT%H:%M:%SZ 2>/dev/null || echo unknown)"
            case "${fbase,,}" in
                error.log|report.ini|crash.txt|*.log|*.txt)
                    if [[ "${fsize}" -le "${MAX_CRASH_BYTES}" ]]; then
                        COLLECT_ITEMS+=("${f}|crashes/${tag}_${cname}/${fbase}")
                    else
                        CRASH_META_LINES+=("  skipped_large: crashes/${tag}_${cname}/${fbase} (${fsize} bytes, mtime=${fmtime})")
                    fi
                    ;;
                *)
                    CRASH_META_LINES+=("  metadata_only: crashes/${tag}_${cname}/${fbase} (${fsize} bytes, mtime=${fmtime})")
                    ;;
            esac
        done < <(find "${cdir}" -maxdepth 1 -type f | sort)
    done < <(find "${root}" -mindepth 1 -maxdepth 1 -type d -printf '%T@ %p\n' 2>/dev/null | sort -rn | cut -d' ' -f2-)
}

if [[ -n "${APPDATA_DIR}" ]]; then
    scan_crash_root "${APPDATA_DIR}/Crashes" "appdata"
fi
if [[ -n "${PREFIX_DIR}" ]]; then
    scan_crash_root "${PREFIX_DIR}/drive_c/users/steamuser/AppData/Local/Temp/FlowFire/Synthetik2/Crashes" "temp"
fi

file_sha256_info() {
    local path="$1"
    if [[ -z "${path}" || ! -f "${path}" ]]; then
        echo "MISSING"
        return 0
    fi
    local sz hash
    sz="$(stat -c %s "${path}" 2>/dev/null || wc -c < "${path}")"
    if command -v sha256sum >/dev/null 2>&1; then
        hash="$(sha256sum "${path}" | awk '{print $1}')"
    elif command -v shasum >/dev/null 2>&1; then
        hash="$(shasum -a 256 "${path}" | awk '{print $1}')"
    else
        hash="unavailable"
    fi
    printf '%s  (%s bytes)\n' "${hash}" "${sz}"
}

build_diagnostics() {
    local os_pretty="unknown"
    if [[ -f /etc/os-release ]]; then
        os_pretty="$(sed -nE 's/^PRETTY_NAME="?([^"]+)"?$/\1/p' /etc/os-release | head -n 1)"
        [[ -n "${os_pretty}" ]] || os_pretty="unknown"
    fi
    local build_id="unknown"
    if [[ -n "${STEAMAPPS_FOUND}" && -f "${STEAMAPPS_FOUND}/appmanifest_${APP_ID}.acf" ]]; then
        local bid
        bid="$(extract_acf_value "${STEAMAPPS_FOUND}/appmanifest_${APP_ID}.acf" "buildid")"
        [[ -n "${bid}" ]] && build_id="${bid}"
    fi
    local proton_ver="unknown"
    if [[ -n "${COMPAT_DIR}" && -f "${COMPAT_DIR}/version" ]]; then
        proton_ver="$(tr -d '\r\n' < "${COMPAT_DIR}/version")"
    fi
    local depot_dir="${APPDATA_DIR:+${APPDATA_DIR}/Depots/777001_1001}"
    local depot_count="0"
    if [[ -n "${depot_dir}" && -d "${depot_dir}" ]]; then
        depot_count="$(find "${depot_dir}" -type f | wc -l | tr -d '[:space:]')"
    fi

    cat <<EOF
S2CoopPlus Diagnostic Summary (Linux / Proton)
==============================================
Collected UTC   : ${TS_UTC}
OS              : ${os_pretty}
Kernel          : $(uname -srmo)
Steam AppID     : ${APP_ID}
Steam BuildID   : ${build_id}
Proton Version  : ${proton_ver}
Game Dir        : $(redact_path "${GAME_DIR:-NOT FOUND}")
AppData Dir     : $(redact_path "${APPDATA_DIR:-NOT FOUND}")
Depot 777001_1001 Files : ${depot_count}

File Integrity (SHA-256)
------------------------
version.dll            : $(file_sha256_info "${GAME_DIR:+${GAME_DIR}/version.dll}")
S2CoopPlus.dll         : $(file_sha256_info "${GAME_DIR:+${GAME_DIR}/S2CoopPlus.dll}")
S2CoopPlus.ini         : $(file_sha256_info "${GAME_DIR:+${GAME_DIR}/S2CoopPlus.ini}")
S2CoopPlus_events.json : $(file_sha256_info "${depot_dir:+${depot_dir}/S2CoopPlus_events.json}")

Collected Files
---------------
EOF
    local item rel
    for item in "${COLLECT_ITEMS[@]:-}"; do
        [[ -n "${item}" ]] || continue
        rel="${item#*|}"
        echo "  + ${rel}"
    done
    if [[ "${#MISSING_ITEMS[@]}" -gt 0 ]]; then
        echo ""
        echo "Not Present (Skipped)"
        echo "---------------------"
        for rel in "${MISSING_ITEMS[@]}"; do
            echo "  - ${rel}"
        done
    fi
    if [[ "${#CRASH_META_LINES[@]}" -gt 0 ]]; then
        echo ""
        echo "Crash Dump Metadata (Binaries Not Bundled)"
        echo "------------------------------------------"
        local line
        for line in "${CRASH_META_LINES[@]}"; do
            echo "${line}"
        done
    fi
}

echo "[collect_logs] Game Dir    : $(redact_path "${GAME_DIR:-NOT FOUND}")"
echo "[collect_logs] AppData Dir : $(redact_path "${APPDATA_DIR:-NOT FOUND}")"
echo "[collect_logs] Output      : ${OUTPUT_PATH}"

if [[ "${DRY_RUN}" -eq 1 ]]; then
    echo "[collect_logs] DRY-RUN mode: no archive will be created."
    echo ""
    build_diagnostics
    exit 0
fi

STAGE_ROOT="$(mktemp -d)"
trap 'rm -rf "${STAGE_ROOT}"' EXIT

STAGE_BUNDLE="${STAGE_ROOT}/${BUNDLE_NAME}"
mkdir -p "${STAGE_BUNDLE}"

build_diagnostics > "${STAGE_BUNDLE}/diagnostics.txt"

for item in "${COLLECT_ITEMS[@]:-}"; do
    [[ -n "${item}" ]] || continue
    src="${item%%|*}"
    rel="${item#*|}"
    dst="${STAGE_BUNDLE}/${rel}"
    mkdir -p "$(dirname "${dst}")"
    cp -p "${src}" "${dst}"
done

out_parent="$(dirname "${OUTPUT_PATH}")"
mkdir -p "${out_parent}"
tar -czf "${OUTPUT_PATH}" -C "${STAGE_ROOT}" "${BUNDLE_NAME}"

out_size="$(stat -c %s "${OUTPUT_PATH}" 2>/dev/null || wc -c < "${OUTPUT_PATH}")"
echo "[collect_logs] Archive created: ${OUTPUT_PATH} (${out_size} bytes)"
echo "[collect_logs] Included ${#COLLECT_ITEMS[@]} log/config file(s) + diagnostics.txt."
