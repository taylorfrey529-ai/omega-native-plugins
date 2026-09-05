#!/usr/bin/env bash
set -euo pipefail
DEST="${OMEGA_CLAP_DIR:-$HOME/.clap}/OmegaFet76"
rm -rf "$DEST"
printf 'Removed %s\n' "$DEST"
