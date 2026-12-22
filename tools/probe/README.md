# Device probes

Read-only shell scripts that collect facts from a Kobo. Copy them to `/mnt/onboard/.adds/probe/` and add a NickelMenu entry (each script's header shows the line). Each run writes a timestamped report next to the script and changes nothing else on the device. Results are summarised in [docs/research/DEVICE-FACTS.md](../../docs/research/DEVICE-FACTS.md).

| Script | Collects |
|---|---|
| `mac-probe.sh` | Run on the Mac with the Kobo mounted: version, configuration and database facts, with account data redacted. Can install `kobo-probe.sh`. |
| `kobo-probe.sh` | CPU, memory, libraries, display driver, input devices and who holds them |
| `kobo-probe2.sh` | CPU hot-plug, kernel config, suspend statistics, waveform modes, input capabilities, D-Bus services, Nickel's environment, fonts |
| `kobo-probe3.sh` | 20 s pen capture, second-core test, firmware baseline checksums, ExecuTorch benchmark (needs `bench/`) |
| `kobo-bench2.sh` | ExecuTorch benchmark of the bucketed model (needs `bench/bench2-wc` and `bench/seq_buckets.pte`, built from `tools/executorch/`) |

Reports contain the device serial number: don't commit or share them unedited.
