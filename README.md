# Omega Native Plugins

Canonical repository for Omega Native local audio plug-ins targeting REAPER on Linux.

The project uses .NET 10 Native AOT for DSP and a narrow native CLAP adapter for host integration. The first implemented plug-in is `Omega FET-76`, an original fast FET compressor inspired by the familiar control model of classic 1176-style limiters without copying third-party branding or panel artwork.

## Plug-ins

| Plug-in | Format | DSP | GUI | Status |
| --- | --- | --- | --- | --- |
| Omega FET-76 | CLAP 1.2.7 | .NET 10 Native AOT | X11/XEmbed | Validated in REAPER 7.79 |

See `plugins/OmegaFet76/README.md` for controls, building, local installation, and validation evidence.
