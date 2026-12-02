# Experimental evaluation and reproducibility

## Chain reconstruction follow-up

The V7 experiments extend two-spacecraft chain insertion and restrict indexed aid routing to a deadline-derived radius. The [continuation report](CHAIN-CONTINUATION.md) records these changes, the matched benchmark settings, and the remaining limitations.

## Submission validation

The final Windows Release x64 candidate retained the existing optimizer after two experimental edits failed the acceptance check. A restart that moved omitted missions forward without trimming the candidate list improved the original Small dynamic realized Expanded score from 73.28146 to 73.39308, with 24 original assignments in both 15-second runs. On held-out production cut, it reduced the original assignment count from 19 to 18, increased unmet consumption from zero to one, and lowered Expanded from 75.20749 to 74.39571. Manifest-order normalization by itself skipped the same number of master duplicates as the control, nine on dynamic and 25 on production cut. Both optimization edits were reverted. The [matched results](submission-validation.csv) preserve completion, shortage, cost-adjusted score, runtime, memory and search measurements for both experiments.

A separate mission probe passed 1,000 shuffled inventory-aware schedules through the existing local repairer and nominal simulator. The best joint count remained 24. The audited 41-mission upper bound applies to the existing static mission rules and remains loose. Empty spacecraft relocation would require explicit flight, fuel, time, transportation, and risk accounting across planner, simulator, and recovery. This submission retains the current flight model.

Benchmark output now reports realized original mission completions separately from total completions. The counts are read from original mission IDs after event simulation. Forecast assignment counts and realized completion counts remain distinct. The final Release x64 build passed all self-tests. An eight-second Small run followed by an eight-second resume in a copied directory completed event simulation in both segments and reported 24 of 50 original missions completed. The cumulative search counter advanced from 27,226 to 52,526. All nine recorded Windows baseline and archive checksums matched. The final source package still requires a fresh Linux preflight.

### Mandatory scope at submission

The original specification and tracker Requirements sheet agree on core IDs CN-001–018. CN-008 explicitly requires changing routes, resources, spacecraft and missions. The simulator handles all four classes. The Dynamic Events section labels its scenario list as examples. New-colony discovery, population-change events and temporary resource unavailability remain outside the supported event vocabulary. Construction events and production cuts modify resource production. Route failures, ship outages and incoming requests trigger existing selective recovery. The optional meta-optimizer and hybrid challenges have experimental implementations, with no established general superiority.

### Performance statistics and measurement limits

The professor explicitly requests state work and search-space reduction. The benchmark `SEARCH_COVERAGE` record and scenario JSON `performance` section expose the following measurable alternatives to a global search-space census.

- **Routing state expansions** count expansion visits attributable to the reported retained schedule and completed simulation, plus retained allocation work where the benchmark reporting path supplies it. In ordinary Dijkstra a state is a vertex within one query. In constrained local routing a state is a live path label containing a vertex and accumulated route metrics. The constrained-label counter is a subset, and repeated visits across queries count separately. Rejected candidate work and interrupted route searches can be absent. Candidate evaluations remain a separate count.
- **Route-extension pruning percentage** is `100 × immediately rejected extensions / examined extensions` for the constrained routing calls represented in the retained schedule. Each examined extension contributes at most one rejection. Rejections include edge eligibility, fuel and deadline checks, dominance, and the heuristic label cap. The ratio measures observed pruning within this routing subproblem. It excludes branches never generated, labels deactivated later, and whole-plan pruning. The value is unavailable when the denominator is zero.
- **Population survival proxy** is population-weighted essential consumption coverage. In the Expanded model each populated location divides its population weight evenly among its applicable food and medicine accounts. Each account contributes its weighted unmet fraction, capped at one. Coverage is one minus the weighted mean of those fractions. The model has no mortality or demographic transition, so coverage cannot give a literal survival rate. The fuel field measures spacecraft fuel consumed and serves as an operating energy proxy. The model has no calibrated fuel-to-energy conversion.
- **Elapsed time and memory** in scenario JSON are sampled before result serialization. Peak bytes use Windows peak working set or Linux peak RSS and exclude the parent runner. Average replanning time is realized replanning seconds divided by the number of replans. It is unavailable when no replans occurred.

## Research questions

The evaluation examines scaling under fixed resource budgets, the effect of ship ranking on mission completion, the effect of routing information on delivered cargo, the strategic value of infrastructure selection, and the cost of conditional route recomputation. The algorithms and experimental score are defined in the [technical report](../../README.md).

## Methodology

The experiments used Visual Studio MSBuild 18.11, MSVC v145, and Release x64. Each configuration ran in a separate process with seed `20261118`. The generator uses `std::mt19937` and creates regional routes, long-range wormholes, colonies, stations, distinct food and medicine inventories, and seeded disruptions. The ordinary scenarios include route closures, ship losses, and production decreases. Inventories are evaluated through day 30. Aid missions are generated in addition to the input mission count.

| Dataset | Planets | Directed routes | Input missions |
|---|---:|---:|---:|
| Small | 100 | 500 | 50 |
| Medium | 1,000 | 10,000 | 500 |
| Large | 10,000 | 100,000 | 5,000 |
| Extreme | 100,000 | 1,000,000 | 50,000 |

| Mode | Treatment |
|---|---|
| `custom` | Weighted ship ranking, route-aware allocation, conditional route repair, and Knapsack construction. |
| `earliest` | Earliest feasible arrival replaces weighted ship ranking. Mission ordering and feasibility checks are shared. |
| `basic` | Allocation ignores routing cost and reachability. Subsequent scheduling and execution use the same feasibility checks. |
| `all-routes` | Every eligible departure route is recomputed. Fleet assignments and inventory plans are fixed. |
| `greedy-build` | Construction is selected by value per credit under the same budget. |
| `stress`, `stress-all-routes` | Conditional and unconditional recomputation are compared under the same 33 additional edge closures in the recorded medium pair. Closures occur at selected scheduled departures. |

The standard resource limits were 600 seconds and 1,024 MiB of peak working set. Engine time measures the benchmark internally. Runner wall time includes startup and polling. Completed runs in the comparison suite report in-process peak working set. The timed-out run reports the highest peak observed by the controller. Population survival, general state-space exploration, and search-space reduction percentage are recorded as `NA`.

## Scaling results

Completed rows are from the [comparison dataset](follow-up/results.csv). The extreme row is from the [initial scaling dataset](results.csv). Times for completed rows are engine times. The timeout row reports wall time.

| Size | Status | Time (s) | Peak working set (MiB) | Scheduled / rejected | Completed / failed | Delivered | Ending shortage | Score |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Small | Completed | 0.013 | 5.18 | 30 / 25 | 22 / 8 | 488 | 193.27 | 345.79 |
| Medium | Completed | 0.207 | 10.24 | 273 / 277 | 213 / 60 | 5,430.24 | 2,088.60 | 2,816.80 |
| Large | Completed | 10.813 | 52.26 | 2,605 / 2,897 | 2,150 / 455 | 55,468.20 | 20,232 | 33,893.70 |
| Extreme | Timed out | 600.238 | 409.12 | NA | NA | NA | NA | NA |

Large spent approximately 10.64 seconds in scheduling and expanded 11,074,447 graph nodes overall. Extreme finished generation and allocation. Its last checkpoint recorded 13,944 mission records evaluated during scheduling at 599.526 seconds. Simulation outcomes were unavailable. A separate [memory-limit experiment](limit-check/results.csv) terminated the extreme configuration during generation with a 64 MiB threshold and a reported peak of 101,482,496 bytes. The threshold is checked by polling and can be exceeded before termination.

## Algorithm comparisons

Percentage change is calculated relative to the comparison mode, as 100 × (custom − comparison) / comparison. Values are calculated from the recorded CSV fields.

| Metric and comparison | Small | Medium | Large |
|---|---:|---:|---:|
| Completed missions, custom vs. earliest arrival | 22 vs. 22 (0.00%) | 213 vs. 209 (+1.91%) | 2,150 vs. 2,138 (+0.56%) |
| Delivered quantity, route-aware vs. basic allocation | 488 vs. 455 (+7.25%) | 5,430.24 vs. 4,835.34 (+12.30%) | 55,468.20 vs. 49,083.50 (+13.01%) |
| Construction strategic value, Knapsack vs. greedy | 135 vs. 103 (+31.07%) | 238 vs. 238 (0.00%) | 3,495 vs. 3,490 (+0.14%) |

Earliest arrival consumed less fuel on large (91,596.2 versus 92,379.2 units). On large, greedy construction produced a slightly higher overall score (33,898.0 versus 33,893.7) despite its lower strategic value, with an ending shortage of 20,222.7 versus 20,232. These outcomes illustrate differences between a component objective and the system-level score. [Comparison data](follow-up/results.csv)

| Medium closure stress metric | Conditional | Every eligible route | Change |
|---|---:|---:|---:|
| Route recomputations | 35 | 215 | 83.72% fewer |
| Time spent in route recomputation | 8.257 ms | 12.915 ms | 36.07% lower |
| Total engine time | 0.110193 s | 0.102824 s | 7.17% higher |
| Completed / failed missions | 207 / 66 | 207 / 66 | Equal |
| Delivered quantity | 5,164.64 | 5,164.64 | Equal |

Conditional repair changed 29 routes, as did unconditional recomputation. The ordinary custom scenarios performed zero route recomputations. The stress comparison measures route repair with fixed assignments. [Stress data](follow-up/results.csv)

## Reproduction

Build Release x64 using the [build guide](../BUILD.md). From the repository root in Developer PowerShell, specify a fresh output directory for each run to keep the archived CSVs separate. The runner accepts `-Executable` if the executable is outside its default path.

```powershell
.\ChronosNexus\Run-Benchmarks.ps1 -Sizes small,medium,large,extreme -Seed 20261118 -Modes custom -TimeoutSeconds 600 -MemoryMiB 1024 -OutputDirectory .\x64\reproduction\scaling
.\ChronosNexus\Run-Benchmarks.ps1 -Sizes small,medium,large -Seed 20261118 -Modes custom,earliest,basic,all-routes,greedy-build -OutputDirectory .\x64\reproduction\comparison
.\ChronosNexus\Run-Benchmarks.ps1 -Sizes medium -Seed 20261118 -Modes stress,stress-all-routes -OutputDirectory .\x64\reproduction\stress
.\ChronosNexus\Run-Benchmarks.ps1 -Sizes extreme -Seed 20261118 -Modes custom -MemoryMiB 64 -OutputDirectory .\x64\reproduction\memory-limit
```

The [runner](../Run-Benchmarks.ps1) writes CSV rows, progress markers, and per-run standard output and error files. Its default output is the ignored `runs/` directory inside `benchmark-results/`. Published result CSVs, stress summaries, equivalence digests, and regression summaries are kept in the experiment directories. Log filenames in the CSV identify outputs available after reproducing a run. Use `-TracePlan` to retain exact decisions in those local logs.

## Limitations

These are single-seed, single-run observations. Timing differences, especially at subsecond durations, do not establish repeatable speedups. Ordinary synthetic disruptions had limited impact on selected routes. The stress case intentionally targets selected edges and does not measure fleet-wide or inventory replanning. The workload does not establish performance on unseen competition scenarios, and the reported score uses the experimental weights defined in the technical report.

## Inventory-aware route-cache evaluation

The opt-in `inventory` mode uses bounded forward-route caching. The `inventory-uncached` control runs the same inventory-aware scheduler without route reuse. The comparison uses paired scenarios with seeds `20261118`, `42`, `1729`, `8675309`, and `314159` on small and medium, and the first three seeds on large. The solver records exact assignments, rejections, and recoveries after the engine-time and peak-memory measurements. The [paired measurements](inventory-cache/results.csv) and [equivalence checks](inventory-cache/equivalence.csv) record the comparison.

All 13 pairs had identical decision traces and simulation outcomes. On large, mean engine time decreased from 25.61 s to 14.90 s, and mean graph expansions decreased from 22.19 million to 12.51 million. Mean peak working set increased from 58.43 MiB to 60.94 MiB. These are single paired observations per seed.

Run the following from the repository root to reproduce the paired matrix.

```powershell
foreach ($seed in 20261118, 42, 1729, 8675309, 314159) {
    $sizes = if ($seed -in 20261118, 42, 1729) { 'small', 'medium', 'large' } else { 'small', 'medium' }
    .\ChronosNexus\Run-Benchmarks.ps1 -Sizes $sizes -Seed $seed -Modes inventory-uncached,inventory -TracePlan -TimeoutSeconds 120 -OutputDirectory .\x64\reproduction\inventory-cache
}
```

Inventory-aware planning remains opt-in. In the preceding [scarcity stress comparison](inventory-robustness/stress-results.csv), reducing initial stock to 40% and retaining 139 ships increased timely fulfillment from 5.99% to 9.84% under inventory-aware scheduling, while ending shortage rose from 5,410 to 5,623.52 units. Exact route reuse preserves the policy's decisions, including this trade-off. Future evaluations should consider timely fulfillment, ending shortage and fuel jointly, especially when additional departures compete with suppliers' retained stock.

## Experimental Phase 2 evaluation

The [local-search algorithm note](../PHASE2.md) specifies the deterministic budgets, feasibility checks, and nominal objective. Comparisons use the same fixed obligations and generated event traces for `custom`, `inventory`, and `phase2`. The [paired results](phase2-final/results.csv), [stress results](phase2-final/stress.csv), and [regression output](phase2-final/self-test.txt) record the runs.

```powershell
foreach ($seed in 20261118, 42, 1729, 8675309, 314159) {
    $sizes = if ($seed -in 20261118, 42, 1729) { 'small', 'medium', 'large' } else { 'small', 'medium' }
    .\ChronosNexus\Run-Benchmarks.ps1 -Sizes $sizes -Seed $seed -Modes custom,inventory,phase2 -TimeoutSeconds 120 -OutputDirectory .\x64\reproduction\phase2
}
```

Run `--self-test` for the exact tiny and medium stress fixtures. The local counters report attempted and accepted moves, recovered obligations, examined route arcs, and arcs pruned by eligibility, resource bounds, dominance, or the active-label cap. The ratio of pruned to examined arcs describes these queries. It does not estimate the size of the full combinatorial search space.

All 39 Release x64 runs completed across 13 three-mode groups. The two controls reproduced their archived solution outcomes. Phase 2 accepted 56 of 1,908 trials and pruned 1,093,361 of 1,435,488 examined arcs (76.17%). It recovered one previously rejected mission, displacing another. Completion counts matched Phase 1 in every pair.

Mean timely fulfillment relative to Phase 1 changed by −0.33 percentage points on small, +0.09 on medium, and zero on large. The small continuity seed increased realized ending shortage by 36 units despite passing the nominal shortage guard. The scarcity and donor-cut stress cases matched Phase 1 on completion, timely fulfillment, and shortage. In particular, the scarcity case still left higher ending shortage than the original baseline. The results support constrained routing and dependency recovery on the exact fixtures without establishing a general improvement over Phase 1.

## Experimental Phase 3 evaluation

The [technical report](../../README.md#experimental-civilization-objective) defines the objective, normalization, and planner. The four modes receive the same scenario and obligations in each group and all use the same scoring profile. Production-cut events are visible only to the final simulator. Construction effects from the chosen plan are included in the nominal comparison.

```powershell
$common = @{
    Modes = 'custom', 'inventory', 'phase2', 'phase3'
    TimeoutSeconds = 180
    OutputDirectory = '.\x64\reproduction\phase3'
}
.\ChronosNexus\Run-Benchmarks.ps1 @common -Sizes small,medium,large -Seed 20261118
.\ChronosNexus\Run-Benchmarks.ps1 @common -Sizes small,medium -Seed 42
.\ChronosNexus\Run-Benchmarks.ps1 @common -Sizes medium -Seed 42 -Scenario scarcity
.\ChronosNexus\Run-Benchmarks.ps1 @common -Sizes medium -Seed 42 -Scenario production-cut
foreach ($profile in 'security', 'service') {
    .\ChronosNexus\Run-Benchmarks.ps1 @common -Sizes medium -Seed 42 -Scenario scarcity -ObjectiveProfile $profile
}
```

The CSV retains the historical score and adds the normalized objective, its components, critical-colony ending shortage and unserved demand, and nominal candidate counts. Completion and execution-failure rates use the fixed total of scheduled plus rejected obligations as the denominator. The existing weighted-cargo columns report all-obligation fulfillment. Engine time includes the extra planning and nominal replays. The historical graph counter describes the selected scheduling path and does not sum discarded Phase 3 proposals. The [run evidence](phase3/results.csv) and [regression output](phase3/self-test.txt) record this evaluation.

On the balanced continuity cases, Phase 3 scored 54.165 on small and 55.168 on medium, versus 54.095 and 55.048 for cached Phase 1. Small completed one fewer obligation and incurred more unserved demand. Medium completed two extra obligations and reduced unserved demand by 33 units, while ending shortage increased by six. On large, Phase 3 matched Phase 2 on measured solution outcomes but took 69.64 seconds versus 24.42 seconds.

Scarcity exposed a policy trade-off. The balanced and security profiles selected 86 completions, with critical-colony ending shortage of 190 and critical unserved demand of four. The service profile selected 87 completions, with those two deficits at 214 and seven. The comparison is within each weight profile. Score values across profiles use different definitions. On the surprise production-cut scenario, Phase 3 matched Phase 2 on the reported quality metrics.

All 36 Release x64 runs completed across nine four-mode groups. Seed 42 also reproduced Phase 2's small and medium standard outcomes under the balanced Phase 3 profile. Standard control outcomes matched the historical Phase 2 evaluation. A repeated small Phase 3 run matched the exact decision trace and objective telemetry. The matrix has one large seed and one timing observation per configuration.

## Feasibility-aware allocation study

Run the Release x64 study from the repository root using the preserved pre-decision-making executable and the current executable:

```powershell
./ChronosNexus/Run-Allocation-Study.ps1 -OriginalExecutable PATH_TO_ORIGINAL_EXE -Executable PATH_TO_CURRENT_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
```

The runner uses the same dataset generator, events, balanced objective, 35-second wall budget, and 1,024 MiB working-set budget for each configuration. See the [paired measurements](feasibility-aware-allocation.csv) and the [scarcity trace summary](feasibility-aware-scarcity-traces.csv). `tentative_cargo` sums requested upper bounds across probes and can count the same stock in several alternative attempts. `released_attempts` counts rejected probes whose trial state is discarded. No permanent reservation needs to be released for those failures. `trial_committed_cargo` precedes whole-plan objective acceptance, while `scheduled_aid_cargo` observes the retained schedule. Uninstrumented historical measurements are marked `NA`. The graph counter includes coordination expansions and the selected schedule's counters. It does not aggregate every discarded Phase 3 candidate. `completion_rate` uses scheduled plus rejected mission IDs, so its denominator changes with the set of aid missions; the fixed-obligation service measure remains available as `input_service`.

## Feasibility-aware allocation performance

```powershell
./ChronosNexus/Run-Allocation-Performance.ps1 -Executable PATH_TO_RELEASE_X64_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
./ChronosNexus/Run-Allocation-Performance.ps1 -Executable PATH_TO_RELEASE_X64_EXE -Diagnostic -OutputDirectory PATH_TO_NEW_DIAGNOSTIC_DIRECTORY
```

The normal study uses a 35-second wall limit and 1,024 MiB working-set limit, repeating both scarcity fixtures three times. The diagnostic option uses a 120-second wall limit. These limits are experimental. The runner compares the consolidated default, the previous full-ship aid search, and the indexed search in one binary. The SHA-256 field covers assignment, rejection, recovered mission, aid delivery, and civilization-score trace lines. The timing fields distinguish civilization planning, aid coordination, and its nominal replay. Reported route time is included in recovery time. The itinerary counter counts per-probe legacy validations and indexed initial or changed-tail validations. The setup timer includes collection of legacy plans or indexed lookup and maintenance. It excludes legacy booking replay, which is included in recovery time.

All ten completed legacy/indexed pairs matched on decision traces and reported quality. Both aid variants timed out during aid coordination on both Large cases at 35 seconds. The consolidated default completed both. A separate 120-second diagnostic of Large standard seed `20261120` timed out for both the preserved pre-index executable and the indexed executable. The pre-index executable predates the separate aid-stage marker. The indexed executable began aid coordination at 29.53 seconds. [Paired measurements](allocation-performance.csv) · [Diagnostic measurements](allocation-performance-diagnostic.csv)

### Reverse route bounds

```powershell
./ChronosNexus/Run-Allocation-Performance.ps1 -Executable PATH_TO_RELEASE_X64_EXE -RouteStudy -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
./ChronosNexus/Run-Allocation-Performance.ps1 -Executable PATH_TO_RELEASE_X64_EXE -RouteStudy -Diagnostic -OutputDirectory PATH_TO_NEW_DIAGNOSTIC_DIRECTORY
```

This study compares the consolidated default, the indexed allocator, and the indexed allocator with reverse bounds. It repeats both scarcity fixtures three times and uses production-cut seed `20261126` as the unseen case. The runner preserves the last flushed `AID_ROUTING` sample even if the process times out. Its counters are cumulative for completed probes. Edge counts include inspected adjacency entries, including unusable routes. An equivalent query has the same donor, receiver account, exact cargo, and route strategy. The study counts these repeats without adding a weighted route cache. The 120-second budget is a diagnostic limit.

All ten completed aid pairs matched on decision hashes and reported quality. Both aid variants timed out on both Large cases at 35 seconds. In the 120-second Large standard diagnostic, the indexed control timed out and the reverse-bound variant completed in 40.94 seconds. The last indexed sample counted 20,013 weighted searches and over one billion inspected edges, with zero equivalent repeats. The reverse-bound run evaluated the entire aid pass using 2,319 weighted searches and 497 reverse trees. These counts cover different amounts of completed work because the control timed out. [Paired measurements](aid-route-performance.csv) · [Diagnostic measurements](aid-route-diagnostic.csv) · [Large telemetry samples](aid-route-large-telemetry.csv)

## Expanded objective study

```powershell
./ChronosNexus/Run-Objective-Study.ps1 -Executable PATH_TO_RELEASE_X64_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
```

The study compares legacy Phase 3, expanded Phase 3, and expanded Phase 3 with indexed aid and reverse bounds. Limits are 45 seconds wall time and 1,024 MiB working set. The benchmark runner records `legacy_rescore` and `expanded_rescore` for the same realized plan. Compare each column only against the same formula and profile. Storage and runtime retain their usual benchmark definitions. The generated scenarios declare population and consumption but no development appraisals. The exact construction fixture in `--self-test` exercises the appraisal components separately. [Objective model and scope](../OBJECTIVE.md) · [Study measurements](objective-study.csv)

All 18 balanced Small and Medium runs completed with zero execution failures. The balanced expanded planner improved the expanded re-score in all six pairs (+0.57 to +1.49 points) and reduced the legacy re-score in all six. Ending shortage increased in every pair, and timely external fulfillment changed in only one pair, Small scarcity (+0.18 percentage points). This is a preference trade-off under the tested candidate set.

| Medium case | Ending shortage, legacy / expanded / expanded + aid | Fuel, legacy / expanded / expanded + aid | Completions, legacy / expanded / expanded + aid |
|---|---:|---:|---:|
| Standard | 1,909.70 / 2,090.00 / 2,276.32 | 10,550.90 / 10,550.90 / 8,771.15 | 238 / 238 / 193 |
| Scarcity | 5,404.63 / 5,456.93 / 5,600.93 | 3,158.91 / 3,158.91 / 1,966.92 | 68 / 68 / 50 |
| Production cut | 2,087.50 / 2,224.00 / 2,329.00 | 11,206.30 / 11,206.30 / 9,454.67 | 245 / 245 / 201 |

On Medium scarcity the security and service profiles matched the balanced profile on the reported service, shortage, completion, fuel, cost, waste, and risk outcomes. The exact controlled fixture detected preference-sensitive choices. Each benchmark cell is a single observation, so the study does not estimate timing variance. All three Large runs reached the 45-second limit during scheduling. Complete-plan quality is unavailable for Large. The CSV preserves each timeout and its last recorded stage.

## Computational budget study

```powershell
./ChronosNexus/Run-Anytime-Study.ps1 -Executable PATH_TO_RELEASE_X64_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
./ChronosNexus/Plot-AnytimeStudy.ps1 -SummaryCsv PATH_TO_ANYTIME_CSV -IncumbentsCsv PATH_TO_INCUMBENTS_CSV -OutputSvg PATH_TO_SVG
```

The controls use the same executable, datasets, seeds, constraints, and objective formulas, with the budget flags omitted. Seed `20261120` provides Large continuity. The other seeds exercise new standard, scarcity, production-cut, and urgent-event cases. The dynamic case adds a deterministic urgent request to the generated disruption stream. Study dimensions are 100/500/50, 1,000/10,000/500, and 10,000/100,000/5,000 planets, routes, and external missions before generated aid or activated urgent requests. Selected Small, Medium and Large budget configurations are repeated. The runner compares both objectives and includes experiments with indexed feasibility-aware aid and reverse bounds on selected Small and Medium cases.

An internal budget of zero in the CSV represents the unbudgeted control. The external watchdog remains active for all runs. Controls report simulated outcomes only when they complete. Budgeted runs have separate nominal incumbent samples and completed event simulation outcomes. The summary columns for realized scores, completions, shortage, service, and costs are unavailable when the event simulation does not finish. The first nonempty timestamp includes validation of the first nonempty candidate even if the active score favors an earlier incumbent. The logged unassigned count covers original external missions, before any urgent requests. Engine time is measured inside the executable. Wall time includes process launch, report I/O and watchdog sampling. Process peak working set is neither a heap allocation measurement nor a hard memory limit.

[Study summary](anytime-study.csv) · [Incumbent samples](anytime-incumbents.csv) · [Quality-versus-time curves](anytime-curves.svg) · [Budget implementation and analysis](../ANYTIME.md)

All 48 processes returned before the external watchdog. Of the 33 budgeted runs, 32 returned a validated incumbent and completed the event simulation. Twenty-two completed the full static candidate pipeline. The 1 ms run returned no validated plan. The maximum engine overshoot was 2.45 ms on that run. Engine time stayed within the requested limit for every tested budget of 25 ms or more. The maximum end-to-end wall overshoot was 102.23 ms, including launch and reporting. The largest budgeted engine working-set peak was 84.95 MiB. All 306 incumbent samples maintained strictly increasing scores under each run's active objective.

| Scenario and active objective | Budget | First nonempty candidate | Engine return | Completed / failed | Realized legacy / expanded |
|---|---:|---:|---:|---:|---:|
| Small standard, legacy | 25 ms | 6.05 ms | 21.72 ms | 19 / 1 | 55.335 / 73.591 |
| Medium standard, legacy | 100 ms | 16.16 ms | 90.08 ms | 79 / 0 | 52.761 / 74.759 |
| Medium standard, legacy | 750 ms | 14.64 ms | 414.52 ms | 251 / 1 | 56.880 / 74.344 |
| Large standard, legacy | 35 s | 0.145 s | 32.13 s | 2,414 / 13 | 56.652 / 74.071 |
| Large standard, legacy, two repeats | 45 s | 0.128–0.148 s | 42.11–42.14 s | 2,414 / 13 in both | 56.652 / 74.071 in both |
| Large dynamic, legacy | 35 s | 0.148 s | 32.10 s | 2,475 / 10 | 56.524 / 74.149 |

The current unbudgeted Large controls completed in 34.19 s and 35.96 s. These measurements differ from the earlier objective-study timeouts. Every budgeted Large run stopped during candidate planning and completed simulation with the same realized scores and mission counts as its paired control. Large standard published its final incumbent at 22.21–23.08 s. Recorded validation accounted for 0.66–0.79 s across budgeted Large runs. The original-obligation gaps remained substantial, with 3,017 external missions unassigned on Large standard and 2,971 on Large dynamic.

A generous budget reproduced the tested legacy controls' reported outcomes. The expanded model sometimes selected a materially different plan. On Medium dynamic it increased its realized score from 75.904 to 76.074 while completions dropped from 255 to 208 and ending shortage rose from 2,160.68 to 2,313. On Small scarcity the expanded score preferred the empty plan to serving six missions. This reflects the active objective's trade-off between reported stock security, costs, and service. The CSV retains both scores and raw outcomes. Rare wall-time or memory peaks outside these scenarios remain possible.

## Security-priority objective comparison

```powershell
./ChronosNexus/Run-Anytime-Study.ps1 -Refinement -Executable PATH_TO_RELEASE_X64_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
```

The refinement matrix compares both weighted objectives and the lexicographic security-priority policy on matched inputs. Where wall budgets are specified, the incumbent log contains the nominal decision coordinates and the summary reports outcomes only for completed event simulation. Medium scarcity includes indexed aid with reverse bounds. The security and service weight profiles are sensitivity cases. Compare those profiles on raw outcomes because their numerical scores use different weights. Recorded operating cost, fuel, waste and risk remain separate from measured computation.

At the 2.5 s Small and 5 s Medium budgets, security priority improved realized essential coverage and total unserved consumption over expanded weighted planning on all ten matched cases. It lowered total ending shortage on nine. The exception was Small scarcity seed `20261130`, where it served six missions and lowered critical shortage from 35 to 15, while total ending shortage rose from 491 to 527.7. Against the matched legacy controls, coverage improved in six cases and tied in four. Total ending shortage rose in two cases. The unseen Small dynamic case completed 20 missions versus 18 for legacy, with higher fuel use and 33 more units of ending shortage.

| Matched case | Policy | Completed / failed | Critical ending / critical unserved | Total ending / total unserved | Fuel |
|---|---|---:|---:|---:|---:|
| Medium scarcity, indexed aid, unbudgeted | Expanded | 50 / 0 | 350 / 30 | 5,600.93 / 1,664.07 | 1,966.92 |
| Medium scarcity, indexed aid, unbudgeted | Security priority | 67 / 0 | 0 / 0 | 5,177.53 / 1,435.07 | 3,579.82 |
| Medium urgent events, 5 s | Expanded | 208 / 2 | 200 / 0 | 2,313 / 1,213 | 9,034.21 |
| Medium urgent events, 5 s | Security priority | 256 / 2 | 150 / 0 | 1,879.86 / 145.72 | 10,974.48 |

In Medium scarcity, the security weighted profile selected the empty plan, while the service weighted profile completed 50 missions. Both left 350 units of critical ending shortage. On Medium urgent events those profiles completed 64 and 208 missions, respectively, and both left 200 critical units. This sensitivity supports reporting the raw service and security measures. The 100 ms runs on that case returned validated partial plans and no completed event simulation. For the first 5 s security-priority repeat, the nominal trace first validated a nonempty schedule by 44 ms, reached 64 assignments by 145 ms, and reached 257 by 566 ms. Essential coverage rose from 98.97% to 99.85%, and critical ending shortage fell from 200 to 150 along that trace.

[Small and Medium outcomes](security-priority-small-medium.csv) · [Small and Medium incumbent traces](security-priority-small-medium-incumbents.csv)

All ten Large processes returned a validated plan and completed the event simulation. Each hit its internal planning cutoff during scheduling with aid. The tested policies returned the same realized outcomes per input at 35 s and 45 s. Standard completed 1,953 missions with nine failures, while the unseen urgent-event case completed 1,956 with 15 failures. Both left 2,000 units of critical ending shortage. No construction was selected before the cutoff. Security-priority runs first validated a nonempty candidate in 0.273–0.397 s, returned in 32.23–42.47 s and peaked at about 85 MiB of working set. This measures the current candidate-generation bottleneck under a shared budget. Later alternatives were unavailable for comparison.

All 84 processes returned before the external watchdog. The three 100 ms Medium runs are the only runs without complete event simulation. Elapsed engine time stayed within the tested limits. The external wall time includes process launch and reporting and can exceed very short internal budgets.

[Large outcomes](security-priority-large.csv) · [Large incumbent traces](security-priority-large-incumbents.csv)

## Balanced multi-objective study

```powershell
./ChronosNexus/Compare-BalancedCandidates.ps1 -Executable PATH_TO_RELEASE_X64_EXE -OutputCsv PATH_TO_CANDIDATE_CSV
./ChronosNexus/Run-Anytime-Study.ps1 -BalancedStudy -Sizes small,medium,large,extreme -Executable PATH_TO_RELEASE_X64_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
./ChronosNexus/Plot-AnytimeStudy.ps1 -BalancedStudy -SummaryCsv PATH_TO_ANYTIME_CSV -IncumbentsCsv PATH_TO_INCUMBENTS_CSV -OutputSvg PATH_TO_SVG
```

The common-pool audit exports validated nominal Phase 3 candidates before any indexed aid pass. Its Pareto labels include coverage, service, critical and total shortages and unmet consumption, transportation, fuel, waste, risk, and construction. The end-to-end study also exercises indexed aid on Medium scarcity. The newer standard and production-cut seeds are held out from tolerance selection. Extreme is a preliminary standard synthetic case with an external watchdog, a sampled 1,024 MiB threshold, and 60, 120 and 300 second internal budgets. The initialization timestamp includes generation, objective setup, and preliminary reporting. Search counters describe the retained schedule only. A global search-space reduction percentage requires a comparable unpruned search and is unavailable.

### Common validated candidate pool

Medium scarcity yielded six candidates, five nondominated on the recorded coordinates. The banded selector chose candidate 2 and strict priority and the reference constraint chose candidate 5. Both had 170 units of critical ending shortage. Candidate 2 had higher service and no construction expenditure, while candidate 5 had higher coverage, lower fuel, and lower total unmet consumption. Indexed aid was excluded from this common pool. Medium urgent events yielded six nondominated candidates. Strict, banded, constrained and legacy selection chose candidate 3. The lowest-fuel nonempty candidate used 3.02% less fuel, with lower coverage and timely service. No cheaper candidate met the exact reference constraints. The observed alternatives do not establish that a cheaper joint allocation or route is impossible. [Candidate pool and Pareto labels](balanced-candidates.csv)

### End-to-end Medium trade-offs

| Case and policy | Completed | Critical ending / unmet | Total unmet | Timely service | Fuel |
|---|---:|---:|---:|---:|---:|
| Scarcity, expanded indexed, unbudgeted | 50 | 350 / 30 | 1,664.07 | 6.05% | 1,966.92 |
| Scarcity, strict indexed, unbudgeted | 67 | 0 / 0 | 1,435.07 | 5.81% | 3,579.82 |
| Scarcity, banded indexed, unbudgeted | 67 | 0 / 0 | 1,620.07 | 6.05% | 3,523.64 |
| Urgent events, expanded, 5 s | 208 | 200 / 0 | 1,213.00 | 34.94% | 9,034.21 |
| Urgent events, strict or banded, 5 s | 256 | 150 / 0 | 145.72 | 36.10% | 10,974.48 |

All three indexed band widths returned the same scarcity outcome at 5 s. Against strict indexed aid, the balanced policy saved 1.57% fuel and 3.43% transport, selected zero rather than five projects, preserved both critical outcomes and all 17 additional completions, and retained about 19% of the strict reduction in total unmet consumption against the unbudgeted expanded reference. The coverage improvement retained was about 11%. No cheaper equivalent urgent-event plan was found. Strict and balanced urgent-event repeats had identical reported outcomes; engine times were 0.414–0.451 s and 0.428–0.429 s respectively. These repeats do not isolate comparator overhead.

The held-out Small standard case tied strict priority on coverage, completions, unmet demand, and fuel. On held-out Medium production cut, the balanced and strict policies each completed 248 missions and left 150 critical units short. Balanced planning left 341 units of total unmet consumption versus 293.5 under strict priority, with slightly higher fuel use. These regressions place limits on adopting the banded policy as a default.

On the held-out Large standard case, all six runs completed event simulation. All three policies stopped during candidate planning at 35 s and finished static planning at 45 s. Both strict and balanced priority completed 2,495 missions with 14 failures and 1,505 units of critical ending shortage. Balanced had no fuel savings and left 2,276.26 units of total unmet consumption versus 1,913.31 under strict priority. The legacy plan completed 2,492 with 15 failures and left 2,034.31 units of total unmet consumption. The 45 s strict and balanced runs took 36.78 and 36.87 s and peaked at 84.81 and 85.21 MiB respectively.

[Small, Medium and Large results](balanced-study.csv) · [Incumbent traces](balanced-incumbents.csv) · [Coverage-versus-time curves](balanced-curves.svg)

### Preliminary Extreme study

The retained observations use one seed and the same 100,000 planets, 1,000,000 routes, 50,000 original missions, and event stream. The 60 and 120 s legacy runs executed sequentially. The strict and balanced observations executed as a concurrent cohort, overlapping part of the 300 s legacy run. The CSV records this execution context. Use `-Sizes extreme -ExtremePolicy POLICY -ExtremeBudgetsMs LIMIT` to reproduce an individual cell. A duplicate strict launch from the sequential batch was stopped once the three legacy rows had been saved. The independent strict cohort supplied the reported rows. Differences in time and assignment counts across execution contexts cannot isolate policy overhead or establish a quality ranking under equal resources.

| Policy | Assigned at 60 s | Assigned at 120 s | Assigned at 300 s | Completed / failed at 300 s |
|---|---:|---:|---:|---:|
| Legacy | 73 (0.146%) | 206 (0.412%) | 462 (0.924%) | 460 / 2 |
| Strict | 8 (0.016%) | 76 (0.152%) | 434 (0.868%) | 432 / 2 |
| Balanced | 27 (0.054%) | 77 (0.154%) | 434 (0.868%) | 432 / 2 |

All nine retained runs stopped during initial scheduling and completed event simulation of their validated partial plans. Generation took 0.49–1.18 s, initialization finished by 1.27 s, and the first validated nonempty candidate arrived in 2.40–5.20 s. Peak working sets were approximately 743–745 MiB. All retained runs met their time budgets and stayed below the sampled 1,024 MiB threshold. All left 20,000 units of critical ending shortage. Realized essential coverage was 98.876–98.879%, which reflects substantial existing supply alongside minimal mission assignment. At 300 s the balanced and strict plans each consumed 25,843.71 fuel and left 201,535 units of total ending shortage. The retained schedules recorded roughly 139 million graph-node expansions each. Later improvement stages were unreached, so their pruning counters were zero. No comparable unpruned Extreme control was run.

[Extreme outcomes and execution context](balanced-extreme.csv) · [Extreme incumbent traces](balanced-extreme-incumbents.csv) · [Extreme assignments over time](balanced-extreme-curves.svg)

## Initial scheduling scalability

### Exact route-search reduction

Run the same study command below with `-RouteReductionStudy` in place of `-InitialSchedulingStudy` to add the indexed-plus-pruning variant. The urgent-event case has two repetitions per mode. The pruned variant uses the same objective, mission ordering, constrained routes and reservation checks. On the matched Large case it issued 5,016 searches versus 8,402 (40.3% fewer), expanded 6.25 million nodes versus 11.30 million (44.6% fewer) and reduced initial scheduling from 6.45 s to 4.56 s. Final assignment hashes matched. Compare expansion percentages only at equivalent decision work. Within fixed Extreme budgets, faster variants can expand more nodes while processing more missions. [Pruning argument and routing alternatives](../ANYTIME.md#exact-carrier-and-fuel-pruning)

The Large indexed control averaged 1,136 expanded nodes per found query and 9,795 per missing query. It captured 6,240 exact cache hits, while the Extreme 60 s indexed control captured only a few. The Large pruned pass made 2,232 carrier rejections and skipped 75 minimum-time fallbacks on fuel grounds. Cache hits describe the queries actually made and retained by the cache. They do not measure overlap across distinct cargo, weights or endpoints.

| Extreme budget | Hash attempts/s and assignments | Indexed attempts/s and assignments | Pruned attempts/s and assignments |
|---|---:|---:|---:|
| 60 s | 9.97 / 55 | 20.04 / 108 | 56.30 / 436 |
| 120 s | 9.49 / 108 | 21.76 / 334 | 55.65 / 1,154 |

All six runs returned a validated partial plan and completed event simulation. At both budgets, every indexed assignment line appeared verbatim in the corresponding pruned trace. At 120 s, pruning evaluated about 2.6 times as many attempts with 2.9% fewer aggregate graph expansions. The pruned plan completed 1,148 missions with six failures, up from 332 completions and two failures. Critical ending shortage was unchanged at 20,000. The primary limiting stage remained initial scheduling.

[Route-reduction measurements](route-reduction-study.csv) · [Validated nominal incumbents](route-reduction-incumbents.csv)

The 300 s follow-up ran only the promising pruned mode. Use `-RouteReductionStudy -Sizes extreme -InitialVariants pruned -ExtremeBudgetsMs 300000`. It validated 5,841 assignments (11.68%) at 297.93 s and returned in 299.87 s wall time, peaking at 755.51 MiB. Event simulation did not finish. The 18.14% timely fulfillment, 20,000 critical ending shortage, and 127,403.73 unmet consumption at that checkpoint are nominal forecasts. The earlier indexed run assigned 2,200 and completed event simulation. It is a historical reference, with no same-session 300 s timing control. [Follow-up summary](route-reduction-300.csv) · [Follow-up incumbents](route-reduction-300-incumbents.csv)

```powershell
./ChronosNexus/Run-Anytime-Study.ps1 -InitialSchedulingStudy -Sizes small,medium,large,extreme -ExtremeBudgetsMs 60000,120000 -Executable PATH_TO_RELEASE_X64_EXE -OutputDirectory PATH_TO_NEW_RESULTS_DIRECTORY
```

The runner compares the original and indexed routing workspaces sequentially with the same Legacy objective, mission order, seeds, constraints and generated event streams. The external watchdog and 1,024 MiB sampled working-set limit remain active. Assignment hashes include mission, spacecraft, departure, arrival and exact route data. Compare hashes only when decision work finishes or a fixed prefix is matched. Runs interrupted at the same wall budget can process different numbers of missions. Route nodes and edges count completed shortest-path queries, and route elapsed time includes interrupted queries. [Instrumentation and complexity](../ANYTIME.md)

All six completed Small, Medium and Large pairs produced identical final assignment hashes and realized outcomes. The indexed initial scheduler was 1.29–1.93 times as fast over these pairs. On Large, route searches accounted for 8.44 of 8.89 s of baseline initial scheduling. Inventory probes accounted for approximately 0.019 s. The indexed pass took 5.77 s and issued the same 8,402 searches, explored the same 11.30 million vertices and inspected the same 112.24 million adjacency entries. Both had 6,240 existing route-cache hits, 40,618 ship inspections and 44,755 tentative inventory probes. The retained indexed workspace capacity was 454,272 bytes. The whole engine took 37.95 s for the control and 35.28 s indexed, so most elapsed time remained in later steps.

| Extreme budget | Tested per initial-scheduler second, hash / indexed | External assignments, hash / indexed | Completed / failed, hash → indexed |
|---|---:|---:|---:|
| 60 s | 12.32 / 26.45 | 71 / 167 | 71 / 0 → 167 / 0 |
| 120 s | 14.49 / 29.55 | 200 / 502 | 199 / 1 → 499 / 3 |
| 300 s | 16.25 / 36.22 | 756 / 2,200 | 752 / 4 → 2,189 / 11 |

All four runs returned validated partial plans and completed event simulation. The common nominal prefix samples matched on both scores and every recorded quality metric. Every assigned trace line in each hash control also appeared verbatim in the indexed trace at the same budget. At 120 s, timely external fulfillment rose from 1.16% to 2.66% and unmet consumption fell from 134,218.42 to 134,005.42. Ending shortage rose from 200,831 to 201,637. Critical ending shortage stayed at 20,000. More missions also increased transport, fuel and risk. The 120 s indexed peak was 748.08 MiB versus 744.03 MiB for hash routing. The workspace reserved about 4.04 MiB. Equal-budget comparison therefore measures more search completed within the limit, alongside the consequences of assigning more missions.

[Sequential results and assignment hashes](initial-scheduling-study.csv) · [Validated incumbent samples](initial-scheduling-incumbents.csv)

The 300 s pair was run sequentially after the shorter comparisons showed higher throughput. To reproduce it, use the same command with `-Sizes extreme -ExtremeBudgetsMs 300000` and a fresh output directory. All 756 hash assignments appeared verbatim in the indexed trace. Both runs stopped during initial scheduling and completed simulation. Indexed assigned 4.40% of external missions versus 1.51% for hash, and peak working set rose from 746.75 to 752.56 MiB. Wall times were 298.41 and 298.91 s, respectively. Timely fulfillment rose from 3.80% to 9.11% and unmet consumption fell by 1,688.27 units. Critical ending shortage held at 20,000. Total ending shortage rose by 2,524.27 units, and fuel rose from 44,287.70 to 123,902.12. The larger plan also had higher transportation costs, waste and risk. The same-budget results show a capacity improvement with mixed civilization outcomes.

## Extended search preliminary evaluation

Run `./ChronosNexus/Compare-LongSearch.ps1 -Executable .\x64\json-bin\ChronosNexus.exe -OutputDirectory .\x64\long-study -Seconds 5` from the repository root. The twelve preliminary runs were sequential. All used the Legacy objective, pruned indexed construction and indexed aid with reverse bounds, with identical inputs within each case. All completed event simulation.

| Case | Baseline realized Legacy | Fixed | Adaptive |
|---|---:|---:|---:|
| Small standard | 58.2487 | 58.4838 | 58.5471 |
| Small scarcity | 54.2804 | 54.2929 | 54.2929 |
| Small urgent events | 52.2803 | 52.2803 | 52.2803 |
| Medium production cut | 61.0162 | 61.0162 | 61.0162 |

On Small standard, adaptive completed 26 missions versus 27 for the baseline and left 62.48 units of unmet consumption versus 52.48. The scalar improvement therefore came with a realized welfare trade-off. At the 60-second budget the adaptive standard run improved the nominal score from 58.7871 to 59.0712, with its final best found at 2.11 s. It evaluated 64,663 feasible long-search candidates, skipped 6,026 recent duplicate signatures, and completed simulation. Peak process working set was 9.27 MiB. It found no later improvement in that run, and no proof of exhaustion. This is evidence of early improvement and subsequent stagnation on one seed. It does not establish multi-hour benefit or adaptive superiority. Large and Extreme extended-search experiments remain pending. The prior routing studies characterize initialization only.

Checkpoint validation separately recovered an incumbent and increased the saved iteration count from 1,547 to 3,133, accepted a compatible replay, and rejected a different seed. Release x64 and the regression suite passed, including exhaustive comparison of the two feasible portfolios in the one-project fixture. Full-duration results remain pending.

[Paired summary](long-search-study.csv) · [Incumbent curves as CSV](long-search-progress.csv) · [One-minute trace](long-search-minute.csv) · [Multi-hour commands](../ANYTIME.md#running-and-recovery)

### Neighborhood redesign experiment

The development matrix compares the baseline, historical fixed and adaptive search, and two booking-neighborhood variants. Use `Compare-LongSearch.ps1 -Neighborhoods -Seconds 5` with the usual executable and output-directory parameters. Use `-HeldOut` for the separate Small seeds. `-Modes` and `-Scenarios` select subsets. The first version overused its leading operator and grew the edit radius linearly. The revised version switches to round robin during stagnation, grows the edit radius logarithmically and samples initially local carriers directly. Its checkpoint identity differs from the first version.

The revised 30 s standard comparison reached nominal Legacy 59.09389 with improving-only neighborhoods, 59.07124 with historical adaptive search and 58.97680 with downhill acceptance. The latter improved as late as 12.47 s, but did not catch the other modes. The 5 s revised scarcity and urgent-event cases improved by about 0.01451 and 0.00179 realized points over the historical adaptive control. The revised Medium production-cut candidates also improved over the historical control. A reported improvement after exploratory acceptance is a sequence observation, without proof that the downhill move was necessary.

[First design outcomes](neighborhood-v1.csv) · [Revised development outcomes](neighborhood-v2-5.csv) · [Convergence curves](neighborhood-convergence.svg) · [30-second ablation](neighborhood-v2-30.csv)

On held-out five-second cases, the revised exploratory mode improved realized Legacy relative to historical adaptive search by 0.05063 on standard, 0.71139 on scarcity, and 0.01005 on urgent events. Mission completions and unmet consumption matched historical adaptive on each of these three cases. The strongest scarcity gain reduced critical ending shortage from 4.00 to 1.75 and fuel from 371.44 to 328.79 while raising transportation cost from 312.32 to 330.23. The improving-only ablation matched the exploratory variant on scarcity and urgent events and was slightly behind it on held-out standard. The 60 s development urgent-event run found its best around 0.02 s despite 212,448 attempts, so its extra budget did not improve the result. The observed duplicate count covers the bounded recent cache and cannot establish global diversity or provable exhaustion.

All sampled revised traces checked so far were nondecreasing in nominal Legacy. A short interrupted-run checkpoint test resumed from iteration 2,526 to 4,757, with its saved nominal Legacy rising from 53.07452 to 53.09232. The previous tiny exact regression remains a one-project case. The redesigned operators have no exact gap for these generated galaxies.

[Held-out outcomes](neighborhood-heldout.csv) · [Held-out progress](neighborhood-heldout-progress.csv) · [60-second development outcomes](neighborhood-v2-60.csv)

The five-minute follow-up on held-out Small standard finished event simulation with 13 completions and zero failures. Its nominal best was 56.39910 at 6.45 s, and its realized Legacy score was 56.32274. It generated 1,406,887 attempts, skipped 239,660 recent duplicates and completed 1,167,227 nominal evaluations. Peak working set was 8.62 MiB. This run improved slightly over the five-second outcome but added no evidence of improvement after the first minute. Keep the default planner. The next research question is whether coordinated repairs with additional decision variables can improve the plateau, rather than increasing the budget for this neighborhood mix. Budgets from 15 minutes to eight hours remain untested.

[Five-minute outcomes](neighborhood-v2-300.csv) · [Five-minute progress](neighborhood-v2-300-progress.csv) · [Convergence curve](neighborhood-five-minute.svg)

### Exact hybrid comparison

The six configurations ran sequentially at five seconds on each held-out Small case, using the same Legacy objective and scenario. All 18 completed event simulation. The exact hybrid improved realized Legacy over the strongest historical variant on standard (56.67484 versus 56.30060) and urgent events (58.12866 versus 57.89919). It completed one and three fewer missions respectively, with 3.0 and 3.5 more units of unmet consumption. Scarcity exhausted the restricted menu after 2,880 replay attempts and returned 52.87579. The neighborhood search reached 53.56230 under the same nominal objective, leaving at least 0.68651 Legacy points outside the exhausted menu. The full-problem gap remains unknown.

At 30 seconds, standard reached nominal 56.78578 at 23.01 s and urgent events reached 58.71638 at 13.62 s. Neither exhausted its menu. Both scores improved over the five-second observations. Standard realized unmet consumption rose to 89.172. Longer enumeration is demonstrably able to improve this scalar on two cases, with no evidence here beyond 30 seconds or of broad quality superiority. A separate scarcity replay recovered the checkpoint with the same realized score. Release x64 and all self-tests passed.

[Matched results](exact-hybrid-5.csv) · [Five-second curves](exact-hybrid-curves.svg) · [30-second results](exact-hybrid-deeper.csv) · [30-second traces](exact-hybrid-deeper-progress.csv) · [Restricted model and recovery](../ANYTIME.md#exact-hybrid-for-small-instances)

### Expanding master and native cargo probe

The matched Small scarcity case used seed 20270119 and the same Legacy objective, event stream, and one-minute budget. Exhaustive pairing admitted 30,163 columns, finished 690, and reached 53.80834 with 1.006 units of critical ending shortage. Geometric pairing admitted 29,895, finished 17,045, and reached 54.14372 with zero critical ending shortage. That matched the same-budget improving-only control, with six completions and 125 units of unmet consumption. The geometric pass recorded eight master improvements versus three for exhaustive pairing. The five-minute exhaustive run also reached 54.14372, at 90.45 seconds. Geometric pairing reached it at 24.83 seconds. The comparison establishes better use of the tested time budget on this seed. It does not establish a global gap or an eight-hour benefit.

The standalone HiGHS 1.16.0 Windows x64 probe solved the four-leg continuous cargo LP in approximately 2.3 ms on the preserved run. The analytic optimum is 14.25 and the recipient-first cost is 37, a 61.49% reduction for the fixed-departure fixture. The release was retrieved through an approved network retry. From an x64 Developer PowerShell with the archive extracted, run:

```powershell
.\ChronosNexus\Run-Highs-Cargo-Probe.ps1 -HighsRoot .\x64\solver-probe\release -OutputDirectory .\x64\solver-probe\reproduction
```

[One-minute exhaustive comparison](expanding-scarcity-60.csv) · [Geometric comparison](expanding-v2-60.csv) · [Geometric master trace](expanding-v2-60-master.csv) · [Five-minute exhaustive results](expanding-scarcity-300.csv) · [Native cargo probe](highs-cargo-probe.csv)

The backpressure refinement retains the existing admission cap and geometric pairing, with an explicit oldest-column probe. At 60 s it admitted 24,537 columns and completed 24,504, leaving 33 pending versus 12,850 in the geometric-only run. It reached the same 54.14372 Legacy score at 17.40 s versus 24.83 s. Peak working set fell from 111.39 to 91.74 MiB. It generated 629,048 column observations, identified 604,511 canonical repeats, rejected 212,987 incompatible substitutions before replay, and obtained four master improvements. These counts measure distinct itinerary encodings and actual frontier work. They do not establish dominance or count globally distinct civilization plans.

The 30 s welfare-priority scarcity run completed six missions with zero failures, eliminated critical ending shortage, and recorded 89 units of unmet consumption versus 125 under the observed Legacy plan. Its Legacy score was 53.22966. These are illustrative outcomes under different policies and budgets, without an isolated causal estimate of the policy effect. Welfare prioritizes consumption and service ahead of weighted operational savings.

At five minutes, backpressure finished all 29,756 admitted columns and performed 180,668 master replays, including four incumbent improvements. It finished at 297.35 s, completed event simulation, and peaked at 112.55 MiB. Final realized Legacy stayed 54.14372, with zero critical ending shortage, six completions and 125 unmet units. Its last improvement occurred at 15.65 s. After the key-byte cap filled, 1,264,604 nonduplicate column observations could not enter the master. Complete generator proposals could still compete, but their combination space ceased expanding. There is no evidence here of productive multi-hour use or an optimality certificate. The 15-minute, 30-minute and eight-hour configurations remain unmeasured.

A resumed one-minute checkpoint advanced from column 24,504, partner 7, to column 28,467, partner 0. Cumulative master replays advanced from 146,317 to 179,569 and the Legacy incumbent remained 54.14372. Recovery kept the frontier and did not restart enumeration at column zero. Release x64, all self-tests, and the native probe reproduction passed.

[Backpressure at one minute](expanding-v3-60.csv) · [Welfare-priority scarcity](expanding-v3-welfare-30.csv) · [Backpressure at five minutes](expanding-v3-300.csv) · [Master counters](expanding-v3-300-master.csv) · [Convergence curve](expanding-v3-curves.svg)

## Submission verification

The delivery configuration uses pruned indexed initial scheduling and welfare-priority comparison. Small extended experiments add the existing expanding hybrid and indexed aid with reverse bounds. The Medium, Large, and Extreme delivery cells use the fixed anytime pipeline. The historical default remains available. Both sides of each pair used seed 20261217, the same generated event stream and the same limits. The baseline used Legacy and the original initial scheduling path. This is an end-to-end configuration comparison, so it does not isolate the effect of one change. Legacy and Expanded were separately recomputed for both outputs. The listed times are engine times.

| Size | Budget | Baseline completed / failed | Delivery completed / failed | Baseline / delivery engine s | Delivery peak MiB | Static planning / event replay |
|---|---:|---:|---:|---:|---:|---|
| Small | 5 s | 27 / 1 | 29 / 1 | 0.04 / 1.00 | 6.97 | Budget stop / complete |
| Medium | 8 s | 248 / 2 | 248 / 2 | 1.00 / 0.77 | 14.28 | Complete / complete |
| Large | 45 s | 2,404 / 11 | 2,404 / 11 | 40.74 / 37.00 | 85.62 | Complete / complete |
| Extreme | 60 s | 65 / 1 | 467 / 3 | 57.30 / 57.19 | 746.56 | Partial at initial scheduling / complete |

All eight returned validated nominal plans and completed the event simulation. The Small delivery case left zero critical ending shortage versus 15 in the baseline, and reduced unmet consumption from 33.78 to 11.83. Overall ending shortage increased from 122.34 to 132.59. Medium unmet consumption dropped from 254.96 to 248.79 with slightly higher ending shortages. Large selected 64 construction projects in both modes. The Extreme delivery plan left 49,531 of 50,000 original missions unassigned, selected no construction before the cutoff, and applied 1,001 events. The final simulation is evidence that a budgeted partial plan can execute at Extreme scale. It does not establish high assignment coverage or full planning completion. The repeated event-simulation route counts describe applied replanning operations. Search-space reduction is reported on matched work in the earlier route-search study; a global percentage for runs with different search effort has no measured denominator.

Reproduce from the repository root with PowerShell 7 after a Release x64 build:

```powershell
.\ChronosNexus\Test-Delivery.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\delivery-reproduction
```

[Eight-run measurements](delivery-end-to-end.csv) · [Matched pruning study](route-reduction-study.csv) · [Build and execution](../BUILD.md)

The submission runner was exercised for 60 s followed by an 8 s resume using the same executable, seed, strategy, and welfare policy. It produced readable JSON results and checkpoint files, CSV progress and milestones, and an SVG chart. The first segment returned after 57.10 engine seconds with 30 completed missions, one failure, zero critical ending shortage, and 12.12 unmet units. The final saved master cursor advanced from 9,352 to 9,913 on resume and cumulative master replays advanced from 88,004 to 94,344. The same incumbent was retained. Its Legacy and Expanded realized cross-scores were 57.73868 and 73.39116. The subsequent full run is preserved in the [original eight-hour benchmark baseline](baselines/README.md).

The JSON examples were also exercised independently. The shortage scenario completed one delivery and exported one preventive decision. The replanning scenario applied four events and exported four repair decisions, with two completions and one failure.

[Runner progress](delivery-minute-progress.csv) · [Milestones](delivery-minute-milestones.csv) · [Final JSON](delivery-minute-final.json) · [Convergence chart](delivery-minute-convergence.svg)

### Final pre-experiment comparison

The bounded preflight compared four configurations on held-out Small scarcity and urgent-event cases (seeds 20270119 and 20270120), with the same 12-second budget, welfare policy, pruned initial scheduler, indexed aid and reverse bounds. All eight runs returned validated plans and completed simulation.

| Scenario | Mode | Completed / failed | Critical ending shortage | Unmet consumption | Realized Legacy / Expanded |
|---|---|---:|---:|---:|---:|
| Scarcity | Fixed anytime | 6 / 0 | 4 | 89 | 51.93680 / 65.99494 |
| Scarcity | Improving-only neighborhood | 6 / 0 | 1.75 | 89 | 52.64824 / 66.04702 |
| Scarcity | Static exact hybrid | 6 / 0 | 4 | 89 | 51.96142 / 66.04445 |
| Scarcity | Expanding hybrid | 6 / 0 | 1.002 | 89 | 52.89555 / 66.04787 |
| Urgent events | Fixed anytime | 22 / 2 | 0 | 14.41 | 57.35490 / 72.81990 |
| Urgent events | Improving-only neighborhood | 21 / 2 | 0 | 29.04 | 57.42855 / 72.99104 |
| Urgent events | Static exact hybrid | 19 / 2 | 0 | 29.04 | 57.56677 / 73.20321 |
| Urgent events | Expanding hybrid | 21 / 2 | 0 | 29.04 | 57.45526 / 73.03657 |

Keep expanding hybrid with welfare for the requested Small long-run experiment. It found a better scarcity plan at the same fuel as the other two search modes and had five and seven master improvements across these two inputs. Fixed anytime remains the conservative operational choice when realized urgent-event welfare matters. Static exact exhausted the scarcity menu in under a second without matching expanding search. Improving-only search skipped 80,888 recent repeats in 83,666 scarcity attempts, compared with 20,179 in 43,834 generator attempts for expanding search. The latter also evaluated master substitutions, so the two denominators describe different work. Expanding finished 4,004 of 4,011 admitted scarcity columns, but used about 22.54 MiB versus 6.84 MiB for improving-only. The historical five-minute Legacy case filled the pool and stopped improving at 15.65 seconds. Short-run evidence does not establish useful eight-hour convergence.

## Long-search repair evaluation

The [original eight-hour run](baselines/README.md) is the immutable reference. The [repair measurements](long-search-repair.csv) include the intermediate prototype, historical expanding and fixed controls, and the repaired planner. Each matched case uses welfare priority, the same generator seed and events, and a three-second finalization reserve. The historical controls use the exact executable that produced the original baseline. Elapsed times and measured working sets vary with execution conditions.

| Matched case | Budget (s) | Historical expanding | Fixed search | Repaired expanding |
|---|---:|---:|---:|---:|
| Small dynamic, realized Expanded | 35 | 73.39116 | 73.28580 | 73.28147 |
| Medium scarcity, realized Expanded | 18 | 66.23879 | 66.31946 | 66.29215 |
| Large dynamic, realized completed | 20 | 2,010 | 2,010 | 2,010 |
| Extreme standard, realized completed | 20 | 32 | 32 | 32 |

Small replay throughput rose from 3,120 to 5,052 evaluations per engine second. Recent full-plan repeats fell from 40.1% to 20.8% of generator iterations, while peak working set rose from 28.72 to 61.82 MiB. All three Small runs completed 30 missions and failed one. The repaired plan finished with lower timely service than the two controls, despite slightly lower unmet consumption. In Medium scarcity, the repair completed 73 missions versus 75 for historical expanding. It reduced unmet consumption from 1,483.98 to 1,473.03 and transportation cost from 3,636.24 to 3,544.28. Fixed had the highest realized Expanded cross-score and slightly higher timely service than the repair, while the repair had slightly higher essential coverage. These short runs do not establish a consistent welfare or cross-score benefit.

The Large runs reached candidate planning without entering long search. The Extreme runs returned validated partial plans and finished simulation, but stopped during initial scheduling. In the repaired Extreme run the initial profile recorded about 18.5 million expanded nodes and 13.33 seconds of routing within approximately 18 seconds of engine time. This is evidence of the initial routing bottleneck under the tested budget. It does not establish Extreme long-search scalability. The short-run matrix uses one seed per size and provides no whole-run uniqueness or optimality guarantee.

The separate 64 MiB pressure test admitted 19,673 itineraries and evicted 18,668. Its saved pool retained 1,005 itineraries spanning 30 spacecraft. The copied checkpoint continued to 22,917 admissions and 22,186 evictions, with 51,572 additional search replays and three further incumbent improvements. Peak working sets were 16.09 and 18.57 MiB. A copied version-1 checkpoint was explicitly rejected. This tests pool turnover and continuation at reduced memory. It does not directly compare quality with the 1,024 MiB controls.

The [incumbent traces](long-search-repair-curves.csv) preserve the evaluation counters used for matched-work inspection. At the last recorded improvement within the first 10,000 search replay evaluations, nominal Expanded was 74.28328 for historical expanding and 74.17042 for the repair. The corresponding nominal service values were 33.65% and 33.18%. The [convergence chart](long-search-repair-curves.svg) plots the nominal Legacy cross-score. The CSV separately records the Expanded cross-score and welfare outcomes.

The 245-second Small dynamic run used the standard 1,024 MiB budget and continued admitting columns beyond the original run's 220.79-second saturation point. It ended with 65,954 lifetime admissions, 55,625 evictions, and 10,329 active columns. Peak working set was 80.71 MiB. Its best incumbent was found at 152.22 seconds. Final nominal Expanded was 74.38870 versus 74.39235 at the archived run's nearest earlier sample at 235.79 seconds. The repaired run completed event simulation with 29 completions, one failure, 99.8461% essential coverage, zero critical ending shortage, 12.11935 unmet consumption, and realized Expanded 73.48622. The corresponding eight-hour realized Expanded was 73.49312. This comparison demonstrates sustained pool turnover and recovery from the repair's weaker early Small result. It provides no evidence that a longer repaired run will surpass the historical plan.

Repeated itinerary observations remained common in that run. The repair classified 6,682,467 of 6,750,718 observations as repeats using both active and retired keys. In the archived prefix through 235.79 seconds, the historical implementation classified 7,247,038 of 7,294,737 observations as repeats using active keys only. Rates were about 27,900 and 30,900 observations per engine second respectively. These observations include whole spacecraft itineraries within candidate plans. The bounded history does not provide a lifetime count of globally unique complete plans.

The final Release x64 build matched the historical expanding control at realized Expanded 66.79889 on the held-out 15-second Small scarcity case, seed `20271123`. Both completed seven missions, failed zero, and recorded 56.10 unmet consumption. The repair evaluated 98,043 candidates versus 53,593 and peaked at 51.43 MiB versus 23.82 MiB. Fixed scored 66.66022 with the same completion and unmet-consumption counts. The final Release build passed all self-tests and the pressure and resume checks. Resume increased cumulative search replays from 149,587 to 200,351 and accepted seven further improvements. A separate 1 MiB probe stopped with the memory limit reported at initial validation. That limit is below normal startup working set and serves to exercise stop reporting.

## Progressive scheduling and replay profiling

The [profiling data](progressive-scheduling.csv) records executable fingerprints, inputs, requested and measured time, route searches and expansions, measured validation time, nominal unassigned missions, and realized civilization outcomes. Compare rows within the same build, workload, and budget. Indexed denotes ordinary anytime planning with the indexed and pruned initial scheduler. Fixed adds the existing fixed long search. Progressive adds phase reservations and route reuse to fixed search. The original eight-hour directory and archive are independent of these outputs.

In the preliminary matched one-minute Large dynamic run, the fixed planner entered long search at 39.13 seconds and progressive at 18.88 seconds, increasing the available planning window from 17.87 to 38.12 seconds. The initial scheduler expanded 6,979,329 nodes in both runs. The alternate progressive constructions reused 16,112 route queries and made 30 new searches. The final plans matched across all 5,549 trace records. Both realized 2,479 completions, 15 failures, 6,607.49 unmet consumption, and Expanded 73.58814. The earlier search start is a performance gain on this input. The measured quality tied.

The preliminary 30-second Extreme standard run recorded 21.57–22.30 seconds in initial routing for the controls and less than 0.002 seconds in the measured reservation-check loop. Progressive stopped initial construction early and began long search at 22.44 seconds. Its 50 completions and 117,425.10 unmet consumption compare with 32 completions and 134,468.46 unmet units in both controls. Its realized Expanded value was lower, at 69.67381 versus 70.73267. The best progressive incumbent in this run was found during construction. Entering long search therefore does not establish that search improved it. Only a small fraction of the 50,000 obligations was assigned.

At short budgets, a different cutoff can yield more realized completions while changing the mix of external and aid missions. Nominal unassigned counts describe external obligations. Realized completions include aid. Validation time includes nominal replays and feasibility checks across several phases. An interrupted Dijkstra call contributes elapsed time but may have incomplete node telemetry.

The follow-up build includes the stock bound, targeted repair of interrupted prefixes, and graph sharing during replay. Its matched runs used the same welfare objective and 1,024 MiB process working-set limit.

| Scenario and budget | Indexed completed / unassigned | Fixed completed / unassigned | Progressive completed / unassigned | Progressive unmet consumption | Progressive realized Expanded |
|---|---:|---:|---:|---:|---:|
| Medium scarcity, 10 s | 74 / 445 | 73 / 446 | 73 / 446 | 1,483.40 | 66.31946 |
| Large dynamic, 18 s | 2,010 / 2,976 | 2,010 / 2,976 | 2,016 / 2,971 | 10,481.44 | 74.12409 |
| Extreme standard, 25 s | 32 / 49,968 | 32 / 49,968 | 74 / 49,926 | 117,428.10 | 69.70556 |

The Medium initial expansion count fell from 33,889 to 24,303. Large fell from 6,979,329 to 5,919,550. Extreme initial routing still took 11.62 of 23.07 engine seconds. The early handoff reduced the number of initial queries, so Extreme's lower expansion total combines pruning with a shorter initial phase. Progressive entered Extreme search at 18.32 seconds and peaked at 687.57 MiB. Both controls stopped during initial scheduling. Progressive left 20,000 critical ending shortage and 49,926 external missions unassigned, so this run remains a partial service result. The fixed and indexed realized Expanded score was 70.73267.

Small expanding-hybrid checkpoint smoke testing used two six-second invocations in separate directories. The copied checkpoint advanced from 13,987 to 28,047 cumulative search replays and from nine to eleven improvements. The master cursor advanced from 1,279 to 2,279. The latest Release x64 source passed three successive full self-test invocations.

The follow-up one-minute Large progressive run entered search at 18.26 seconds and accepted an incumbent at 56.16 seconds. It finished with 2,479 completions, 15 failures, 2,983 nominal external obligations unassigned, and 97.16 MiB peak working set. Relative to the preliminary matched one-minute result, it reduced realized unmet consumption by 9 units, with a 0.00405-point decrease in realized Expanded. The separate builds and single seed limit the comparison.

The five-minute Medium scarcity run started search at 0.074 seconds and found its last improvement at 8.82 seconds. The one- and five-minute entries in the [convergence traces](progressive-scheduling-curves.csv) show identical nominal Expanded scores of 66.32460. The run finished with 162,663 feasible search replays, 49,339 repeated proposals skipped, and 112.11 seconds in nominal replay and validation. Peak working set was 37.67 MiB. Event simulation completed with 73 completions, zero failures, and 1,483.40 unmet consumption. Additional runtime produced no measured quality gain on this seed and configuration. The recorded plateau is evidence of diminishing returns over this window. Milestones from 15 minutes through eight hours remain unmeasured for the progressive mode.

The final instrumentation isolated the remaining pre-search bottleneck in the 20-second Large case. Aid coordination used 9.77 seconds, compared with 0.094 seconds in alternate scheduler calls and 0.038 seconds in targeted local repair. Those scheduler calls made 33 new route searches and reused 12,811 results. The 25-second Extreme case remained dominated by initial routing and reached the candidate-phase deadline before aid coordination. The five-minute Medium measurements identify a different cost center, repeated nominal replay. These results support progressive scheduling as an opt-in configuration for Large, with Medium and Extreme retained as measured experimental configurations.

## Coordinated search and stagnation

The Medium five-minute fixed trace ended with nine search improvements. Six came from multistart, three from infrastructure, and none from 70,668 destroy-rebuild trials. Its 162,663 feasible search replays exclude the 49,339 full-plan repeats skipped by the recent history. Feasible replay counts can still include a plan revisited after eviction. The expanding implementation typically edits booked legs in its ordinary destroy-rebuild slot and periodically restarts from the incumbent. These observations point to limited exploration of coordinated alternatives. They provide no global optimality bound.

Welfare selection ranks critical consumption, population coverage and critical ending stock before urgent and external service, with the weighted score used last. This can favor a candidate with fewer completions or a different weighted cross-score. The matched runs retain the same selection policy and scoring inputs. The [eight-hour baseline](baselines/README.md) is an additional historical reference with a different elapsed budget.

The [measured results](coordinated-search.csv) distinguish operator trials, local feasible changes, accepted global improvements, and master improvements. Rebuild work includes constrained route searches and inventory subset validation. Nominal replay validates surviving candidates and is measured separately. The coordinated mode does not replace the default planner.

| Matched workload | Progressive fixed Expanded / completed | Repaired expanding Expanded / completed | Coordinated Expanded / completed |
|---|---:|---:|---:|
| Small dynamic, seed 20261217, 30 s | 73.28580 / 30 | 73.28147 / 30 | 73.30579 / 30 |
| Small production cut, seed 20271129, 15 s | 75.02335 / 24 | 75.11593 / 25 | 75.19303 / 24 |
| Medium scarcity, seed 20271117, 60 s | 66.32460 / 73 | 66.27002 / 76 | 66.38196 / 70 |
| Large dynamic, seed 20271119, 25 s | 74.12409 / 2,016 | 74.46595 / 2,004 | 74.45931 / 2,002 |
| Extreme standard, seed 20271121, 25 s | 69.70280 / 72 | 69.70308 / 72 | 69.70280 / 72 |

The coordinated Medium run finished with 98.7891% realized essential coverage, versus 98.7745% for fixed and 98.7740% for expanding. Unmet consumption was 1,476.54, between fixed at 1,483.40 and expanding at 1,471.66. The last improvement occurred at 54.48 seconds. The repair operator took 35.05 seconds and recorded 747 local moves and two global improvements. Nominal replay and validation took 13.68 seconds versus 21.39 for fixed and 29.34 for expanding. These timings show a shift in computational work toward affected-subproblem repair. Different candidate counts and types prevent attributing the difference to lower per-replay cost.

The same-seed Small coordinated run improved realized Expanded over both short controls, with higher unmet consumption than fixed. The eight-hour historical run realized Expanded 73.49312 and fuel of 1,321.27, compared with 73.30579 and 1,378.82 here. The budgets differ, and the short result does not supersede the archived plan.

Large fixed retained the highest completion count and the lowest unmet consumption of the three modes. The coordinated and fixed Extreme outcomes matched on assignment count, realized Expanded, and unmet consumption. Each assigned 72 of 50,000 external obligations. Initial routing still took 11.31 seconds of the 25-second coordinated budget and long search began at 18.34 seconds. The preliminary repair-side stock and physical checks do not change the Extreme initial router. These runs provide no basis for replacing progressive fixed on Large or Extreme.

The [five-minute Medium trace](coordinated-search-curves.csv) recorded its last welfare improvement at 296.68 seconds. Compared with the earlier five-minute fixed run on the same seed and policy, essential coverage increased from 98.7745% to 98.8361% and total unmet consumption fell from 1,483.40 to 1,435.08. Completed missions fell from 73 to 67, timely external service fell from 6.72% to 5.47%, and critical ending shortage increased from zero to 9.26. Expanded fell from 66.32460 to 66.28989. Validation fell from 112.11 to 64.82 seconds, while coordinated repair itself took 200.17 seconds. Of 113 accepted search improvements, 85 came from the master and three directly from coordinated repair. Attribution of master improvements to individual generators was not measured. Peak memory was 49.47 MiB. The five-minute expanding-only control and 15- and 30-minute coordinated runs remain pending.

The copied Small checkpoint advanced from 12,251 to 14,279 coordinated proposals and from 12 to 13 incumbent improvements. Release x64 and the complete self-test suite passed, including assignment equivalence for the repaired route precheck on the dependent three-leg fixture. The archived eight-hour results and checkpoints retain their recorded SHA-256 hashes.

## Final objective and search correction

The professor's specification asks the optimizer to improve survival, resource security, development and mission success while controlling operating and computational costs. It leaves the exact weights to the project and gives a possible competition formula. Protected welfare places critical ending shortage ahead of essential coverage when critical unmet consumption is equal. The archived Medium trade-off would fail that comparison because both plans had zero critical unmet consumption and the ending shortage increased from zero to 9.26. The historical policy remains selectable. Legacy and Expanded cross-scores retain their existing definitions.

The [final results](final-optimization.csv) and [incumbent traces](final-optimization-curves.csv) separate an objective-policy comparison from a search-strategy comparison under a common protected objective. The recorded whole-plan repeat counts are bounded-history observations. The number of evaluated candidates is not a proof of lifetime uniqueness. Realized results are scored after event simulation. Nominal selection does not use future event outcomes.

The replay hot path now reuses the computed active objective metrics within the same candidate evaluation. Progressive aid coordination publishes its existing static replay only after checking full delivery, rerouting and, where required, arrival times. This saves one replay for accepted aid proposals. It does not remove the initial aid-generation pass that dominated the earlier Large profile. The corrected coordinated strategy removes its forced stagnation repair quota, retaining exploration and measured operator-cost feedback. No new router or external dependency was added.

In the matched policy preflights, protected welfare tied historical welfare on the Small dynamic and Large dynamic realized outcomes. Medium scarcity at 15 seconds improved from 72 to 73 completions and from 1,481.40 to 1,480.58 unmet units, with zero critical ending shortage for both. Extreme standard at 20 seconds completed 61 versus 45 missions, with 117,425.10 unmet units and a 20,000 critical ending shortage in both. The latter is a partial-service result and timing affects the available construction prefix.

In the final-build 30-second Medium comparison under protected welfare, fixed, expanding and coordinated completed 73, 74 and 72 missions respectively. Their unmet consumption was 1,483.40, 1,473.74 and 1,468.85. All kept critical ending shortage at zero. The held-out 12-second Small production-cut comparison produced realized Expanded 75.38706 for expanding and 75.10909 for coordinated, with 23 and 24 completions respectively. Both had zero unmet consumption. On the final Release build, a copied protected-welfare expanding checkpoint advanced from 33,722 to 53,901 search replays and from 30 to 40 incumbent improvements. These bounded tests do not establish a general winner.

The five-minute corrected Medium scarcity run kept realized critical ending shortage at zero, completed 73 missions with zero failures, and left 446 original external obligations unassigned. It recorded 1,468.49 unmet units, 98.7862% essential coverage and Expanded 66.31047. The best protected incumbent arrived at 215.58 seconds. Relative to the five-minute historical coordinated run, repair time fell from 200.17 to 71.72 seconds while validation rose from 64.82 to 139.96 seconds. Both the policy and the operator selection changed between builds, so this comparison does not isolate either effect. The corrected plan gave up some essential coverage and increased total unmet consumption compared with historical coordinated, while restoring zero critical ending shortage and six additional completions. The final peak working set was 47.30 MiB.

The final-build Small preflight used the original seed, scenario, expanding strategy, and historical welfare for five minutes. It completed 29 missions, failed one, and retained zero critical ending shortage, matching those eight-hour outcomes. The realized Expanded score was 73.48622 versus the original 73.49312, with equal fuel and best incumbent discovery at 177.69 seconds. The budgets differ. The 15- and 30-minute matched matrices and multi-hour validation remain pending.

Use the delivery matrix for Medium, Large and Extreme recommendations. The 60 s Extreme plan is a partial schedule and should be presented with its unassigned count. Search-space reduction remains a matched-work statistic. Overall evaluation coefficients are experimental. The broad dynamic core handles changes to all four required entity classes. The three unsupported event examples listed in the root requirements check remain limitations, as do survival measurement and process-wide search-state accounting.

[Matched outcomes](final-preflight-comparison.csv) · [Progress](final-preflight-progress.csv) · [Convergence](final-preflight-convergence.svg)
