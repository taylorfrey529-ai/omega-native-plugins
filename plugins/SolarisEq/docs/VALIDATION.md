# SOLARIS EQ validation

## Completed before repository submission

- stable ID and fifteen-parameter mapping reviewed across C# exports and CLAP adapter;
- CLAP adapter and probe compile under strict C11 syntax validation;
- processing callback reviewed for allocation, lock, file-I/O and GUI isolation;
- state format is bounded to a 12-byte header plus fifteen IEEE-754 double values;
- parameter automation is segmented at event sample offsets;
- invalid native handles and exceptions fail closed at the unmanaged boundary.

## Required on an eligible Linux x64 host

- .NET SDK 10.0.302 restore from the pinned offline 10.0.10 feed;
- `dotnet publish -c Release -r linux-x64` with Native AOT enabled;
- ELF and export inspection of `libOmegaSolarisEqDsp.so`;
- CLAP discovery, parameter, stereo audio, sample-offset automation and state probe;
- checksum capture and direct execution from the final artifact directory;
- fresh-profile REAPER scan/load/process/save/reload qualification.

Native AOT and host validation remain unclaimed until those commands complete on a compatible host.
