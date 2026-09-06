# Omega FET-76 validation record

Validation target: `net10.0`, `linux-x64`

Toolchain used for this record:

- .NET SDK 10.0.302
- Native AOT compiler/runtime packages 10.0.10
- CLAP ABI definitions 1.2.7
- REAPER 7.79 Linux x86_64

## Native publication

`dotnet restore` completed against the offline 10.0.10 Native AOT package feed, followed by `dotnet publish -c Release -r linux-x64 --no-restore` with `PublishAot=true` and `NativeLib=Shared`.

Published Native AOT sidecar:

- `libOmegaFet76Dsp.so`
- size: 932,984 bytes
- SHA-256: `3134850a9cd07835abd66c777374d849f7658fe5851eb2e4bc898a4865a2a694`
- GNU Build ID: `a2add63eba70bbacd4b8a07770e5f78433790189`
- highest observed GLIBC symbol reference: `GLIBC_2.34`

CLAP wrapper after the aesthetic GUI revision:

- `OmegaFet76.clap`
- size: 45,232 bytes
- SHA-256: `d126845ffa7a6c75739bcf93223fab503f7399af1ea6a0bba5e24a41616097d0`
- GNU Build ID: `e3ddc3bfb595922803f5951c95b7410af0d1a29f`
- exported data symbol: `clap_entry`

Probe:

- `omega-fet76-probe`
- size: 21,720 bytes
- SHA-256: `4f14998886602d3859a878de2fab2b6f880234c48e3b1c383942560868303b65`

## Functional probe

The native probe passes both normally and in a sanitized environment with only `DISPLAY`, `HOME`, `PATH`, and `LANG` supplied. No `DOTNET_ROOT` or SDK path is required by the runtime artifacts.

Verified behavior:

- CLAP factory exposes one `Omega FET-76` plug-in.
- Stereo input and output ports are present.
- Seven parameters are exposed.
- Native audio processing produces finite, non-silent output.
- A sample-accurate parameter event at frame 128 leaves frames 0-127 identical to the baseline and changes frames 128-255.
- CLAP state saves and restores the automated Input value.
- X11 GUI creates at 980x430 and embeds as a child window.
- The redesigned control surface preserves the same interaction geometry and parameter identities.
- A synthetic click on the 20:1 ratio button changes the real Ratio parameter to index 3.
- The same GUI edit emits host-facing CLAP gesture/value events and requests a parameter flush.

Probe summary:

```text
plugin=Omega FET-76 id=dev.taylorfrey.omega-native.fet76
audio_checksum=78.822999
automation_before=0.000000000 after=24.652341
state_bytes=68 restored_input=30.00
gui_size=980x430 child=0x400001
gui_ratio_before=0 after=3 host_events=3 flush_requests=3
probe=PASS
```

## REAPER host validation

The exact artifacts above were copied into a fresh isolated `~/.clap/OmegaFet76` directory and REAPER 7.79 was launched with that directory in `CLAP_PATH`.

A fresh REAPER profile was used so the evaluation dialog followed its normal countdown. After the countdown enabled the `Still Evaluating` button, the dialog was dismissed before final visual inspection.

REAPER cache entry:

```text
dev.taylorfrey.omega-native.fet76=0|Omega FET-76 (Omega Native Plugins)
```

REAPER category:

```text
Dynamics|Mixing
```

A ReaScript instantiated the effect successfully as FX index 0. The X11 window tree showed the REAPER FX host and embedded plug-in child:

```text
"CLAP: Omega FET-76 (Omega Native Plugins) - Track 1"
  "Omega FET-76" 980x430
```

The redesigned GUI was visually inspected embedded in REAPER. It retains the fixed 980x430 surface while adding a three-section dark chassis, stronger typographic hierarchy, recessed gain-reduction meter, beveled rotary controls, clearer ratio selection, and a dedicated process switch.

The validation container had no configured audio hardware, so REAPER reported its audio device closed. REAPER discovery, instantiation, and GUI embedding are verified; physical audio-device I/O through REAPER is not claimed here. The DSP audio path itself is exercised by the native probe.

## Release boundary

This record proves configuration, Native AOT publication, ELF inspection, sanitized native execution, CLAP audio/automation/state behavior, GUI interaction, and REAPER discovery/instantiation/embedding for `linux-x64`. It does not claim signing, provenance, cross-root reproducibility, or public release approval.
