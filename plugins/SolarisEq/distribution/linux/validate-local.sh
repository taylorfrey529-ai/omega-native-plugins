#!/usr/bin/env bash
set -euo pipefail
PLUGIN_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPO_ROOT="$(cd "$PLUGIN_ROOT/../.." && pwd)"
ARTIFACTS="${OMEGA_ARTIFACT_DIR:-$REPO_ROOT/artifacts/solaris-eq/linux-x64}"
cd "$ARTIFACTS"
sha256sum -c SHA256SUMS
file SolarisEq.clap libOmegaSolarisEqDsp.so solaris-eq-probe
nm -D --defined-only SolarisEq.clap | grep ' clap_entry$'
nm -D --defined-only libOmegaSolarisEqDsp.so | grep ' omega_solaris_eq_'
./solaris-eq-probe ./SolarisEq.clap
