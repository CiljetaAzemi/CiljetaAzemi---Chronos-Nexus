# Linux compliance preflight

The private Kaggle CPU notebook `iljetaazemi/chronos-compliance-dec05` built the source archive with GCC 13.3.0, ran all self-tests, and executed the four short supervised cases below sequentially. The source ZIP SHA-256 was `c87a45fd17dd105828581cd4130c9c30afeabf466a0467a890a86c43e9e22c01`. The archive and its per-file manifest were verified by the notebook before building. The self-test and each case exited successfully. Every benchmark published a validated nonempty checkpoint and completed final event simulation. The optimizer returned time-limited incumbents.

| Dataset | Seed and scenario | Wall time / limit (s) | Peak resident memory (MiB) | Original completions | Realized Expanded | Critical ending shortage |
|---|---|---:|---:|---:|---:|---:|
| Small | 20261217, dynamic | 5.076 / 7 | 29.7 | 30 / 50 | 78.40852 | 0 |
| Medium | 20271117, scarcity | 9.088 / 12 | 36.0 | 57 / 500 | 70.75803 | 0 |
| Large | 20271119, dynamic | 23.401 / 30 | 96.5 | 2,046 / 5,000 | 77.21339 | 1,027.38 |
| Extreme | 20271121, standard | 41.650 / 60 | 800.7 | 3,669 / 50,000 | 74.43331 | 17,500 |

Peak resident memory in the table is the application's reported Linux process peak. The supervisor also sampled resident memory under a 1,024 MiB guard. Neither guard triggered. Results describe the preflight budgets and machine, and do not establish budget guarantees for arbitrary inputs or optimality. The short tests and six-hour archive serve different experimental purposes.

The [machine-readable results](summary.json) record exact commands, phase timings, routing work, binary fingerprint and watchdog data. The CSVs contain forecast convergence. Run [the supervisor](../../kaggle/compliance_preflight.py) on Linux with a fresh output directory.

```bash
python3 ChronosNexus/kaggle/compliance_preflight.py ChronosNexus/ChronosNexus /tmp/chronos-compliance-results
```
