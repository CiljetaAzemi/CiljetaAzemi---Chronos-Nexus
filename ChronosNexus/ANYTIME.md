# Computational budgets and anytime planning

## Initial scheduling experiment

For budgeted Phase 3 benchmarks, `--profile-initial` measures the original hash-based route search and `--indexed-initial` uses a reusable route workspace for the external-only scheduler. All objective policies, mission order, candidate scores, and feasibility checks are shared. The workspace uses indexed arrays only where the location-ID range is less than twice the vertex count. Other inputs keep the hash path. The option applies to the initial external pass. Aid rescheduling, local improvement, and simulation retain their existing routing paths.

The indexed search walks the same outgoing edges in the same order. Its heap uses the same lexicographic ordering on cost and location ID. A label is overwritten only on a strictly better cost. A per-query stamp makes every untouched label behave as absent, including after an interrupted query. Its adjacency references are scoped to the scheduler's graph and refreshed when the graph revision changes. Capacity, availability, upper travel-time bounds, and blocked-route rules are unchanged. Route search results and partially evaluated bookings remain local until the existing commit and replay checks.

For `V` vertices, initial indexed setup takes `O(V)` time and storage. It is paid once per stable compact graph and scans location metadata without copying adjacency. A query exploring `v` reachable vertices and inspecting `e` edges retains the same worst-case heap bound as the hash-based version, `O((v+e) log(1+e))` time and `O(v+e)` transient queue/label space. A trivial search after setup can take constant time. Indexed labels avoid per-vertex hash-node allocations and stay allocated between calls. The workspace retains `O(V+H)` capacity where `H` is the largest heap reached. There is no modeled average-case distribution and no graph expansion reduction at equal decision work. Tight budgets can still stop inside an otherwise exact query.

The profile records attempted external jobs and retries, weighted shortest-path invocations, cache hits, finished-query node and edge counters, route wall time including interrupted searches, ship inspections, inventory probes, and workspace capacity. Inventory time covers tentative departure and reservation checks. Scheduler wall time includes prefix validation callbacks. The broader anytime validation timer also includes full candidate replays. Route-search counters here cover the external-only pass. Timed replay includes graph copying, with no independent allocator or copy breakdown. Process peak working set includes input models, replay snapshots and other allocations. Workspace capacity is an explicit allocation-size estimate, while total heap allocations were not separately counted.

The existing per-origin spacecraft index already avoids scanning remote ships. Route-cache hits measure exact repeats captured by the existing bounded cache. Search sharing between different cargo amounts or objective weights would require proving the same usable edge set and ordering. Availability, fuel, or deadline lower bounds can reject a mission safely only when every eligible carrier fails; crossing a bound for one carrier is insufficient. The measured workload supports reducing the cost of the existing search first. Reusing the external schedule after merging aid is a separate decision change because aid can affect spacecraft location, reservations and mission order. An exact replay optimization would have to account for resource dependencies and dynamic events. Neither change is part of this experiment.

The prior Extreme logs showed the scheduler expanding tens of millions of vertices while replay took only a few seconds. The instrumented hash control confirmed that forward route search occupied 94% of the initial pass at 60 s and 97% at 120 s. It recorded zero and four cache hits, respectively. The larger cost was doing many distinct searches, so this implementation reduces label and queue overhead per search. Candidate indexing and inventory validation remain necessary, but their measured counts and timings do not explain the Extreme cutoff.

With `--balanced-priority`, static incumbents improve under a fixed sequence of normalized loss bands and the expanded-score tie-break. Both historical scalar scores can move in either direction when a higher-ranked band improves. No planning-time reference updates are needed. An interrupted candidate is discarded before it can publish. See the [objective formulation](OBJECTIVE.md) for the key and exact reference quantities.

Requirement 18 asks for a solution within a predefined time and memory budget. The competition rules describe a common budget and leave its values and enforcement procedure open. The experimental limits below are project settings.

## Run the planners

In Release x64, set the arguments under **Project Properties → Debugging → Command Arguments**. Omit the budget options for the existing consolidated Phase 3 path. The legacy objective remains the default in both paths.

```text
--benchmark large 20261120 phase3 --time-budget-ms=35000 --memory-budget-mib=1024
--benchmark medium 20261201 phase3 --scenario=dynamic --time-budget-ms=1000 --expanded-objective
--scenario-file INPUT.json --output RESULT.json --time-budget-ms=1000 --memory-budget-mib=1024
```

Each budget option takes a positive integer. A time limit and a working-set threshold can be supplied independently. By default, the time reserve is 15% of the limit, with a floor of 1 ms, a ceiling of 3 s, and a cap of 90% of the total. Use `--reserve-ms=N` to choose a reserve smaller than the time limit. During the reserve the engine may validate the last scheduler prefix and run a complete event simulation. These operations stop at a second cutoff that leaves one quarter of the reserve for reporting. Output is serialized once the planner yields. JSON parsing and dataset generation count toward elapsed time, but must finish before the first planning checkpoint. The elapsed value inside JSON is measured before serialization. The benchmark study separately measures end-to-end process wall time.

## Algorithm

```text
replay the empty plan against the fixed obligations
construct an external-only inventory-aware schedule
    after 1, 2, 4, ... committed assignments, replay that prefix
    publish it if valid and strictly better under the active objective
replay the completed external-only schedule
if planning time remains, generate ordinary aid and reschedule if needed
try existing Phase 3 portfolios, local moves and alternative schedules
optionally try indexed feasibility-aware aid with existing reverse bounds
if interrupted during initial scheduling, try validating the returned prefix in the reserve
if possible, simulate the best validated incumbent against the event stream
export the last validated plan and separate completion flags
```

The first stage is external-only so a slow allocator cannot precede every feasible mission. The initial scheduler uses the same capacity and upper-bound travel-time checks, ship location/fuel state, and inventory and storage reservations as the consolidated planner. It exposes prefixes only after a complete booking. Each candidate is replayed with announced production changes and its construction events. Route availability, simulated deliveries and deadlines are checked before publication. Optional aid and infrastructure remain private to the candidate until validation and score comparison finish. The fixed set of external obligations is used for all nominal re-scores. Unscheduled IDs remain visible and earn zero service credit. Activated urgent requests enter both realized formulas only in completed simulation.

The selected objective must strictly increase on successive accepted incumbents. Feasible prefixes can lose to the empty plan if their operating burden exceeds their modeled benefit. The first nonempty timestamp records the first validated nonempty candidate even if it loses that comparison. The other formula and raw quantities can worsen while the active score improves. A future critical-shortage floor would make that trade-off explicit, but needs a defined reference and exception policy for unavoidable shortages. Comparing Pareto dominance is useful for screening candidates. It cannot by itself choose among incomparable plans. Neither policy is enabled. A generous budget can return a different result if a new prefix wins or ties a legacy candidate. The budget-aware path deliberately retains that prefix.

The forecast is the nominal replay used to validate the returned plan. In JSON, `planning_complete` means the static candidate pipeline finished. It is independent of `all_external_assigned`. A forecast of `null` means there was no validated incumbent. A simulation of `null` means there is no complete event-stream outcome. Unknown events can invalidate previously valid decisions and change realized quality; the simulator applies its targeted recovery when time permits.

## Interruption and resource accounting

A scoped budget uses a monotonic `steady_clock`. Checkpoints in scheduling, route searches, inventory timelines, allocation, Knapsack, local search, event processing, and recovery unwind the active operation. The incumbent owns copies of the published schedule and forecast. Unwinding a replay or an optional candidate discards its local state. The initial scheduler can return its committed prefix after an interrupted probe. The optional allocator or local-search call can lose work since its last publication. No mid-simulation state is exported as a realized outcome.

On Windows the planner samples current process working set at cooperative checks, at most once per 20 ms, and reports the OS peak. Working set is resident process memory, including data outside the planner. It can change as the OS pages memory in or out. Estimated algorithmic memory from graph, cache, and candidate structures is useful for complexity analysis but differs from resident pages and committed memory. A sampled threshold cannot enforce a process cap. The benchmark runner adds an external watchdog with a 1,024 MiB sampled peak limit. A hard competition limit would need an external sandbox or Windows Job Object with a specified accounting metric. Neither monitor guarantees recovery after an allocation failure.

Graph copies, sorting, container growth or destruction, individual library calls, input parsing or generation, and output serialization and I/O can delay the next checkpoint or final return. The reserved window helps protect output time. OS scheduling and slow storage can still cause overshoot. An extremely small budget may produce only diagnostics and the visible unassigned obligation set.

## Complexity

Let `M` be input missions, `A` accounts, `V,E` the graph dimensions, and `P` the largest retained schedule payload including route IDs. Let `S` be the scheduler cost, `R(k)` nominal replay cost for `k` legs, and `C` existing Phase 3 optimization cost. Prefix validation runs at most `O(log(M+1))` times, plus constant full-prefix or final attempts. Its cost is the sum of replay costs. Each replay currently rebuilds its state from the graph, accounts and obligations. The geometric series bounds the sum of prefix legs by `O(M)` across the geometric checkpoints, but shared replay setup can cost `O((V+E+A+M) log(M+1))` in total. The additional scheduler pass can cost `O(S)` when aid causes rescheduling. The full pipeline has cost bounded by `O(S + C + log(M+1) R(M))` plus the final simulation. If preprocessing consumes the entire time, the planner can terminate before its first replay. There is no input-independent average performance guarantee.

Beyond existing transient workspaces, the planner retains one incumbent, one prefix while trying alternatives, and a trace with logarithmically many prefix entries plus the existing finite candidate set. This adds `O(P + A + M)` storage for schedule, outcomes and job metadata, plus trace entries. A checkpoint has constant overhead, with an infrequent OS query under a memory budget. The memory and time limits are cooperative. Feasibility is established for accepted decisions under the nominal inputs. The planner does not establish global optimality or full service.

The scheduler already reuses ship and reservation state between prefix checkpoints. The local improver already checks only affected ship tails and inventory accounts inside a move. Incremental validation across those static moves could reuse unchanged route and inventory results if dependencies and capacity effects were tracked across affected accounts and ship tails. Full replay remains the final feasibility check here. The Large measurements show that replay was a small share of runtime. Avoiding repeated scheduling of the external missions would address a larger observed cost.

With `--security-priority`, monotonicity applies to the lexicographic key in [the objective report](OBJECTIVE.md). Every accepted static incumbent has a strictly larger key than its predecessor. Either historical scalar score may decrease. Logs include essential coverage and critical unserved consumption alongside the existing critical stock and service data, so the key can be reconstructed. Dynamic events may change feasible assignments and activate new obligations after static planning.

[Benchmark methodology, curves, and reproducible measurements](benchmark-results/README.md)

### Exact carrier and fuel pruning

The experimental `--pruned-initial` mode adds two checks to indexed initial scheduling. First, it tests the local carriers with a zero-time, zero-fuel route. This is a relaxation of the real feasibility test. If even the relaxed test fails for every carrier, no candidate path can make the mission feasible. Second, if the weighted path cannot be assigned, the scheduler evaluates its existing minimum-fuel fallback first. When that path needs more fuel than every carrier passing the relaxed test has available, the subsequent minimum-time search cannot produce a feasible booking. No path is removed from a search that still runs. Reservations, tie-breaking, graph revisions, and conservative travel times retain their existing meaning.

The graph is directed and capacity filters depend on cargo. A shared forward tree requires fixed origin, weights, cargo-compatible edge set and revision. Reverse trees can share destinations with the same filters, but forward parent tie-breaking is not reproduced automatically by reverse settlement. Reusing forests also consumes memory proportional to the number of retained sources. Bidirectional Dijkstra could stop when the sum of frontier minima reaches the best joined-route cost, but equal-cost route selection needs separate validation and maintaining reverse adjacency adds memory. A* requires admissible bounds on the existing weighted route cost. Coordinates alone provide no guarantee with directed wormholes and independent edge metrics. Landmark bounds require preprocessing and storage, with revision handling when risk or availability changes. These alternatives were investigated analytically and were not timed here. Reusing already validated assignments after adding aid would change the order of ship and inventory commitments unless the unaffected dependencies could be proved.

Carrier checks take O(S) extra time per scheduled attempt for S local carriers, with constant extra space. If the relaxed checks rule out all carriers, the search cost is avoided entirely. If none prune, worst-case routing complexity stays the same as indexed Dijkstra and the scan is additional work. No extra graph preprocessing, tree cache, or reverse copy is introduced. Cache hits represent captured exact route repetitions. Found and missing counters classify completed route queries, which can differ from assignment feasibility. A distance sum supports the mean over found routes. The timings do not identify a distribution of route distances or a count of all endpoint and constraint equivalence classes.

## Extended civilization search

The opt-in benchmark flags `--long-search` and `--long-search-fixed` retain the fixed Phase 3 construction pipeline, then improve the verified nominal incumbent until the cooperative time limit. The constructor uses pruned indexed initial routing. Both variants support all four existing decision policies. The default benchmark path stays available as the baseline.

The fixed planner previously regenerated at most a handful of complete alternatives: standard infrastructure, no construction, optionally an appraised portfolio, optionally priority-first scheduling, one bounded terminal local-search pass, and two security-directed schedules, followed by optional indexed aid. Its Polish step has 192 move trials and 64 targets. A larger time limit allowed these stages to finish but did not create more alternatives. The extended loop adds three proposal types: shuffle missions in a greedy rebuild, mutate the project portfolio while preserving the current bookings, and destroy a random subset of external jobs and rebuild under perturbed route weights. Subset destruction keeps every original obligation in the objective denominator. A candidate is rebuilt separately from the incumbent. Nominal simulation must complete its purported bookings on time and in full without a reroute before publication. Existing dynamic simulation still runs separately in the reserved finishing window.

One in four adaptive attempts is reserved for round-robin exploration. Remaining attempts favor the largest number of incumbent improvements divided by one plus the cumulative measured seconds for the operator. Fixed mode cycles round-robin throughout. Multistart and subset destruction can sample jointly different mission selections, carriers, routes, departure times and resource reservations. The portfolio operator keeps mission assignments while changing production effects. No worse exploratory solution replaces the best incumbent. Diversification comes from rebuilding, rather than retaining a worse current state. The local construction heuristic can still omit strong allocations or paths that never occur in its proposals. There are no unbounded populations or a Pareto archive, and a bounded recent fingerprint set avoids most repeated replays. Old fingerprints can be evicted. The loop does not prove exhaustion of the complete civilization search space. Trivial no-action and single-project/no-mission cases terminate without waiting.

For a scheduler call costing S and nominal replay costing R, a rebuild evaluation costs O(S + R) plus linear work in the encoded plan and an O(M) shuffle, where M is mission count. Portfolio candidates avoid S but still use R. Project lookup and ad hoc removals can add polynomial work in the project count. Choosing among three operators takes constant time. Candidate inputs, route workspace, replay state and the incumbent dominate memory. The recent set retains at most 16,384 fingerprints. Checkpoint I/O is linear in serialized bookings, jobs and projects, with transient JSON storage of the same order. Expected throughput depends on graph reachability, mission conflicts, duplicate frequency and operator mix. No distribution-independent average-case speed or approximation guarantee applies. Only the tiny fixture obtains an exact result by enumeration.

### Running and recovery

From the repository root, after a Release x64 build, run PowerShell with your actual executable path:

```powershell
./ChronosNexus/Run-LongSearch.ps1 -Executable .\x64\json-bin\ChronosNexus.exe -OutputDirectory .\x64\long-small-eight-hours -Hours 8
./ChronosNexus/Run-LongSearch.ps1 -Executable .\x64\json-bin\ChronosNexus.exe -OutputDirectory .\x64\long-small-eight-hours -Hours 2 -Resume
```

The runner accepts all four dataset sizes, explicit seed and event profile, and adaptive, fixed or baseline strategy. The budget CLI is in milliseconds, including 60000, 300000, 900000, 1800000, 3600000, 7200000, 14400000 and 28800000. The existing parser supports positive values through 4294967295 ms. Use distinct run directories. Ctrl+C requests cooperative stop at a checkpoint in the direct executable. A forced termination can lose work since the last published checkpoint. Resume adds the newly requested budget. It reloads the best schedule, RNG and operator counters, validates the case/configuration and replays the plan before accepting it. The recent fingerprint set is rebuilt, timing can change adaptive choices and process memory is sampled per invocation. Resume is a warm continuation from the validated incumbent. Checkpoints use a same-directory temporary file and Windows replace with write-through. Use one writer per checkpoint path. Schema version and generator identity must stay compatible across executable changes.

CSV progress rows and elapsed milestone samples contain nominal incumbent quality throughout the search. The separate terminal execution record contains realized outcomes only if simulation completes. `--replay-checkpoint` validates and simulates a compatible saved incumbent without further search. The milestone CSV does not contain historical realized outcomes or independently saved plans at every time point. An external watchdog is advisable for unattended runs. The internal working-set threshold is sampled, and reserved export or I/O may overshoot a tight wall budget.

### Experimental overall evaluation

Let Q be the mean of legacy general security, legacy critical security, expanded timely external service and legacy infrastructure attainment. Let R be the mean of expanded transport, fuel, waste, risk and construction penalties. T is elapsed seconds divided by a fixed reference (default 28,800 seconds), and M is peak process working set divided by 1,024 MiB. The experimental final evaluation is alpha Q minus beta T minus gamma M minus delta R, with configurable coefficients via `--overall-weights=A,B,C,D` and a configurable fixed time reference via `--evaluation-time-reference=SECONDS`. The defaults are 1, 0.05, 0.05, 0.1. Q excludes operating costs and risk. Search still uses its selected historical objective, and the overall evaluator has no influence on search acceptance. The best observed overall metric is taken over sampled forecast incumbents. Realized overall uses activated external urgent requests and completed simulation. The professor's official coefficients and evaluation procedure are unknown.

### Booking neighborhoods and stagnation recovery

Use `--neighborhood-search` for the experimental exploratory search and `--neighborhood-greedy` for its improving-only ablation. The previous fixed and adaptive modes remain separate. The old minute trace reached its best in 2.11 s despite 64,663 feasible replays. Its construction operators changed priority order and route weights but assigned flights greedily from scratch. Portfolio changes repeatedly started from the global best. Proposal fingerprints also distinguished different weights on otherwise identical nominal bookings. These observations indicate a limited, partly redundant neighborhood. They do not establish an optimum.

The new search stores both the global incumbent and a separate feasible exploratory state. It can edit departure, route strategy, spacecraft and generated aid quantity or supplier while preserving the rest of the booking list. It samples larger sets of edits as attempts since the last global improvement grow. Periodic rebuilds diversify ordering and mission selection, and alternate restarts reset the exploratory state to the best validated solution. Construction moves use the exploratory schedule, allowing logistics and construction changes to accumulate across successive moves. External jobs are never rewritten. The nominal objective and original denominator remain fixed. The legacy scalar can reward lower cost or construction benefits enough to compensate for worse service or shortage after events, and nominal selection cannot see unannounced disruptions. Use the existing security-priority or expanded variants to explore those preferences. No objective weights were changed.

Unchanged routes are physically remeasured for edits to ship, cargo or time. Changed routes are searched using existing Dijkstra. Candidate replay checks spacecraft continuity, deadline, inventory, cargo and event ordering, and the booking-edit path independently rejects deliveries whose actual arrival differs from its candidate. An infeasible or interrupted candidate never replaces the global best. The exploratory state may accept a feasible worse candidate with probability proportional to exp(-loss/temperature). The temperature grows with stagnation, bounded at one point; the exploration probability is lower for non-scalar priorities. Global replacement always uses the selected objective comparator. A bounded recent hash cache omits route weights from the nominal booking fingerprint because they cannot affect a replay that completes without repair. It remains sensitive to order for simultaneous events. Cache evictions and hash collisions limit the deduplication guarantee.

For r edits, J jobs, F spacecraft, graph shortest-path cost D, and complete replay cost R, candidate generation takes O(r(J+F+D)) worst case plus linear copies of the plan and replay O(R). A portfolio-only move skips route search. A rebuild costs the existing scheduler plus replay. Routing reuse lowers the cost of some booking edits, but full objective and inventory replay remain. Space adds one exploratory plan and bounded fingerprints beside the existing incumbent and replay. Recovery reloads and revalidates the global incumbent, RNG and existing counters. Exploratory bookings and recent signatures restart from scratch. No parallelism or new dependencies were introduced.

The model continues to use fixed infrastructure construction times. Generated aid quantity edits can represent a partial shipment. Explicit split/merge operators, independent construction timing, and elite recombination are outside this implementation. Full civilizational optimality is unproven.

```powershell
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\json-bin\ChronosNexus.exe -OutputDirectory .\x64\neighborhood-eight-hours -Hours 8 -Strategy neighborhood
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\json-bin\ChronosNexus.exe -OutputDirectory .\x64\neighborhood-eight-hours -Hours 2 -Strategy neighborhood -Resume
```

## Exact hybrid for Small instances

The five-minute stochastic plateau establishes neither a full-problem bound nor a gap. The earlier optimizer samples booking edits and greedy rebuilds, so repeated replays can stay inside the same structural region. Single-booking changes also cannot reliably cross an intermediate inventory or spacecraft conflict. Legacy can trade away service and unmet demand when other weighted terms improve. Those are distinct limitations. The experiments below keep Legacy fixed so a score change can be attributed to the accessible plans.

The opt-in exact hybrid builds a finite master problem. Each active spacecraft chooses at most one complete itinerary from the seed plan, prefixes of that itinerary, minimum-fuel and minimum-time greedy schedules, or no itinerary. A finite construction catalog contributes binary project choices with fixed completion times. Search visits combinations by increasing number of spacecraft choices changed from the seed. Branching prunes duplicate mission IDs and portfolios over budget. Nominal replay is the feasibility and nonlinear objective oracle, so cross-spacecraft stock interactions are checked jointly. A candidate may replace the validated incumbent only through the original objective comparator. No actual events are disclosed to the static master.

On exhaustion the reported certificate covers this menu, fixed jobs and fixed booking order (spacecraft ID order across chains), plus the original incumbent. At interruption it reports a feasible lower bound and no tight upper bound. For balanced Legacy weights, 80 is a loose full-problem upper bound because the positive weights sum to 80 and utilities are bounded by one. It cannot diagnose near-optimality on these instances. Other policies do not inherit this bound. Arbitrary routes, continuous cargo and departure decisions, supplier changes, explicit splitting, consolidation, variable construction times and new aid plans remain outside the master. No global certificate follows. The portfolio-only regression enumerates both choices and checks a zero gap.

With C_i columns for each active ship, P eligible projects and replay cost R, at most the product of C_i times 2^P leaves can reach replay. The depth passes add repeated traversal of partial assignments. DFS storage is polynomial in the listed bookings, projects, and working replay state. The experimental master is limited to Small-size active ship/project dimensions for stack safety. No LP relaxation, incremental inventory replay or external solver is used. Interrupted search can recover the incumbent but rebuilds the menu and DFS frontier on resume. It cannot certify progress across restarts.

CP-SAT fits a discrete column master through Boolean ship, mission and project decisions. It would need an integer model and either a faithful event-inventory formulation or feasibility cuts from replay. MIP with HiGHS supports continuous quantities and mixed-integer linear constraints. Time discretization, nonlinear stock clipping and the simulator's outcome score still require careful modeling or externally checked relaxations. A CP formulation could express sequencing and optional intervals, but would still need inventory and route models. Native OR-Tools Windows x64 and Visual Studio setup are documented. HiGHS is native C++ and MIT-licensed in its standard distribution. Academic permission and local linking remain unverified. No solver was integrated. The native DFS provides a reference before taking on an external dependency. [CP-SAT](https://developers.google.com/optimization/cp/cp_solver) · [OR-Tools Windows C++](https://developers.google.com/optimization/install/cpp/source_windows) · [HiGHS](https://highs.dev/)

From the repository root, use a fresh output directory and the actual Release x64 executable path:

```powershell
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\exact-eight-hour -Hours 8 -Strategy exact-hybrid
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\exact-eight-hour -Hours 2 -Strategy exact-hybrid -Resume
```

## Expanding itinerary master

The prior exact master certified a finite menu and exposed a 0.68651-point gap to a known feasible scarcity plan. The new `--expanding-hybrid` mode alternates existing neighborhood generation with a systematic compatibility master. Every replay-valid proposal can contribute complete single-ship itineraries and their job manifests, even when the proposal does not improve the incumbent. Nominal-equivalent itineraries are deduplicated by canonical serialized content with route weights removed. Routing decisions themselves, continuous cargo and times remain part of the key. The retained canonical keys are capped at 8 MiB. JSON objects, replay and checkpoint serialization add to measured process memory.

For each newly indexed column the master freezes the incumbent as an anchor. Version one tried every earlier column. The current version tries geometrically spaced earlier columns and the oldest column, preserving other bookings. It pauses generation when the pending column count exceeds the greater of 32 and twice the spacecraft count. It rejects duplicate mission IDs before nominal event replay. That replay validates joint inventory, deadlines, carrier continuity, routes and full deliveries. With the existing strict arrival check, the candidate cannot succeed by silently scheduling a different arrival. Every candidate uses the selected objective and complete original obligation set. Because anchors change between columns and the master searches one- and two-column substitutions, the search has no global or expanded-pool certificate. This is column generation inspired by a separation of generation and selection. It has no reduced-cost pricing oracle, LP dual bound or proof that generated columns exhaust the full decision space.

The generator reuses booking edits for suppliers, ships, departure times and route weights. The expanding mode also samples continuous amounts for generated aid, tries splitting a generated booking across two carriers or consolidating matching generated bookings, and varies admissible project starts. A construction delay alters the simulator's production-change event while keeping the project cost and duration. External obligations are not eligible for splitting, consolidation or quantity changes. Quantity selection is a heuristic, not a continuous optimum. The master can mix two regenerated chains but does not enumerate arbitrary combinations, or optimize quantities and projects inside each pair. Replay still reconstructs inventory globally.

With C retained columns, master scheduling visits O(C log(C+1)) scheduled combinations. An attempt takes time linear in anchor and replacement booking payload, plus replay and project validation. It may reject a pair before replay. The growing pool and serialized frontier add space linear in retained itinerary payload. Reused objective and simulation definitions stay fixed. The checkpoint atomically stores admitted columns, the anchor, the next column and partner cursor, master counters and the incumbent. It resumes the master frontier and RNG. It restarts the neighborhood walk from the incumbent. No examination of older pairs is repeated unless interruption occurred before saving a newer cursor.

`--welfare-priority` compares lower unmet colony essential consumption, higher population-weighted essential coverage, lower colony ending shortage, higher timely urgent fulfillment, higher overall timely fulfillment, then higher Expanded score. It uses a separate urgent-service numerator and denominator over requests known at replanning time and leaves the two historical scalar formulas intact. It can accept substantial operational cost for a small welfare change. Its raw outcomes should be compared only among runs using the same selected policy.

Use `-Strategy expanding-hybrid` with the existing multi-hour runner. Add `-Welfare` to both start and resume commands for the welfare policy. Use the same scenario, seed and policy for resume.

HiGHS is an appropriate native Windows LP candidate for continuous quantities on fixed itineraries and a linear inventory representation. CP-SAT is appropriate for the discrete selection layer but requires integer variables and constraints. Neither can directly replace the nonlinear event replay as implemented. The official HiGHS Windows artifact download and a NuGet fallback were attempted and both failed at DNS resolution. No local HiGHS package was detected. An approved retry retrieved the official MIT Windows x64 HiGHS 1.16.0 archive. The standalone Highs-Cargo-Probe.cpp built with MSVC C++20 and called the supplied DLL through its C API. The four-variable fixed-departure LP found the analytically verified cost 14.25 versus 37 for recipient-first allocation. This tests native linkage and a restricted cargo allocation model. The game executable has no solver dependency and the probe does not measure simulator-level improvement. [HiGHS binaries](https://github.com/ERGO-Code/HiGHS/releases) · [HiGHS licensing](https://github.com/ERGO-Code/HiGHS/blob/master/LICENSE.txt) · [CP-SAT requirements](https://developers.google.com/optimization/cp/cp_solver)

### Staged runs and checkpoint scope

Run `Compare-LongSearch.ps1 -HeldOut -Scenarios scarcity -Modes expanding-hybrid -Seconds 900` with the Release executable and a fresh output directory for 15 minutes. Set `-Seconds 1800` for 30 minutes. For an eight-hour run and a two-hour continuation, use:

```powershell
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\expanding-eight-hours -Hours 8 -Strategy expanding-hybrid
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\expanding-eight-hours -Hours 2 -Strategy expanding-hybrid -Resume
```

The checkpoint's identity includes the pairing-policy version. Earlier expanding-master checkpoints remain benchmark evidence and cannot be resumed with the changed cursor interpretation. The active pool is persisted. There is no separate archival store or proof of column dominance. The memory cap can exclude new combinations after the pool fills, although complete generator proposals can still improve the incumbent before admission. Legacy's loose full-problem bound of 80 still applies to the default weights and does not establish useful proximity to optimality. Incremental inventory replay, full portfolio/route/cargo optimization, and a production solver integration remain open.

## Submission runner

Use PowerShell 7 from the repository root after building Release x64. The Small experiment uses the existing expanding hybrid, indexed aid with reverse bounds, pruned initial routing and welfare priority. Welfare compares essential shortages and service before its scalar tie-break, so the chart of nominal Legacy cross-scores can fall after a welfare improvement. The same engine settings are used in the shorter runner smoke test.

```powershell
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\submission-eight-hour -Size small -Scenario dynamic -Seed 20261217 -Strategy expanding-hybrid -Welfare -Hours 8
.\ChronosNexus\Run-LongSearch.ps1 -Executable .\x64\hybrid-bin\ChronosNexus.exe -OutputDirectory .\x64\submission-eight-hour -Size small -Scenario dynamic -Seed 20261217 -Strategy expanding-hybrid -Welfare -Hours 2 -Resume
```

Resume adds the requested time. Use the original executable and objective configuration. The runner checks a SHA-256 fingerprint of the executable and validates the case configuration. It writes `configuration.json`, `incumbent.json`, timestamped run logs, `progress.csv`, `milestones.csv`, `curve-data.csv`, `convergence.svg` and `final-results.json`. Pass `-Seconds 60` instead of hours for a short rehearsal. The planned stopping time includes a small finalization reserve. If dynamic simulation has no completed report, the runner attempts a separate, explicitly logged checkpoint replay with a 120 s allowance. Its result and original search duration remain separately identifiable. Milestones use actual observed progress rows at or before each target; they describe the nominal incumbent rather than a retroactively simulated plan.

The historical expanding master stopped admitting columns at an 8 MiB key limit. Its original eight-hour run and executable fingerprint are documented in the [archived baseline](benchmark-results/baselines/README.md).

### Expanding master repair

The opt-in expanding search shares an exact, byte-bounded history between neighborhood and master replay. A key includes ordered bookings and manifests, concrete routes and weights, and the selected projects and construction times. Replay inputs are fixed within a run. Construction requests have a separate key namespace that preserves mission order and weights so duplicate inputs can be skipped before the scheduler. An interrupted replay does not enter the history. After eviction, a sufficiently old proposal can be evaluated again.

When admission needs room, the master can compact a fully processed pool. It prefers discarding older alternatives from spacecraft with multiple entries and retains recent alternatives when possible. Pending pairs and the incumbent are held separately. A bounded retired-key history discourages immediate readmission. At stagnation, some restart constructions favor missions omitted from the exploratory plan. These are heuristic choices. Neither the pool nor the replay history certifies that a plateau is optimal.

For a key of length K, key construction and an expected hash-table lookup cost O(K). Worst-case lookup may scan the retained history. A compaction costs O(P + B), where P is the number of active columns and B is their serialized size. A column has at most O(log P) sampled older partners. Storage includes the pool, histories, and full-plan validation workspace. The pool charge and history limits scale with the configured memory budget and are capped at 32 MiB and 12 MiB respectively. The retired history uses one-quarter of the history allowance. Charges estimate container overhead. The process-wide budget still uses cooperative working-set sampling.

Expanding checkpoints use version 2 and save the ordered histories, active columns, master cursor and frontier, exploratory plan, RNG, stagnation counters and incumbent discovery time. The incumbent and exploratory plan are replayed on restore. Measured execution times influence the adaptive policy, so different interruption boundaries can change subsequent decisions. Use the original executable for historical expanding checkpoints.

`EXPANDING_MASTER` counts spacecraft itinerary observations, including repetitions. `SEARCH_REPAIR` reports cumulative admission, eviction, repeated construction inputs, repeated master candidates and repeated neighborhood candidates, in that order after elapsed time. The last three fields count avoided work at different stages. None measures the number of distinct plans across an entire run.

Welfare mode orders plans by lower unmet critical consumption, higher population-weighted essential coverage, lower critical ending shortage, higher urgent service, higher overall external service, and then the active score. Legacy and Expanded cross-scores can move downward when higher-ranked outcomes improve. The experimental overall score is separate and uses normalized elapsed time and peak working set. A plateau in intrinsic plan quality can therefore coincide with a falling overall score. Realized evaluations add urgent requests as they are activated by simulation. No official competition coefficients are assumed.

### Configuration selection at preflight

The original Small eight-hour experiment used expanding hybrid with welfare priority. The matched preflight found the strongest scarcity result in that configuration, with higher memory use and mixed realized outcomes on urgent events. Indexed, pruned anytime scheduling remained the delivery configuration for larger workloads. The native HiGHS probe is standalone. Static itinerary enumeration, historical multistart and neighborhood-only strategies remain reproducible controls.

For Medium, Large, and Extreme, use the following benchmark commands with the same Release x64 executable. The time limits are those exercised by the delivery matrix. The Extreme run includes a reserve for simulation of a partial plan.

```powershell
$exe = '.\x64\hybrid-bin\ChronosNexus.exe'
& $exe --benchmark medium 20261217 phase3 --scenario=dynamic --pruned-initial --welfare-priority --time-budget-ms=8000 --memory-budget-mib=1024 --reserve-ms=4000 --trace-plan
& $exe --benchmark large 20261217 phase3 --scenario=dynamic --pruned-initial --welfare-priority --time-budget-ms=45000 --memory-budget-mib=1024 --reserve-ms=4000 --trace-plan
& $exe --benchmark extreme 20261217 phase3 --scenario=dynamic --pruned-initial --welfare-priority --time-budget-ms=60000 --memory-budget-mib=1024 --reserve-ms=4000 --trace-plan
```

The Small runner includes distance, replanning counts and timing, route-node counts for the retained plan and simulation, and the experimental overall score in final-results.json. The run log preserves full assignment traces. The chart plots nominal Legacy cross-scores even when welfare is the active policy. Use the welfare outcomes in the CSV alongside the chart, and use the realized JSON for conclusions about executed deliveries. A missing average replanning time means no timed replanning operations occurred. The checkpoint replay uses the original policy and has a separate time allowance.

### Post-experiment commands

Build Release x64 and run the commands from the repository root. Start with short runs before increasing `-Hours`. Each command needs a fresh output directory.

```powershell
$exe = '.\ChronosNexus\x64\Release\ChronosNexus.exe'
$run = '.\ChronosNexus\Run-LongSearch.ps1'
& $exe --self-test
& .\ChronosNexus\Test-LongSearchRepair.ps1 -Executable $exe -OutputDirectory '.\x64\repair-pressure-new'
& $run -Executable $exe -OutputDirectory '.\x64\small-repair-245s' -Size small -Scenario dynamic -Seed 20261217 -Strategy expanding-hybrid -Welfare -Seconds 245
& $run -Executable $exe -OutputDirectory '.\x64\small-repair-long' -Size small -Scenario dynamic -Seed 20261217 -Strategy expanding-hybrid -Welfare -Hours 8
& $run -Executable $exe -OutputDirectory '.\x64\medium-fixed-long' -Size medium -Scenario scarcity -Seed 20271117 -Strategy fixed -Welfare -Hours 2
& $run -Executable $exe -OutputDirectory '.\x64\large-anytime-long' -Size large -Scenario dynamic -Seed 20271119 -Strategy baseline -Welfare -Hours 2
& $run -Executable $exe -OutputDirectory '.\x64\extreme-anytime-long' -Size extreme -Scenario standard -Seed 20271121 -Strategy baseline -Welfare -Hours 2
```

These are configurable experiment commands. The eight-hour repaired configuration and the two-hour configurations have no measured quality guarantees. The `baseline` strategy uses ordinary budget-aware planning and does not write a search checkpoint. To resume a repaired Small checkpoint while retaining the first segment's complete evidence, copy its directory and resume in that copy.

```powershell
Copy-Item -LiteralPath '.\x64\small-repair-long' -Destination '.\x64\small-repair-resumed' -Recurse
& $run -Executable $exe -OutputDirectory '.\x64\small-repair-resumed' -Size small -Scenario dynamic -Seed 20261217 -Strategy expanding-hybrid -Welfare -Hours 2 -Resume
```

Keep the same executable and configuration on resume. Outputs include a configuration manifest, raw run log and stderr, final JSON, and for long-search modes an incumbent checkpoint, progress and milestone CSVs, and a convergence SVG. The [short matched measurements](benchmark-results/long-search-repair.csv) include the executable fingerprints. The historical expanding control uses commit `ca254cb74a8d2f48531cc3e27ede386d6d70e937` and the original executable preserved locally in `x64/hybrid-bin`.

### Progressive initial scheduling

Use `-Progressive` with an existing non-exact long-search mode. After initial validation, construction uses up to 65% of the remaining planning allowance and optional candidate planning can run until 82%. The remaining allowance goes to the existing long search. Final simulation keeps its separate reserve. If a phase ends early, the next phase starts immediately. If a phase reaches its deadline, the incumbent comes from a completed validation. The planner can validate the latest append-only prefix before starting the next phase. Time limits are cooperative. A costly replay or checkpoint write can reduce the effective search allowance.

Repeated scheduler calls reuse exact route queries on the same graph and revision. The query key contains origin, destination, cargo and every route weight. Spacecraft availability, fuel and stock reservations are checked for each schedule. The cache retains at most 12,288 entries and 2 MiB of path-ID payload. Lookup is O(log C) for C cached queries plus path copying. Cache misses retain the existing Dijkstra complexity. The cache is rebuilt after resume. It stores derived route results, while the checkpoint retains the incumbent and the relevant history and optimizer state.

Before routing, the scheduler checks that both inventory accounts exist and their capacities can accommodate the cargo. If the source timeline has no bookings or rate changes, its maximum stock through the deadline is a safe upper bound. That check uses two expected-constant-time account lookups. Missions that depend on an enabling arrival remain eligible for the existing retry pass. On a cut prefix, the existing local improver receives all unassigned missions and can repair affected bookings before trying a different full order. Full nominal replay still validates every candidate that can replace the incumbent. The simulator shares the read-only galaxy during such replays, removing the O(V + E) graph copy from each replay without route-changing events. The first event that calls a graph mutator still costs O(V + E) time and space for an isolated graph copy.

Run one size and one budget at a time from the repository root. The runner records milestone snapshots from the incumbent trace and emits only milestones reached within the run's finalization allowance. Snapshots are nominal forecasts. The final JSON reports realized outcomes separately when simulation finishes.

```powershell
$exe = '.\ChronosNexus\x64\Release\ChronosNexus.exe'
$runner = '.\ChronosNexus\Run-LongSearch.ps1'
$milestones = 60, 300, 900, 1800, 3600, 7200, 14400, 28800
$seconds = $milestones[1]  # Select the requested budget. Index 1 is five minutes.
$size = 'large'           # Select small, medium, large, or extreme.
$configurations = @{
    small   = @{ Scenario='dynamic';  Seed=20261217; Strategy='expanding-hybrid' }
    medium  = @{ Scenario='scarcity';  Seed=20271117; Strategy='fixed'; Progressive=$true }
    large   = @{ Scenario='dynamic';  Seed=20271119; Strategy='fixed'; Progressive=$true }
    extreme = @{ Scenario='standard'; Seed=20271121; Strategy='fixed'; Progressive=$true }
}
$options = $configurations[$size]
& $runner @options -Executable $exe -Size $size -Seconds $seconds -Welfare -OutputDirectory ".\x64\$size-scalability-$seconds"
```

For a matched comparison, run `Compare-ProgressiveScheduling.ps1` with the same executable, size, scenario, seed and budget. It runs the indexed, fixed and progressive configurations sequentially in separate child directories and exports `comparison.csv`. For resume, copy the prior output directory, keep its executable and configuration, retain `-Progressive` when originally specified, and add `-Resume` with the additional time budget.

Fixed search keeps the tested operator order. Adaptive and expanding-hybrid remain available when operator adaptation is the focus of an experiment. The final JSON's `nominal_search` record contains the best incumbent's discovery time and the time since it was found. A long interval without an improvement records observed diminishing returns. It does not certify exhaustion of the feasible search space. In-progress construction calls are cooperatively interruptible and are not serialized. Recovery starts from the saved validated incumbent and the recorded search state.

### Coordinated search experiment

`-Strategy coordinated` extends the expanding master and enables progressive construction. The existing destroy-rebuild slot rotates through unassigned missions and broadens a geographically related group as stagnation increases. It releases terminal bookings on affected spacecraft, then invokes the existing repairer with the retained schedule and inventories. It tries three existing route weight configurations on successive sweeps. Other operators still explore individual assignments and infrastructure portfolios. The existing adaptive selector uses operator wins and measured cost, with more opportunities for coordinated repair during stagnation. The best validated incumbent and the exploratory plan remain separate.

The local repairer reconstructs the ledger for retained reservations once per repair and copies only affected accounts for each insertion or exchange. A cheap physical and stock bound screens impossible insertions before constrained routing. A context key includes the starting plan, focus, radius and route profile. Repeated contexts within the bounded history bypass repair. Full nominal replay still validates surviving distinct plans before they can replace the incumbent. The repair may leave feasible alternatives unexplored because it uses the existing bounded local repairer and focuses on spacecraft suffixes. This operator has no optimality certificate.

For M missions and A assignments, identifying a focus and related suffixes costs expected O(M + A). Each proposal then incurs the existing local repair costs, including building the global ledger, constrained routing on changed legs, and testing affected account timelines. Candidate replay remains a full simulation. Memory includes one candidate and the existing bounded histories and itinerary pool. The focus cursor, local move and skip counts, operator statistics, random state and exploratory plan are saved with the checkpoint. The search identity distinguishes coordinated checkpoints from ordinary expanding-hybrid checkpoints.

To run a matched test, use the size and budget selection above and set the selected configuration's strategy to `coordinated`. Run the same configuration with `expanding-hybrid` and `fixed` in separate directories. Keep `-Progressive`, the objective, seed and budget identical. Resume with the same strategy in a copy of that run's directory. The `COORDINATED` log records operator-specific work, and the final JSON includes its totals alongside forecast and realized metrics. Use coordinated as a Small and Medium comparison mode. The measured Large and Extreme cases still favor progressive fixed when service, unmet consumption, and memory are the priorities.

```powershell
# Select one size and duration per run.
$size = 'medium'
$seconds = 900
$options = $configurations[$size].Clone()
$options.Strategy = 'coordinated'
$options.Progressive = $true
$out = ".\x64\coordinated-$size-$seconds"
& $runner @options -Executable $exe -Size $size -Seconds $seconds -Welfare -OutputDirectory $out
# Optional continuation with an additional budget.
Copy-Item -LiteralPath $out -Destination "$out-resume" -Recurse
& $runner @options -Executable $exe -Size $size -Seconds 300 -Welfare -OutputDirectory "$out-resume" -Resume
```

### Final objective and experiment commands

Protected welfare is an opt-in policy. It orders plans by lower unmet critical consumption, lower critical ending shortage, higher population-weighted essential coverage, higher urgent service, higher external service, and then the existing normalized Expanded score. Each component is rounded independently to nine decimal places for comparison. This fixed lexicographic key is transitive and keeps ties with the incumbent. Improving a lower-ranked metric alone cannot displace a plan with better critical outcomes. Unmet critical consumption can still justify lower ending stock. There is no new feasibility constraint or official competition weight.

If a candidate is no better in every component of this key, it cannot replace the incumbent. Raw completion counts, fuel and other outcome indicators remain available for comparisons. The dominance guarantee applies to the key and its aggregates, so a change can still improve weighted service while reducing the number of completions.

In the Expanded score, resource security includes normalized stock and consumption losses, and population-weighted coverage approximates survival. Development terms represent economic, scientific, and territorial proxies. External on-time cargo represents success and unmet service. Fuel proxies energy use, while transportation, construction, waste, and risk have their existing normalizations. Completion and failure counts are reported separately. Forecast and realized scores remain distinct, and elapsed time and working set belong to the experimental overall evaluation. The final policy uses the weighted score for residual trade-offs and does not require maintaining a Pareto archive.

The corrected coordinated search allocates exploratory attempts to every operator and otherwise uses existing incumbent wins relative to measured operator time. It no longer schedules an extra repair on every second stagnant iteration. The route, inventory, and replay checks remain in place. Progressive aid coordination reuses its already replayed static forecast only after applying the same publication checks, removing one redundant simulation. Extreme still relies on the verified indexed/pruned router and its progressive construction deadline.

Run one size and one duration per invocation. The executable below is the Release x64 artifact used for final validation. A new Release x64 build from Visual Studio normally writes to `ChronosNexus/x64/Release`. Every fresh run requires a new directory.

```powershell
$exe = '.\x64\final-delivery-20261128-123415\bin\ChronosNexus.exe'
$run = '.\ChronosNexus\Run-LongSearch.ps1'
$size = 'small'  # small, medium, large, extreme
$hours = 0.5     # 0.5, 1, 2, 4, 8
$matrix = @{
    small   = @{ Scenario='dynamic';  Seed=20261217; Strategy='expanding-hybrid'; Welfare=$true }
    medium  = @{ Scenario='scarcity';  Seed=20271117; Strategy='coordinated';     Progressive=$true; ProtectedWelfare=$true }
    large   = @{ Scenario='dynamic';  Seed=20271119; Strategy='fixed';           Progressive=$true; ProtectedWelfare=$true }
    extreme = @{ Scenario='standard'; Seed=20271121; Strategy='fixed';           Progressive=$true; ProtectedWelfare=$true }
}
$options = $matrix[$size]
$out = ".\x64\final-experiment-$size-$((Get-Date).ToString('yyyyMMdd-HHmmss'))"
& $run @options -Executable $exe -Size $size -Hours $hours -OutputDirectory $out
# To resume with an additional budget, preserve the original segment.
Copy-Item -LiteralPath $out -Destination "$out-resume" -Recurse
& $run @options -Executable $exe -Size $size -Hours 0.5 -OutputDirectory "$out-resume" -Resume
```

For the matched Small eight-hour comparison, use the Small row, set `$hours = 8`, and keep historical welfare. This uses the original dimensions, seed, event scenario, objective and default memory budget. Compare against the original archive's nominal trace and completed event simulation separately. A protected-welfare companion run requires a different directory and can be compared using the unchanged Expanded and Legacy cross-scores and raw outcomes. The milestones are 1, 5, 15, 30, 60, 120, 240 and 480 minutes. The final JSON and CSV keep nominal and realized values separate.

For a shorter matched strategy comparison, select a size and set `$seconds` to 300, 900 or 1800. Keep the objective fixed across the three invocations. Each invocation runs sequentially and has its own checkpoint and output directory.

```powershell
$seconds = 900
$options = $matrix[$size].Clone()
$options.Remove('Welfare')
$options.ProtectedWelfare = $true
$options.Progressive = $true
foreach ($strategy in 'fixed', 'expanding-hybrid', 'coordinated') {
    $options.Strategy = $strategy
    & $run @options -Executable $exe -Size $size -Seconds $seconds -OutputDirectory "$out-$seconds-$strategy"
}
```
