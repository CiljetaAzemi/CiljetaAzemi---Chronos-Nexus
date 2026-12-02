# Chain reconstruction continuation

The original chain reconstruction remains available in the preserved Windows build. This iteration adds bounded backtracking across route and departure decisions. For each trial the search snapshots only the affected inventory accounts. When a dependent booking fails, it rolls back the most recent reservation and tries the next route or departure. A successful trial retains a shared ledger for both ships in a coupled exchange. The displaced successor or its entire dependent suffix can transfer to another compatible ship at the end of that ship's current chain. Global simulation and the existing objective still govern incumbent replacement.

The exact fixtures exercise dependent stock delivery, a two-ship exchange with restricted carrier reliability, a full dependent suffix transfer, and a downstream fuel constraint that requires abandoning the first route. All moves use ordinary loaded missions. Empty positioning would require its own flight representation, checkpoint serialization, departure and arrival actions, and event recovery. It is outside this implementation.

For workloads of at least 5,000 missions the experimental mode also attempts a seed using direct routes. It can use up to 10% of the planning budget after the empty incumbent has been validated. This uses at most one hop per booking and retains all normal fuel, timing, capacity and inventory checks. The normal indexed scheduler still runs. The faster seed competes through full replay, so the direct-route restriction does not become a feasibility claim.

The reconstruction skips suffixes longer than 64 legs. Each route/departure trial starts with a budget of four recursive prefixes per leg plus eight. Candidate search is therefore incomplete. Construction and reconstruction obey the existing cooperative clock. Candidate checks copy affected accounts only, and only the completed move reaches global replay. Once ordinary long search starts, its existing redundancy remains.

## Extreme diagnostic

The standard 50,000-mission seed 20271121 generated 41,500 spacecraft. An isolated scan ruled out 2,223 missions because the cargo exceeded every usable outgoing edge at the origin or every usable incoming edge at the destination. This gives an optimistic upper bound of 47,777 before checking complete paths, stock, ship state, contention or deadlines. Another 8,647 missions had no initially co-located spacecraft, and 30,303 had at least one local carrier passing the carrier-only precheck. These counts overlap with the route-capacity check. A mission with no initially local ship can still become feasible later.

The diagnostic scans routes and indexes ships by location. It provides no basis for treating the gap between 110 completed missions and 50,000 obligations as primarily physical infeasibility. Previous matched runs documented substantial routing time and budget-limited initial construction. Neither the endpoint scan nor a single fixed-budget run isolates opportunity costs between routing, inventory competition and preventive aid. In the 26-second v3 comparison, the full-route constructor used about 12.6 seconds in routing and the candidate-planning deadline arrived before aid coordination. The direct seed was validated at 1.30 seconds with 3,645 original assignments. Final original completions increased from 154 to 3,640, while critical ending shortage remained 20,000. At day 30, each unaided generated colony's initial 30 food units and net consumption of 0.5 units per day imply 15 stock against a target of 35. The 20,000 aggregate is consistent with 1,000 such colonies.

## Validation

| Scenario | Budget (s) | Original completions, control / v4 | Realized Expanded, control / v4 |
|---|---:|---:|---:|
| Small dynamic | 16 | 24 / 24 | 73.28146 / 73.39354 |
| Small production cut | 12 | 19 / 18 | 75.11494 / 74.37581 |
| Medium scarcity | 18 | 54 / 52 | 66.35336 / 66.31668 |
| Medium production cut | 15 | 209 / 210 | 74.32059 / 74.25590 |
| Large dynamic | 26 | 2,004 / 2,004 | 73.58814 / 73.58730 |
| Extreme standard | 26 | 156 / 3,640 | 69.80440 / 70.66591 |

The v3 follow-ups returned 3,640 rather than 361 original completions in the 60-second Extreme standard comparison and 3,531 rather than 242 in the 30-second held-out Extreme dynamic comparison. V4 extends the coupled transfer and retains the same direct seed. The separate 34-second early-aid pilot used 1.77 seconds and did not change realized outcomes. Its source and results are archived separately. V4 retains the direct seed and coupled suffix implementation.

These comparisons support the construction approach for the tested Extreme budgets. They do not support enabling it across the board. Extreme v4 used 72,612.25 fuel versus 8,357.65 in the control, and peak memory was 710.10 MiB versus 709.63 MiB. Both retained a critical ending shortage of 20,000. Small and Medium critical unmet consumption and ending shortage remained zero. The [measurements](chain-continuation.csv) include operating costs, risk, waste, initial incumbent timing, replay counts and replanning. Figures use matched Windows Release x64 binaries within each experiment version. The archived 30-minute Small and Medium targets were not remeasured locally.

All Release x64 self-tests passed. A copied v4 Small checkpoint resumed and finished simulation with 24 completed original missions and 85,561 cumulative search replays. Experimental checkpoint identities are versioned. Resume with the executable that wrote the checkpoint. The final Linux source package matches the tested C++ source files and still requires a native preflight.

## Progressive extension of a validated seed

V6 extends the Extreme direct-route seed in place. It imports the seed bookings into an inventory ledger, reconstructs each spacecraft's final location, available time and remaining fuel, and schedules only obligations absent from the seed. New bookings still use constrained inventory reservations and full-schedule nominal replay. The seed remains an independently validated fallback if extension runs out of time or fails to improve the objective. Prefix validation is spaced by added assignments to bound repeated replay. This avoids routing already booked missions during construction, while retaining the existing route search and feasibility checks for additions.

Below 5,000 original missions, a reconstructed candidate is screened before replay if it drops an original booking from the incumbent. This is a restriction on the reconstruction operator. The ordinary long search can still choose a different mix of missions under the original objective. No realized completion guarantee follows from nominal preservation because disruptions can change execution.

## V7 chain insertion and aid routing

The reconstruction operator can move a booking or suffix ahead of a receiving spacecraft's retained bookings when the endpoints connect. It removes the affected inventory reservations on both chains, backtracks through route and departure alternatives, and rebuilds both tails before submitting a candidate for nominal simulation. The unaffected prefixes keep their original reservations. The four-mission regression establishes a feasible plan that achieves the counting upper bound of four. It requires moving a two-leg chain ahead of the receiving ship's already booked mission to free the only qualified ship for the omitted mission. This remains a bounded search over two chains and connected endpoints.

Preventive aid indexes possible donor locations by resource. A newly reachable location is added to the index when a delivery creates a new spacecraft opportunity. For indexed reverse routing, a receiver's search is restricted by the available time before its fixed delivery deadline multiplied by the fastest enabled spacecraft's speed. Edge-time lower bounds are rounded conservatively and the bound ignores fuel, inventory and spacecraft contention. The routing cutoff can therefore rule out locations beyond the radius while preserving subsequent feasibility checks for locations inside it.

For an aid forecast over \(A\) accounts and \(K\) receiver accounts, the initial donor index costs \(O(A)\) time and space when the number of modeled resource types is fixed. A receiver scans geographically eligible accounts carrying the same resource instead of scanning all relevant accounts. The worst case remains \(O(KA)\) before route searches and reservation checks when nearly every account is a candidate. A reverse Dijkstra search visits the nodes and edges within the optimistic radius, with the original full-graph worst case when the radius covers the graph.

The specification describes the constraints on spacecraft travel and does not explicitly forbid empty travel. This version still models each simulated flight through a mission and cargo manifest. A first-class empty leg remains unimplemented. Its location, flight time, fuel, cost, risk, recovery behavior and checkpoint representation must be modeled together to preserve the physical constraints. The ordinary long-search duplicate policy and adaptive operator selection remain as in V6.

### Reproducibility

The Windows Release x64 V7 executable passed the full self-test suite. The standard paired matrix is reproduced with the following PowerShell command from the repository root. Use a fresh output directory and the same executable for resume.

```powershell
./ChronosNexus/Compare-ChainReconstruction.ps1 -Executable ./x64/chain-v7/ChronosNexus.exe -OutputDirectory ./x64/chain-v7-reproduction
```

The [V7 measurements](chain-v7.csv) include the executable hash for each run. The matrix's baseline uses the same binary with chain reconstruction disabled. Both sides include the aid-routing change. The previously preserved V6 executable provides a separate cross-version control. Wall-clock budgets hold configuration constant but do not hold candidate count constant. Peak memory is Windows working set. Reported realized metrics come from completed event simulations of validated plans, many of which stopped planning at the time limit.

The first Small dynamic chain run stopped with a Windows checkpoint publication error. A copy of its last published checkpoint resumed successfully, completed simulation and recorded 24 original completions. The failed run and original checkpoint remain intact. The V7 Linux package matches the Windows-tested source files. Native Linux was unavailable and the [Linux preflight](../kaggle/KAGGLE.md#standalone-verification) remains pending.

On the 26-second Extreme standard case, V7 completed 3,649 original missions with 665.5 MiB peak working set. The archived V6 completed 3,699, while the earlier direct-seed V4 completed 3,640. Realized Expanded increased from 70.74573 in V6 to 71.76024 in V7, but total unmet consumption increased from 116,056.40 to 132,930.36 and the selected infrastructure portfolio differed. Critical ending shortage stayed at 20,000 and critical unmet consumption stayed at zero. The short V7 runs entered neither aid coordination nor ordinary candidate replay after construction. This identifies budget allocation as an observed barrier to testing aid feasibility on those plans. It leaves the feasible amount of aid unestablished.

At a 60-second budget, Extreme standard produced a validated partial plan that completed 3,655 original missions in separate checkpoint replay. The planning process took 61.56 seconds and the replay engine took 5.90 additional seconds. The plan retained the 20,000-unit critical ending shortage. In the 30-second held-out Extreme dynamic run, separate checkpoint replay completed 3,549 original missions, compared with 3,616 in the archived V6 run. Neither result establishes a joint feasibility bound for omitted missions or aid.

Large dynamic retained 2,004 original completions. Both 40-second runs finished with the same reported realized outcomes. Aid coordination ran for 14.41 seconds in V6 and 23.60 seconds in V7 before the construction cutoff, following initial construction of 14.75 and 5.72 seconds, respectively. These censored durations cannot establish an aid speedup. The archived 26-second V6 run had substantially lower shortages than either interrupted comparison. Medium production cut lost two original completions in the V7 matrix despite keeping critical shortages at zero. Small production cut preserved 18 completions, with one unmet unit versus four in the same-binary control and a lower Expanded score. The mixed outcomes support keeping the archived controls available.

The [allocator diagnostic](chain-v7-aid.csv) compares the same implementation path in the V6 and V7 binaries. On Medium scarcity, seed 20271117, both produced identical decision traces, 73 total completions, and 387 units of planned aid. Reverse expansions fell from 16,240 to 10,942 (32.6%). Forward weighted expansions held at 52,528 across 69 queries. Coordination time fell from 0.091 to 0.079 seconds in this single sample. Both non-progressive Large diagnostics hit the 45-second watchdog during initial scheduling, before aid began.

## Integrated budget and replay follow-up

### Donor forecast reuse

The aid allocator memoizes projected surplus per location and resource within a single forecast batch. An accepted delivery invalidates both affected accounts immediately. Later dynamic events begin fresh batches. This preserves supplier ranking and consumes at most one cache entry per considered donor account. For \(K\) receivers and \(A\) eligible accounts, ranking still scans up to \(KA\) pairs. Inventory projections are performed at most once per donor account plus once after each subsequent invalidation and lookup. Graph searches and full incumbent validation are unchanged.

In the fixed-work Medium scarcity diagnostic, the new build and the archived integrated build produced identical plan, aid and civilization trace hashes. One sample per build does not establish a runtime speedup. Raw diagnostics and executable are under `x64/cache-aid-validation/`.

The [timed comparisons](aid-forecast-reuse.csv) gave mixed outcomes. Large dynamic completed 2,024 original missions instead of 2,010, reduced critical ending shortage from 20 units to rounding noise, and used less fuel. Total unmet consumption rose from 8,293.39 to 11,988.03. Extreme standard completed 3,667 original missions instead of 3,696 and increased critical ending shortage from 19,680 to 19,780. It used less fuel and recorded three fewer units of unmet consumption. Both plans passed validation and event simulation. The timed runs do not establish a quality or runtime advantage for replacing the archived integrated build.

For finite-budget progressive runs with the coordinated allocator and at least 5,000 obligations, initial scheduling has a 30% share of the remaining planning budget. Aid runs against the best validated schedule before the general candidate portfolio. It inherits the cumulative 82% construction cutoff and stops starting donor probes early enough to reserve 15% to 45% of the available aid window for replay, based on observed validation time. An individual probe can still cross the soft cutoff. An interrupted or invalid candidate cannot replace the incumbent. The remaining planning time is available to search, and the existing final-work reserve remains available to simulation and output. Aid retains its existing critical-resource ordering and objective comparison.

Ordinary long search now uses the bounded exact history previously used by progressive and expanding search. The history compares complete candidate keys before replay, including booking order, route IDs, routing weights, manifests, and selected construction and start times. The incumbent already validated on entry is inserted into that same history. Route weights and booking order are retained because they can affect event handling. This history is persisted in checkpoints. Eviction allows old candidates to be evaluated again. Itinerary observations and full-plan replay skips remain distinct. The existing reconstruction and operator reward rules are unchanged.

Windows checkpoint publication retries transient sharing, lock, and access-denied errors for up to 155 ms of backoff. It reports the Windows error if retry fails. Atomic replacement still occurs only after writing and closing the temporary file. Linux retains its existing same-directory rename. The prior V7 publication error lacked a Windows error code, so its precise cause cannot be established retrospectively.

To reproduce a 60-second Extreme standard run from the repository root, use a fresh output directory.

```powershell
./ChronosNexus/Run-LongSearch.ps1 -Executable ./x64/integrated-final/ChronosNexus.exe -OutputDirectory ./x64/integrated-reproduction/extreme-standard -Size extreme -Scenario standard -Seed 20271121 -Seconds 60 -Strategy fixed -Welfare -Progressive -ProtectedWelfare -ReconstructChains
```

The integrated matrix uses the following arguments with `Run-LongSearch.ps1`. All use `-Welfare`. Medium through Extreme also use `-Progressive -ProtectedWelfare`. Only Extreme adds `-ReconstructChains`. The matched controls use the same flags and the preserved V7 executable. The archived controls retain the options recorded in their configuration files.

| Size | Scenario | Seed | Seconds | Strategy |
|---|---|---:|---:|---|
| Small | dynamic | 20261217 | 16 | expanding-hybrid |
| Small | production-cut | 20271129 | 12 | expanding-hybrid |
| Medium | scarcity | 20271117 | 18 | coordinated |
| Medium | production-cut | 20271129 | 15 | coordinated |
| Large | dynamic | 20271119 | 40 | fixed |
| Large | production-cut | 20271129 | 26 | fixed |
| Extreme | standard | 20271121 | 60 | fixed |
| Extreme | dynamic | 20271129 | 30 | fixed |

The [measurements](integrated-budget-validation.csv) record the executable hash, budget, scenario, seed, realized outcomes, planning completion, and replay status per run. Search timing excludes any separate checkpoint simulation invoked by the runner. Realized metrics from separate simulation are marked in the CSV. The short-run comparisons do not establish a long-run convergence gain.

The integrated build reached aid coordination in both Extreme scenarios. On the 60-second standard case it spent 25.46 seconds in aid coordination and finished with 19,680 critical ending shortage, compared with 20,000 in the earlier V7 run. The 30-second held-out dynamic case finished with 19,823. These validated deliveries establish that part of the deficit is feasible to reduce. They leave the remaining shortage unresolved. The standard run used 78,901.26 fuel and incurred 132,900.36 unmet consumption, compared with 73,379.77 fuel and 116,053.40 unmet consumption in the prior V7 60-second result. The two Extreme runs peaked below 773 MiB.

The integrated Large dynamic run completed 2,010 original missions with a critical ending shortage of 20. A fresh matched V7 control completed 2,004 with the same critical ending shortage. Expanded increased from 73.58814 to 74.37013, while unmet consumption increased from 6,607.49 to 8,293.39 and fuel from 129,173.97 to 129,722.85. Earlier 40-second controls had ended with a 2,000-unit critical shortage and 10,498.82 unmet consumption. The variability is material to interpreting wall-clock comparisons. The Large production-cut case left only floating-point noise in critical ending shortage, with fewer original completions and more unmet consumption than archived V6.

The Windows Release x64 build passed all self-tests, including cutoffs before a donor probe and after successful aid generation. A Windows file handle that denied deletion blocked atomic publication. Releasing it after 20 ms allowed the retry to publish successfully. Holding it for one second exhausted retries, preserved the previous checkpoint byte for byte, and reported access denied. A separate copied-checkpoint resume preserved 18 Small production-cut original completions and advanced nominal search replays from 32,436 to 53,580. The original eight-hour run and archive matched all nine recorded checksums. The new Kaggle package was checked against the Windows build sources. Native Linux execution remains pending.
