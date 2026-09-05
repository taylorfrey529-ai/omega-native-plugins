# Omega Native Plugins repository contract

This repository is the canonical source root for local Omega audio plug-ins.

## Platform baseline

- .NET SDK: 10.0.302
- Native AOT runtime/compiler line: 10.0.10
- TFM: net10.0
- Primary RID: linux-x64
- Primary host: REAPER 7.x on Linux
- Primary plug-in ABI: CLAP 1.2.7

## Architecture

Keep each plug-in under `plugins/<PluginName>/` with these boundaries:

1. `dsp/`: deterministic C# DSP published as a Native AOT shared library.
2. `clap/native/`: narrow C CLAP/X11 host adapter. Do not move domain DSP into the host adapter.
3. `clap/tests/`: native probes that exercise discovery, parameters, audio, state, automation, and GUI embedding.
4. `distribution/linux/`: build, validation, install, and uninstall scripts.

Keep unmanaged exports primitive and stable. Managed exceptions must never cross the native ABI. Do not allocate, lock, perform file I/O, or touch X11 from the audio processing callback.

## GUI

Linux GUI work is X11/XEmbed first. Control surfaces must be original designs. Hardware-inspired behavior is allowed, but do not copy third-party logos, branding, artwork, or exact trade dress.

GUI parameter changes must flow through CLAP parameter events so REAPER automation and project state remain authoritative.

## Proof rule

Do not describe a plug-in as Native AOT validated unless RID-specific `dotnet publish` succeeded and the emitted ELF was inspected and executed. A GUI is not considered functional until the probe proves X11 embedding plus at least one real interactive parameter change.
