# Omega Native · SOLARIS EQ

A zero-latency stereo parametric equalizer for Linux CLAP hosts, using deterministic .NET 10 Native AOT DSP behind a narrow C adapter.

## Signal path

`REAPER -> SolarisEq.clap -> libOmegaSolarisEqDsp.so -> Native AOT C# DSP`

The DSP implements a second-order high-pass, low shelf, two parametric bell bands and high shelf, followed by output trim and parallel mix. Filter state is fixed-size per stereo channel. The processing callback performs no allocation, locking, file I/O or host/UI work.

## Controls

- Input and output: -18 to +18 dB
- High-pass: 20 to 500 Hz
- Low shelf: 40 to 400 Hz, ±18 dB
- Low-mid bell: 100 Hz to 4 kHz, ±18 dB, Q 0.2 to 4.0
- High-mid bell: 500 Hz to 12 kHz, ±18 dB, Q 0.2 to 4.0
- High shelf: 2 to 18 kHz, ±18 dB
- Mix: 0 to 100 percent
- Host-compatible bypass

All fifteen parameters are automatable and preserved through CLAP state save/load. Audio-rate events are applied at their sample offsets by segmented processing.

## Build

```bash
export DOTNET_ROOT=/path/to/dotnet-10.0.302
export OMEGA_NUGET_FEED=/path/to/native-aot-10.0.10-packages
bash plugins/SolarisEq/distribution/linux/build-linux-x64.sh
```

The output is written to `artifacts/solaris-eq/linux-x64`. The build publishes the Native AOT DSP, compiles the CLAP adapter and probe, executes discovery/parameter/audio/automation/state validation, and records SHA-256 checksums.

## Current proof boundary

The DSP topology originated in the independently compiled SOLARIS EQ v0.5.0 foundation. Repository integration preserves the same bounded parameter contract while conforming to this repository's C# Native AOT architecture.

Source review and native C syntax validation are complete for this change. A successful repository build on a host exposing CoreCLR's required `/proc` interfaces is still required before Native AOT or CLAP runtime validation may be claimed. GUI/X11 embedding and REAPER qualification are subsequent gates.
