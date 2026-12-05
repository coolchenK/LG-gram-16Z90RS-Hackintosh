#!/usr/bin/env bash
set -euo pipefail

# Installer for LG gram Style 16 user-space cooling tools (`lgfan` + `lgfan-hud` LaunchAgent)
# Installs:
#   - /usr/local/bin/lgfan
#   - /usr/local/libexec/lgfan-hud
#   - ~/Library/LaunchAgents/com.lggram.lgfan-hud.plist

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"

CLI_DST="/usr/local/bin/lgfan"
HUD_DST="/usr/local/libexec/lgfan-hud"
PLIST_SRC="${SCRIPT_DIR}/com.lggram.lgfan-hud.plist"
PLIST_LABEL="com.lggram.lgfan-hud"
AGENT_DIR="${HOME}/Library/LaunchAgents"
PLIST_DST="${AGENT_DIR}/${PLIST_LABEL}.plist"
GUI_DOMAIN="gui/$(id -u)"

ACTION="install"
DRY_RUN=0

usage() {
    cat <<EOF
Usage: $(basename "$0") [options]

Options:
  --build-dir <dir>   Directory containing compiled lgfan and lgfan-hud (default: ${BUILD_DIR})
  --uninstall         Unload LaunchAgent and remove installed binaries/plist
  --dry-run           Print planned commands without making changes
  -h, --help          Show this help
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-dir)
            [[ $# -ge 2 ]] || { echo "Error: --build-dir requires a path" >&2; exit 2; }
            BUILD_DIR="$2"
            shift 2
            ;;
        --uninstall)
            ACTION="uninstall"
            shift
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
            echo "Error: Unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

run_cmd() {
    if [[ "${DRY_RUN}" -eq 1 ]]; then
        echo "[dry-run] $*"
    else
        "$@"
    fi
}

run_root_cmd() {
    if [[ "$(id -u)" -eq 0 ]]; then
        run_cmd "$@"
    elif [[ -w "/usr/local/bin" && ( -w "/usr/local/libexec" || ! -e "/usr/local/libexec" ) ]]; then
        if [[ -w "/usr/local" ]]; then
            run_cmd "$@"
        else
            run_cmd sudo "$@"
        fi
    else
        run_cmd sudo "$@"
    fi
}

if [[ "${ACTION}" == "uninstall" ]]; then
    echo "Uninstalling lgfan CLI and lgfan-hud LaunchAgent..."
    if [[ "${DRY_RUN}" -eq 1 ]]; then
        echo "[dry-run] launchctl bootout ${GUI_DOMAIN} ${PLIST_DST} || true"
    else
        launchctl bootout "${GUI_DOMAIN}" "${PLIST_DST}" >/dev/null 2>&1 || true
    fi
    run_cmd rm -f "${PLIST_DST}"
    run_root_cmd rm -f "${CLI_DST}" "${HUD_DST}"
    echo "Done. lgfan and lgfan-hud have been removed."
    exit 0
fi

if [[ "$(id -u)" -eq 0 ]]; then
    echo "Error: Do not run install_tools.sh via sudo directly so ~/Library/LaunchAgents stays owned by your user." >&2
    echo "       Run as your normal user; sudo will be invoked only for /usr/local/bin and /usr/local/libexec if needed." >&2
    exit 1
fi

CLI_SRC="${BUILD_DIR}/lgfan"
HUD_SRC="${BUILD_DIR}/lgfan-hud"

for f in "${CLI_SRC}" "${HUD_SRC}" "${PLIST_SRC}"; do
    if [[ ! -f "${f}" ]]; then
        echo "Error: Required file not found: ${f}" >&2
        echo "       Build tools first with: make -f tools/Makefile.tools" >&2
        exit 1
    fi
done

echo "Validating LaunchAgent plist..."
plutil -lint "${PLIST_SRC}"

echo "Installing binaries to /usr/local/bin and /usr/local/libexec..."
run_root_cmd mkdir -p "/usr/local/bin" "/usr/local/libexec"
run_root_cmd install -m 0755 "${CLI_SRC}" "${CLI_DST}"
run_root_cmd install -m 0755 "${HUD_SRC}" "${HUD_DST}"

echo "Installing LaunchAgent to ${PLIST_DST}..."
run_cmd mkdir -p "${AGENT_DIR}"
run_cmd install -m 0644 "${PLIST_SRC}" "${PLIST_DST}"

echo "Reloading LaunchAgent (${GUI_DOMAIN}/${PLIST_LABEL})..."
if [[ "${DRY_RUN}" -eq 1 ]]; then
    echo "[dry-run] launchctl bootout ${GUI_DOMAIN} ${PLIST_DST} || true"
    echo "[dry-run] launchctl bootstrap ${GUI_DOMAIN} ${PLIST_DST}"
    echo "[dry-run] launchctl kickstart -k ${GUI_DOMAIN}/${PLIST_LABEL}"
else
    launchctl bootout "${GUI_DOMAIN}" "${PLIST_DST}" >/dev/null 2>&1 || true
    launchctl bootstrap "${GUI_DOMAIN}" "${PLIST_DST}"
    launchctl kickstart -k "${GUI_DOMAIN}/${PLIST_LABEL}"
fi

echo "✓ Installation complete!"
echo "  CLI:          ${CLI_DST}"
echo "  HUD daemon:   ${HUD_DST}"
echo "  LaunchAgent:  ${PLIST_DST}"
echo "  Preview OSD:  lgfan osd-test high"
