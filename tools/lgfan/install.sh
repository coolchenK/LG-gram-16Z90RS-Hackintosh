#!/usr/bin/env bash
set -euo pipefail

# Build & install LG gram Style 16 cooling CLI (`lgfan`) and HUD daemon (`lgfan-hud`).
# Run as your normal user (not via sudo directly) so ~/Library/LaunchAgents stays user-owned;
# sudo is invoked automatically only when installing binaries into /usr/local.
#
# Usage:
#   ./tools/lgfan/install.sh
#   ./tools/lgfan/install.sh --uninstall
#   ./tools/lgfan/install.sh --dry-run

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

UNINSTALL=0
for arg in "$@"; do
    if [[ "${arg}" == "--uninstall" || "${arg}" == "uninstall" ]]; then
        UNINSTALL=1
        break
    fi
done

if [[ "${UNINSTALL}" -eq 1 ]]; then
    exec bash "${SCRIPT_DIR}/install/install_tools.sh" --uninstall
fi

echo "Building lgfan CLI and lgfan-hud..."
make -C "${SCRIPT_DIR}" -f tools/Makefile.tools all
exec bash "${SCRIPT_DIR}/install/install_tools.sh" --build-dir "${SCRIPT_DIR}/build" "$@"
