# Indexed chain reconstruction

The experimental implementation indexes every spacecraft prefix by its location, remaining fuel and availability time. Omitted missions query that index. The reconstructor can append to an idle or available spacecraft, insert before a booked successor, replace one conflicting successor, or pair two omitted cargo missions to reach the retained suffix. It reconstructs every affected downstream leg. It tests the original downstream route and up to three constrained routing alternatives. The first workable route and departure are chosen for each leg.

One ledger represents the seed's global stock reservations. Each trial copies only the accounts affected by the changed suffix and proposed missions. Removing the suffix before rebooking it releases its stock reservations. Unchanged spacecraft assignments retain their bookings. The complete simulator must validate each proposal before it can replace the incumbent under the existing objective.

The prefix and mission indexes require linear storage in ships, bookings and missions. Index construction uses ordered-map operations and priority sorting. A trial costs the affected account timeline copies, the existing bounded constrained routing calls, and feasibility checks for the reconstructed suffix. Materializing a candidate and replaying it globally adds incumbent-sized work. The bridge lookup is indexed by both endpoints. The sweep considers each focus and position in deterministic order, with bounded trials and a cooperative phase deadline. It does not expand an itinerary pool to generate these moves.

This is a single initialization pass from a fixed validated seed. It can use up to one fifth of the remaining planning allowance, with at most eight trials per retained manifest and a ceiling of 4,096. With a checkpoint, ordinary search resumes from the saved incumbent and its existing search state. In-flight reconstruction trials are discarded and are not revisited on resume. Empty repositioning and simultaneous multi-spacecraft exchange remain outside this experiment. Full-plan replay remains necessary for final validation, and the existing search phase still incurs its historical duplicate work.

The test fixture with one ship has three feasible obligations. The seed schedules one. The reconstruction inserts the other two ahead of it, using the first delivery to supply the second. All three complete under simulation. Three is an exact cardinality bound because there are only three obligations.

Run the matched Windows matrix from the repository root:

```powershell
& .\ChronosNexus\Compare-ChainReconstruction.ps1 -Executable .\x64\chain-redesign\ChronosNexus.exe -OutputDirectory .\x64\chain-redesign-repeat
```

The baseline switch settings and the reconstruction settings differ only by `-ReconstructChains`. The immutable historical executable and its source package are retained separately, with hashes recorded before the build. Each comparison has a fresh output directory with final results, logs, checkpoints where available, and progress traces.

## Results

| Scenario | Budget (s) | Original completions, control / reconstruction | Realized Expanded, control / reconstruction |
|---|---:|---:|---:|
| Small dynamic | 16 | 24 / 24 | 73.28146 / 73.39426 |
| Small production cut | 12 | 18 / 18 | 74.40 / 74.39 |
| Medium scarcity | 18 | 54 / 52 | 66.35336 / 66.31661 |
| Medium production cut | 15 | 209 / 210 | 74.32 / 74.26 |
| Large dynamic | 26 | 2,004 / 2,004 | 73.58814 / 73.58744 |
| Extreme standard | 26 | 110 / 110 | 69.74904 / 69.74901 |

The paired runs use the same Windows Release x64 executable with matching seed, objective, scenario and time allowance. The [full results](chain-reconstruction.csv) include resource delivery, operating costs, time to first useful plan, memory, replay counts, time to best, and realized replanning. Reconstruction accepted at least one nominal improvement on every case. Early improvements changed the seed for later search, so the timing-sensitive outcome of the full run cannot be attributed solely to individual chain moves.

Critical consumption and ending shortage were unchanged within each pair. Both Extreme runs retained a 20,000-unit critical ending shortage and served 0.22% of original missions. Large used 105.94 MiB with reconstruction versus 95.31 MiB in the control. The new pass therefore demonstrates feasible nonterminal changes but no consistent end-to-end quality improvement. The existing optimizer remains the default. These short local controls are distinct from the archived 30-minute thresholds.

The 60-second Small dynamic confirmation reproduced the score gain. Expanded reached 73.39473 versus 73.28265, and experimental overall reached 0.619847 versus 0.618638. Both completed the same number of original obligations, 24, and the reconstruction result remained below the historical 30-minute Expanded threshold of 73.40146. The 30-minute local baselines and confirmation runs were not performed. The copied Small reconstruction checkpoint completed event simulation after an eight-second continuation and reached 85,724 cumulative search replays. Windows Release x64 and all self-tests passed. The packaged source requires a fresh Linux preflight.
