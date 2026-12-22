# Research and device measurements

Background for the InkApp platform (a shared core + apps for Kobo e-readers). Dated documents: newer measurements win over older estimates.

| File | What |
|---|---|
| [REPO-STRUCTURE.md](REPO-STRUCTURE.md) | The plan: one repo, `core/` + `apps/`, and the order of work |
| [DEVICE-FACTS.md](DEVICE-FACTS.md) | Measured on a Kobo Libra Colour (FW 4.46.23852): hardware, kernel, Nickel environment, input devices, pen, display modes, suspend, firmware baseline, ExecuTorch benchmarks |
| [REPORT.md](REPORT.md) | The original review of this repo and map of the Kobo homebrew ecosystem (21 Dec 2026), with marked corrections |

Tools that produced the measurements:
- [`tools/probe/`](../../tools/probe): read-only probe scripts run on the Kobo from NickelMenu; each writes one report next to itself.
- [`tools/executorch/`](../../tools/executorch): ExecuTorch for 32-bit ARM (armv7 hard-float), the model export with length buckets, the C wrapper and the benchmarks.

Device reports themselves are not committed: they contain the serial number and account-related paths.
