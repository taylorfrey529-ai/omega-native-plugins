#!/usr/bin/env bash
set -euo pipefail

PLUGIN_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPO_ROOT="$(cd "$PLUGIN_ROOT/../.." && pwd)"
PROJECT="$PLUGIN_ROOT/dsp/Omega.Fet76.Dsp/Omega.Fet76.Dsp.csproj"
NATIVE_DIR="$PLUGIN_ROOT/clap/native"
TEST_DIR="$PLUGIN_ROOT/clap/tests"
OUT="${OMEGA_OUTPUT_DIR:-$REPO_ROOT/artifacts/linux-x64}"
BUILD="$REPO_ROOT/.build/OmegaFet76/linux-x64"

: "${DOTNET_ROOT:?Set DOTNET_ROOT to the extracted .NET 10.0.302 SDK directory.}"
: "${OMEGA_NUGET_FEED:?Set OMEGA_NUGET_FEED to a directory containing the matching 10.0.10 Native AOT nupkg files.}"

DOTNET="$DOTNET_ROOT/dotnet"
CC="${CC:-clang}"
[[ -x "$DOTNET" ]] || { echo "dotnet not found at $DOTNET" >&2; exit 2; }
command -v "$CC" >/dev/null
pkg-config --exists x11 || { echo "X11 development package not found" >&2; exit 2; }

rm -rf "$BUILD"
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

"$DOTNET" restore "$PROJECT" \
  --configfile "$BUILD/NuGet.Config" \
  -r linux-x64 \
  -p:NuGetAudit=false \
  -p:DisableTransitiveFrameworkReferenceDownloads=true \
  --disable-parallel \
  -v minimal

"$DOTNET" publish "$PROJECT" \
  -c Release \
  -r linux-x64 \
  --no-restore \
  -p:DisableTransitiveFrameworkReferenceDownloads=true \
  -v minimal

DSP_SO="$(find "$PLUGIN_ROOT/dsp/Omega.Fet76.Dsp/bin" -path '*/publish/libOmegaFet76Dsp.so' -type f | head -n 1)"
[[ -n "$DSP_SO" && -f "$DSP_SO" ]] || { echo "Native AOT sidecar was not produced" >&2; exit 3; }
cp "$DSP_SO" "$OUT/libOmegaFet76Dsp.so"
[[ ! -f "${DSP_SO}.dbg" ]] || cp "${DSP_SO}.dbg" "$OUT/libOmegaFet76Dsp.so.dbg"

"$CC" -std=c11 -O3 -Wall -Wextra -Wpedantic -Werror -fPIC -fvisibility=hidden -shared \
  -I"$NATIVE_DIR" \
  "$NATIVE_DIR/omega_fet76_clap.c" \
  "$NATIVE_DIR/omega_fet76_gui.c" \
  -L"$OUT" -lOmegaFet76Dsp \
  -Wl,-rpath,'$ORIGIN' -Wl,-z,origin -Wl,-z,relro -Wl,-z,now -Wl,--build-id=sha1 \
  -pthread -ldl -lm -lX11 \
  -o "$OUT/OmegaFet76.clap"

"$CC" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
  -I"$NATIVE_DIR" \
  "$TEST_DIR/clap_gui_probe.c" \
  -ldl -lm -lX11 -pthread \
  -o "$OUT/omega-fet76-probe"

if [[ -n "${DISPLAY:-}" ]] && command -v xdpyinfo >/dev/null && xdpyinfo -display "$DISPLAY" >/dev/null 2>&1; then
  "$OUT/omega-fet76-probe" "$OUT/OmegaFet76.clap"
elif command -v xvfb-run >/dev/null; then
  xvfb-run -a -s '-screen 0 1280x720x24' "$OUT/omega-fet76-probe" "$OUT/OmegaFet76.clap"
else
  echo "No usable DISPLAY and xvfb-run is unavailable; GUI validation cannot run." >&2
  exit 4
fi

(
  cd "$OUT"
  sha256sum OmegaFet76.clap libOmegaFet76Dsp.so omega-fet76-probe > SHA256SUMS
)

printf '\nArtifact inspection:\n'
file "$OUT/OmegaFet76.clap" "$OUT/libOmegaFet76Dsp.so" "$OUT/omega-fet76-probe"
printf '\nCLAP export:\n'
nm -D --defined-only "$OUT/OmegaFet76.clap" | grep ' clap_entry$'
printf '\nNative AOT exports:\n'
nm -D --defined-only "$OUT/libOmegaFet76Dsp.so" | grep ' omega_fet76_'
printf '\nDynamic dependencies:\n'
ldd "$OUT/OmegaFet76.clap"
