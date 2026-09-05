#!/usr/bin/env bash
set -euo pipefail
PLUGIN_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPO_ROOT="$(cd "$PLUGIN_ROOT/../.." && pwd)"
ARTIFACTS="${OMEGA_ARTIFACT_DIR:-$REPO_ROOT/artifacts/linux-x64}"
cd "$ARTIFACTS"
sha256sum -c SHA256SUMS
file OmegaFet76.clap libOmegaFet76Dsp.so omega-fet76-probe
nm -D --defined-only OmegaFet76.clap | grep ' clap_entry$'
nm -D --defined-only libOmegaFet76Dsp.so | grep ' omega_fet76_'
if [[ -n "${DISPLAY:-}" ]] && command -v xdpyinfo >/dev/null && xdpyinfo -display "$DISPLAY" >/dev/null 2>&1; then
  ./omega-fet76-probe ./OmegaFet76.clap
elif command -v xvfb-run >/dev/null; then
  xvfb-run -a -s '-screen 0 1280x720x24' ./omega-fet76-probe ./OmegaFet76.clap
else
  echo "No usable DISPLAY and xvfb-run is unavailable; GUI validation cannot run." >&2
  exit 4
fi
