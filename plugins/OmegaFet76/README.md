# Omega FET-76

A Linux CLAP fast FET compressor with an original X11/XEmbed GUI and a .NET 10 Native AOT DSP engine.

## Signal path

`REAPER -> OmegaFet76.clap -> libOmegaFet76Dsp.so -> Native AOT C# DSP`

The CLAP/X11 adapter owns host ABI details and GUI event routing. The DSP sidecar owns audio behavior. Parameter values are atomically transferred into the DSP at block boundaries, and the audio thread publishes a gain-reduction meter without touching X11.

## Controls

- **Input**: -18 to +30 dB. Drives the fixed-threshold FET compression stage.
- **Output**: -24 to +24 dB.
- **Attack**: 0.020 to 0.800 ms.
- **Release**: 50 to 1100 ms.
- **Ratio**: 4:1, 8:1, 12:1, 20:1, or ALL.
- **Mix**: 0 to 100 percent parallel blend.
- **Bypass**: CLAP host-compatible bypass parameter.
- **GR meter**: live gain reduction in dB.

`ALL` is intentionally more aggressive: the detector bias and saturation rise in addition to the high compression ratio.

## GUI interaction

- Drag a knob vertically to change its value.
- Mouse wheel over a knob makes fine changes.
- Click a ratio button to select it.
- Click ACTIVE/BYPASS to toggle bypass.
- GUI edits emit CLAP parameter gestures/value events so host automation remains synchronized.

## Build

Required environment:

```bash
export DOTNET_ROOT=/path/to/dotnet-10.0.302
export OMEGA_NUGET_FEED=/path/to/offline-native-aot-nupkgs
bash plugins/OmegaFet76/distribution/linux/build-linux-x64.sh
```

The offline feed must contain the matching 10.0.10 Native AOT/compiler/runtime packages. The build also requires `clang`, X11 development headers/libraries, and either an active X11 display or `xvfb-run` for GUI validation.

## Install locally for REAPER

```bash
bash plugins/OmegaFet76/distribution/linux/install-local.sh
```

This installs:

```text
~/.clap/OmegaFet76/OmegaFet76.clap
~/.clap/OmegaFet76/libOmegaFet76Dsp.so
```

Restart REAPER or rescan CLAP plug-ins. REAPER should list `Omega FET-76 (Omega Native Plugins)` under Dynamics/Mixing.

## Scope

This is a functional FET-compressor implementation, not a component-by-component electrical model of a particular commercial unit. The control surface is original and intentionally avoids third-party logos and exact trade dress.
