# Omega Native Plugins

Canonical repository for Omega Native local audio plug-ins targeting REAPER on Linux.

The project uses .NET 10 Native AOT for DSP and narrow native CLAP adapters for host integration.

## Plug-ins

| Plug-in | Format | DSP | GUI | Status |
| --- | --- | --- | --- | --- |
| Omega FET-76 | CLAP 1.2.7 | .NET 10 Native AOT | X11/XEmbed | Validated in REAPER 7.79 |
| Omega Native · SOLARIS EQ | CLAP 1.2.7 | .NET 10 Native AOT | Pending | Source candidate; native validation pending |

See each directory under `plugins/` for controls, building, local installation, and validation evidence.
