# Selective routing cache evaluation

The opt-in `--candidate-route-cache` policy reuses exact shortest paths during timed Small search and fixed-work Medium planning. All other regimes use the regular routing path. The existing default continues to work without the flag.

## Method

The Release x64 executable ran the control and three independent cache ablations sequentially. Small seeds were 20261217, 20261218, and 20261219. Medium seeds were 20271117, 20271118, and 20271119. Each size included dynamic, scarcity, and standard scenarios. Within each pair the dataset, event stream, objective, and 1,024 MiB memory budget were identical.

Fixed work used the finite Phase 3 portfolio without long search or a wall-clock cutoff. Each paired run evaluated the same number of plans. The timed experiments used coordinated search and nominal budgets of 7 seconds for Small and 12 seconds for Medium, with 2 and 3 seconds reserved, respectively. This fixed-budget comparison measures throughput and realized quality together. It permits different numbers of candidate evaluations.

## Findings

| Scope | Path-only expanded-state reduction | Other measured effects |
|---|---:|---|
| Small fixed work | 21.7–30.3% | Equal realized outcomes. Internal elapsed time was 1.0–9.4% higher in these short runs. |
| Small timed | 9.9–38.1% | 12.6–33.1% more candidates at the same budget. Original completions, realized Expanded score, fuel, unmet consumption, and critical resource outcomes matched in all three cases. Peak working set rose by 0.07–4.13 MiB. |
| Medium fixed work | 43.4–47.7% | Equal realized outcomes. Internal elapsed time fell by 34.8–44.0%, with 0.23–0.38 MiB additional peak working set. |
| Medium timed | 13.4–28.4% | The scarcity case went from 63 to 62 original completions and from 1,570.02 to 1,599.00 unmet consumption. Critical ending shortage was effectively zero in all pairs. |

Constrained-route reuse cut Small timed expansions by 18.3–46.4%, but increased unmet consumption by 2.10 units in the dynamic case and used up to 5.63 MiB more peak working set. Medium timed reductions were at most 3.0%. Reverse-bound reuse saved no expansions in fixed work and had mixed effects on Small timed runs. Both components are available for controlled ablation. The size-aware policy selects only the path cache.

The [Large and Extreme guard checks](large-extreme-guard/measurements.csv) used 30- and 60-second nominal budgets. The flag activated no cache in either size. Large produced identical realized metrics and 2,050 original completions in both runs. Extreme completed 3,713 and 3,719 original missions, respectively, with the same 17,500-unit critical ending shortage and 132,900.36 units of unmet consumption. The Extreme difference reflects timed-run variation on a shared routing path.

The per-run [measurements](measurements.csv) contain simulator outcomes, process wall time, internal time, peak working set, routing work, and cache telemetry. [Convergence data](convergence.csv) and the [convergence figure](convergence.svg) show **forecast** Expanded score for the active incumbent. The realized score comes from final simulation. The planner follows its fixed protected-welfare policy, so Expanded score can fall when a candidate improves the governing objective.

## Reproduction

From the repository root with a Release x64 executable, run the following PowerShell commands. Choose fresh output directories.

```powershell
& ./ChronosNexus/benchmark-results/Compare-SelectiveRouting.ps1 -Executable ./x64/selective-routing/ChronosNexus.exe -OutputDirectory ./x64/selective-routing/reproduction
python ./ChronosNexus/benchmark-results/summarize_selective_routing.py ./x64/selective-routing/reproduction ./x64/selective-routing/reproduction-report
& ./ChronosNexus/benchmark-results/Compare-SelectiveRouting.ps1 -Executable ./x64/selective-routing/ChronosNexus.exe -OutputDirectory ./x64/selective-routing/reproduction-guard -GuardChecks
```

The results characterize short Windows runs on these seeds. Wall-clock stop points and process working sets vary with system conditions. The fixed-work results provide the stronger comparison of realized decision equivalence.
