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

CLAP wrapper:

- `OmegaFet76.clap`
- size: 40,976 bytes
- SHA-256: `90ad40808d947b83e57b841e08f275f9e8f4dda2d8160bc8e867a3f616ac71f1`
- GNU Build ID: `435c5f836d3b3b5b53602ba4c9662b64486b6380`
- exported data symbol: `clap_entry`

Probe:

- `omega-fet76-probe`
- size: 21,720 bytes
- SHA-256: `4f14998886602d3859a878de2fab2b6f880234c48e3b1c383942560868303b65`

## Functional probe

The native probe passes both normally and in a sanitized environment without `DOTNET_ROOT` or an SDK path.

Verified behavior:

- CLAP factory exposes one `Omega FET-76` plug-in.
- Stereo input and output ports are present.
- Seven parameters are exposed.
- Native audio processing produces finite, non-silent output.
- A sample-accurate parameter event at frame 128 leaves frames 0-127 identical to the baseline and changes frames 128-255.
- CLAP state saves and restores the automated Input value.
- X11 GUI creates at 980x430 and embeds as a child window.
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

The exact artifacts above were copied into an isolated `~/.clap/OmegaFet76` directory and REAPER 7.79 was launched with that directory in `CLAP_PATH`.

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
"CLAP: Omega FET-76 (Omega Native Plugins) - Track 1" 980x458
  "Omega FET-76" 980x430
```

The validation container had no configured audio hardware, so REAPER reported its audio device closed. REAPER discovery, instantiation, and GUI embedding are verified; physical audio-device I/O through REAPER is not claimed here. The DSP audio path itself is exercised by the native probe.

## Release boundary

This record proves configuration, Native AOT publication, ELF inspection, sanitized native execution, CLAP audio/automation/state behavior, GUI interaction, and REAPER discovery/instantiation/embedding for `linux-x64`. It does not claim signing, provenance, cross-root reproducibility, or public release approval.
