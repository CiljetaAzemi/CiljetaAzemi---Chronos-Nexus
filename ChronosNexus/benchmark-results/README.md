# Experimental evaluation

## Submission acceptance

The [acceptance table](acceptance.csv) combines the realized outcome and energy records from the [original machine-readable run summary](summary.json). Each frozen-source Linux run used a single seeded scenario and a 1,024 MiB memory guard. Seeds were 20261217 (Small dynamic), 20271117 (Medium scarcity), 20271119 (Large dynamic), and 20271121 (Extreme standard). Wall budgets were 7, 12, 30, and 60 seconds. Finalization reserves were 2, 3, 7, and 20 seconds. The runs exited successfully, published validated nonempty checkpoints, and completed event simulation. The [source fingerprint](source-sha256.txt) identifies the archived Kaggle build input. The [self-test log](self-tests.log) records its regression results.

| Dataset | Realized Expanded | Original completed | Wall seconds | Peak RSS (MiB) |
|---|---:|---:|---:|---:|
| Small | 78.40852 | 30/50 | 5.07 | 29.7 |
| Medium | 70.76180 | 57/500 | 9.06 | 36.2 |
| Large | 77.21339 | 2,046/5,000 | 23.39 | 99.6 |
| Extreme | 74.44750 | 3,682/50,000 | 41.39 | 801.2 |

The [checkpoint replay table](checkpoint-replay-outcomes.csv) preserves the matched Windows realized outcome records. Time-budget runs can return different incumbents on different hardware. Compare equivalent fixed work or replay the same checkpoint when testing decision equivalence.

## Comparative evidence

| Table | Experimental design and interpretation |
|---|---|
| [Algorithm comparison](algorithm-comparison.csv) | Medium scarcity and dynamic-event cases from the matched 5-second security-priority study. The recorded Expanded column can use different weight profiles. Use raw outcomes to compare those profiles. |
| [Routing ablation](routing-ablation.csv) | Complete 48-run Small/Medium component matrix, including controls, fixed-work cases, timed cases and unfavorable effects. The timed path-cache rows can be matched to controls by size, seed, and scenario. |
| [Exact routing prechecks](route-reduction-study.csv) | Historical indexed/pruned study with matching input configurations. The [pruning table](../../README.md#exact-routing-prechecks) compares indexed and pruned runs with matched inputs and identical assignment hashes. Percentages are relative to the indexed control. |
| [Dynamic replanning](dynamic-replanning.csv) | Matched Medium conditional and unconditional recomputation with closures on selected scheduled edges. Times are seconds in the CSV. The [replanning table](../../README.md#dynamic-replanning-under-route-closures) reports times in milliseconds. |
| [Long-run milestones](long-run-milestones.csv) | Historical eight-hour Small dynamic run using expanding-hybrid and welfare priority. The plot uses actual sample timestamps and forecast Expanded scores. The separate realized Expanded value was 73.49312. |
| [Six-hour outcomes](six-hour-outcomes.csv) and [milestones](six-hour-milestones.csv) | Original four-size Linux search records plus separate Extreme incumbent replay. Outcome rows give search measurements and realized metrics. The Extreme row flags its separate replay. |

The submission runs are short acceptance tests. Historical comparisons used different executables and sometimes different policies. The data support scoped conclusions about service, resource security, runtime and search work. They do not establish the best achievable solution or hard budget guarantees on arbitrary inputs. Full original outputs and the previous submission are preserved in the local archival backup.

## Reproduction

Use the [main report](../../README.md#reproducing-the-experiments) to build and execute the acceptance matrix. Copy the exact commands from the run summary when diagnosing an individual case. Use a fresh output path and compare the same scenario, seed, score definition, budget and hardware. The historical closure pair can be repeated with the Windows benchmark runner using modes `stress,stress-all-routes`, size Medium and seed 20261118. Historical figures describe their original executable and are not assertions of identical runtime on a later build.


## Supplementary comparisons

![Original mission completion percentage](figures/completion.svg)

The [chain reconstruction ablation](chain-reconstruction.csv) preserves every recorded row, including unequal-budget follow-up runs. Pair the same seed, scenario, requested budget, fixed strategy, and binary hash when comparing the operator toggle.


### Historical eight-hour Small experiment

The archived Small dynamic run used expanding-hybrid search with welfare priority. Most of its forecast Expanded improvement occurred in the first minute. Its final realized Expanded score was 73.49312. The figure shows forecast scores at recorded timestamps. [Eight-hour milestone data](long-run-milestones.csv)

![Historical eight-hour Small convergence in forecast Expanded score](figures/convergence.svg)

## Windows build commands and JSON inspection

Run the following from the repository root in Developer PowerShell. This builds to an explicit output directory, runs the regression suite, executes the bundled scenario, and prints its realized outcomes.

```powershell
msbuild .\ChronosNexus\ChronosNexus\ChronosNexus.vcxproj /m /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$PWD/build-submission/"
& .\build-submission\ChronosNexus.exe --self-test
& .\build-submission\ChronosNexus.exe --scenario-file ChronosNexus/ChronosNexus/examples/scenario.json --output result.json
$result = Get-Content result.json -Raw | ConvertFrom-Json
$result.simulation | Select-Object scheduled, completed, failed, delivered_amount | Format-List
```

Open the JSON and inspect `planned.assignments`, `planned.infrastructure`, and `planned.forecast` for the proposed decisions. The `simulation` object contains mission outcomes, stock and depletion accounting, and replanning records. Try the separate shortage and route disruption fixtures to observe recovery. [Example scenarios](../ChronosNexus/examples/)
