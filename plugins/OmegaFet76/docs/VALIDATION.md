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
- DSP generation unchanged by GUI Revision 2

CLAP wrapper for GUI Revision 2 AAA Metal:

- `OmegaFet76.clap`
- size: 45,312 bytes
- SHA-256: `29b114d76787df86ec72f2233c90c07c81af8638c13fd4d877392ed140532513`
- GNU Build ID: `947f94ae699a531499624d6fca9fa160a334d324`
- exported data symbol: `clap_entry`

Probe:

- `omega-fet76-probe`
- size: 21,720 bytes
- SHA-256: `4f14998886602d3859a878de2fab2b6f880234c48e3b1c383942560868303b65`

## GUI Revision 2 AAA Metal

Revision 2 preserves the 980x430 X11/XEmbed host contract, parameter IDs, click geometry, state format, and DSP behavior. The visual system is rebuilt around an analog rack-unit language:

- satin brushed-aluminum faceplate;
- layered machined/chrome bezels;
- black rotary hardware with radial knurl marks;
- brass/gold position pointers and selected ratio button;
- engraved dark legends with raised highlight edges;
- warm ivory gain-reduction meter with mechanical needle treatment;
- metal screws, recessed section boundaries, and rack-panel shading.

The design is original and does not copy third-party logos or exact commercial trade dress.

## Functional probe

The native probe passes normally and from the sealed runtime package. Verified behavior:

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

The runtime package was also installed into a disposable HOME. The installed `~/.clap/OmegaFet76/OmegaFet76.clap` copy passed the same native probe, then the package uninstall removed the installed directory cleanly.

## REAPER host validation

The exact Revision 2 artifacts above were copied into an isolated `~/.clap/OmegaFet76` directory and REAPER 7.79 was launched with that directory in `CLAP_PATH`.

A ReaScript instantiated the effect successfully as FX index 0. The X11 window tree showed the REAPER FX host and embedded plug-in child:

```text
"CLAP: Omega FET-76 (Omega Native Plugins) - Track 1" 980x458
  "Omega FET-76" 980x430
```

The validation container has no configured audio hardware, so REAPER also presents its normal device-open warning. REAPER discovery, instantiation, and GUI embedding are verified; physical audio-device I/O through REAPER is not claimed here. The DSP audio path itself is exercised by the native probe.

## Release boundary

This record proves configuration, Native AOT publication, ELF inspection, native execution, CLAP audio/automation/state behavior, GUI interaction, package install/uninstall, and REAPER discovery/instantiation/embedding for `linux-x64`. It does not claim signing, provenance, cross-root reproducibility, or public release approval.
