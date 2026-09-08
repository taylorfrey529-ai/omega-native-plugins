# linux-ububtu-vm-workspace

GitHub backup snapshot of the ChatGPT Linux/Ubuntu-style REAPER workspace as of 2026-09-08.

## Backed up here

The committed source snapshot contains the reproducible workspace state:

- X11/Openbox desktop shell, startup/stop/verification scripts, and launcher configuration.
- REAPER 7.79 user configuration needed for the current workspace.
- ASIO-Routing-Project RPP, Lua project construction/routing scripts, and routing notes.
- Virtual Apollo x4-style S/PDIF userspace interface source, ALSA configuration, telemetry schema/state, and control scripts.
- Vulkan/X11 bootstrap and verification source.
- SHA-256 inventory for the larger local snapshot.

Run:

`bash restore.sh [output-directory]`

The restore script decodes `source-snapshot.tar.gz.b64`, verifies its SHA-256, and extracts the source/config snapshot.

## Audio state

- REAPER backend: ALSA (`linux_audio_mode=1`)
- Interface name: `apollo_spdif`
- Stereo S/PDIF: 2 input / 2 output
- Sample rate: 48 kHz
- Buffer: 256 samples x 3
- REAPER project tempo: 120 BPM
- Generated drum arrangement: 8 bars / 16 seconds

## Large/runtime data policy

The full local reproducible snapshot is 26 MB (6.2 MB compressed) and has SHA-256:

`c67b69e513484e0a5870bd7f55a34a280b3b771b7a5b825cc9ef5bfb932bb31a`

GitHub backup intentionally does not commit third-party REAPER binaries, Vulkan SDK/Mesa/LLVM payloads, Chromium caches, runtime PIDs/FIFOs/logs, rolling agent-ear buffers, or generated WAV binaries. Their current paths/hashes are recorded in `BINARY-MANIFEST.md` / `SHA256SUMS` and the source/config state needed to rebuild the workspace is retained.

Source snapshot SHA-256: `ac23569000b9847b5cbe96febeb33172c22061b94c825eacb874217e8f2ab1d8`.
