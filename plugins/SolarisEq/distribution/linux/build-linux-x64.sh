#!/usr/bin/env bash
set -euo pipefail

PLUGIN_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPO_ROOT="$(cd "$PLUGIN_ROOT/../.." && pwd)"
PROJECT="$PLUGIN_ROOT/dsp/Omega.SolarisEq.Dsp/Omega.SolarisEq.Dsp.csproj"
NATIVE_DIR="$PLUGIN_ROOT/clap/native"
TEST_DIR="$PLUGIN_ROOT/clap/tests"
OUT="${OMEGA_OUTPUT_DIR:-$REPO_ROOT/artifacts/solaris-eq/linux-x64}"
BUILD="$REPO_ROOT/.build/SolarisEq/linux-x64"

: "${DOTNET_ROOT:?Set DOTNET_ROOT to the extracted .NET 10.0.302 SDK directory.}"
: "${OMEGA_NUGET_FEED:?Set OMEGA_NUGET_FEED to the matching 10.0.10 Native AOT package directory.}"

DOTNET="$DOTNET_ROOT/dotnet"
CC="${CC:-clang}"
[[ -x "$DOTNET" ]] || { echo "dotnet not found at $DOTNET" >&2; exit 2; }
command -v "$CC" >/dev/null

rm -rf -- "$BUILD"
mkdir -p "$BUILD" "$OUT"

cat > "$BUILD/NuGet.Config" <<NUGET
<?xml version="1.0" encoding="utf-8"?>
<configuration>
  <packageSources>
    <clear />
    <add key="omega-local" value="$OMEGA_NUGET_FEED" />
  </packageSources>
</configuration>
NUGET

export DOTNET_CLI_TELEMETRY_OPTOUT=1
export DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1
export DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE=1
export NUGET_CERT_REVOCATION_MODE=offline
export DOTNET_NUGET_SIGNATURE_VERIFICATION=false
export NUGET_PACKAGES="${NUGET_PACKAGES:-$BUILD/nuget-packages}"

"$DOTNET" restore "$PROJECT" --configfile "$BUILD/NuGet.Config" -r linux-x64 \
  -p:NuGetAudit=false -p:DisableTransitiveFrameworkReferenceDownloads=true --disable-parallel -v minimal
"$DOTNET" publish "$PROJECT" -c Release -r linux-x64 --no-restore \
  -p:DisableTransitiveFrameworkReferenceDownloads=true -v minimal

DSP_SO="$(find "$PLUGIN_ROOT/dsp/Omega.SolarisEq.Dsp/bin" -path '*/publish/libOmegaSolarisEqDsp.so' -type f | head -n 1)"
[[ -n "$DSP_SO" && -f "$DSP_SO" ]] || { echo "Native AOT sidecar was not produced" >&2; exit 3; }
cp "$DSP_SO" "$OUT/libOmegaSolarisEqDsp.so"
[[ ! -f "${DSP_SO}.dbg" ]] || cp "${DSP_SO}.dbg" "$OUT/libOmegaSolarisEqDsp.so.dbg"

"$CC" -std=c11 -O3 -Wall -Wextra -Wpedantic -Werror -fPIC -fvisibility=hidden -shared \
  -I"$NATIVE_DIR" "$NATIVE_DIR/solaris_eq_clap.c" -L"$OUT" -lOmegaSolarisEqDsp \
  -Wl,-rpath,'$ORIGIN' -Wl,-z,origin -Wl,-z,relro -Wl,-z,now -Wl,--build-id=sha1 \
  -pthread -ldl -lm -o "$OUT/SolarisEq.clap"

"$CC" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I"$NATIVE_DIR" \
  "$TEST_DIR/clap_probe.c" -ldl -lm -o "$OUT/solaris-eq-probe"

"$OUT/solaris-eq-probe" "$OUT/SolarisEq.clap"
(
  cd "$OUT"
  sha256sum SolarisEq.clap libOmegaSolarisEqDsp.so solaris-eq-probe > SHA256SUMS
)

file "$OUT/SolarisEq.clap" "$OUT/libOmegaSolarisEqDsp.so" "$OUT/solaris-eq-probe"
nm -D --defined-only "$OUT/SolarisEq.clap" | grep ' clap_entry$'
nm -D --defined-only "$OUT/libOmegaSolarisEqDsp.so" | grep ' omega_solaris_eq_'
ldd "$OUT/SolarisEq.clap"
