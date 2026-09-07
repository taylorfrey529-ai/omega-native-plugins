#!/usr/bin/env bash
set -euo pipefail
PLUGIN_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPO_ROOT="$(cd "$PLUGIN_ROOT/../.." && pwd)"
SOURCE="${OMEGA_ARTIFACT_DIR:-$REPO_ROOT/artifacts/solaris-eq/linux-x64}"
DEST="${OMEGA_CLAP_DIR:-$HOME/.clap}/SolarisEq"
[[ -f "$SOURCE/SolarisEq.clap" && -f "$SOURCE/libOmegaSolarisEqDsp.so" ]] || { echo "Build artifacts not found in $SOURCE" >&2; exit 2; }
mkdir -p "$DEST"
install -m 0755 "$SOURCE/SolarisEq.clap" "$DEST/SolarisEq.clap"
install -m 0755 "$SOURCE/libOmegaSolarisEqDsp.so" "$DEST/libOmegaSolarisEqDsp.so"
printf 'Installed SOLARIS EQ to %s\n' "$DEST"
