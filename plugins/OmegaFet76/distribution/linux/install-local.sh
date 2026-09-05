#!/usr/bin/env bash
set -euo pipefail
PLUGIN_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPO_ROOT="$(cd "$PLUGIN_ROOT/../.." && pwd)"
SOURCE="${OMEGA_ARTIFACT_DIR:-$REPO_ROOT/artifacts/linux-x64}"
DEST="${OMEGA_CLAP_DIR:-$HOME/.clap}/OmegaFet76"
[[ -f "$SOURCE/OmegaFet76.clap" && -f "$SOURCE/libOmegaFet76Dsp.so" ]] || {
  echo "Build artifacts not found in $SOURCE" >&2
  exit 2
}
mkdir -p "$DEST"
install -m 0755 "$SOURCE/OmegaFet76.clap" "$DEST/OmegaFet76.clap"
install -m 0755 "$SOURCE/libOmegaFet76Dsp.so" "$DEST/libOmegaFet76Dsp.so"
printf 'Installed Omega FET-76 to %s\n' "$DEST"
