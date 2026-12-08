# Chronos Nexus

## Submission configuration

Use the Release C++20 build, protected-welfare Phase 3 with Expanded Balanced scoring, and the following validated settings. Report the realized supplement and a separate budget-relative Experimental Overall Score. The submission profile uses the same planner configuration on Windows and Kaggle. Budget and reserve differ by dataset size. Keep selective route caching and other ablation flags disabled for these runs. See [Submission scoring](#submission-scoring) for the exact formulas and reporting procedure.

| Size | Scenario | Seed | Time budget | Finalization reserve |
|---|---|---:|---:|---:|
| Small | dynamic | 20261217 | 7 s | 2 s |
| Medium | scarcity | 20271117 | 12 s | 3 s |
| Large | dynamic | 20271119 | 30 s | 7 s |
| Extreme | standard | 20271121 | 60 s | 20 s |

The limits above reproduce the short acceptance study. For an externally assigned budget, keep the same strategy and set the time and reserve explicitly. The application begins finalization before the wall limit and atomically publishes its validated checkpoint before event simulation. A completed forecast and a completed event simulation are separate outcomes. A watchdog interruption can leave a usable earlier checkpoint. The Linux supervisor records these outcomes and the measured budget verdict independently.

Build and run from the repository root in Visual Studio Developer PowerShell. Use a fresh directory for each run.

```powershell
$out = New-Item -ItemType Directory .\x64\submission-check
msbuild .\ChronosNexus\ChronosNexus\ChronosNexus.vcxproj /m /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$($out.FullName)\"
$exe = Join-Path $out.FullName 'ChronosNexus.exe'
& $exe --self-test
$common = @('--diverse-infrastructure','--protected-welfare','--scalable-coordination',
    '--coordinated-search','--progressive-initial','--pruned-initial',
    '--feasibility-aware-allocator','--reverse-aid-bounds','--memory-budget-mib=1024',
    '--objective=balanced','--overall-weights=1.0,0.05,0.05,0.10','--report-seconds=2')
& $exe --benchmark small 20261217 phase3 --scenario=dynamic --time-budget-ms=7000 --reserve-ms=2000 "--checkpoint=$out\small-incumbent.json" "--search-progress=$out\small-progress.csv" @common
& $exe --benchmark medium 20271117 phase3 --scenario=scarcity --time-budget-ms=12000 --reserve-ms=3000 "--checkpoint=$out\medium-incumbent.json" "--search-progress=$out\medium-progress.csv" @common
& $exe --benchmark large 20271119 phase3 --scenario=dynamic --time-budget-ms=30000 --reserve-ms=7000 "--checkpoint=$out\large-incumbent.json" "--search-progress=$out\large-progress.csv" @common
& $exe --benchmark extreme 20271121 phase3 --scenario=standard --time-budget-ms=60000 --reserve-ms=20000 "--checkpoint=$out\extreme-incumbent.json" "--search-progress=$out\extreme-progress.csv" @common
```

To replay a saved plan, repeat its scenario and strategy arguments with `--replay-checkpoint` and its existing checkpoint path. To continue optimization, copy the checkpoint under a fresh name and use `--resume-search` with the copied checkpoint and a fresh progress path. Keep the same dataset, seed, objective, strategy, and memory setting. Change the time budget for the new segment as needed. Keep the original checkpoint available until the resumed run has produced a verified replacement.

For Kaggle, upload the generated source ZIP privately, mount it in a CPU notebook, and extract it into a fresh working directory. From that extracted directory run:

```bash
python3 -B kaggle/test_compliance_preflight.py
python3 kaggle/compliance_preflight.py ChronosNexus /kaggle/working/submission-preflight
```

Download the output directory before ending the Kaggle session. It contains build and test logs, benchmark logs, checkpoint files, forecast progress, and the JSON verdict. The short Linux and Windows studies use the same inputs and budgets. Timed-search final outcomes can vary by compiler and machine. Use the reported result files alongside the hardware, compiler, and command metadata. [Linux evidence](ChronosNexus/benchmark-results/linux-compliance/README.md)

Create the source ZIP from the repository root with `./ChronosNexus/kaggle/New-SourceArchive.ps1 -OutputZip ./x64/chronos-nexus-final-source.zip`. Submit the technical README and linked evidence with the source tree. Exclude raw checkpoints, generated build directories, and private archive contents from the hand-in unless the course asks for them.

### Remaining compliance limitations

| Tracker rows | What the implementation and evidence support |
|---|---|
| CN-018, CN-347, CN-348 | Fully implemented for the tested submission profile. The frozen source returned validated nonempty plans and completed event simulation under the predefined 7, 12, 30, and 60 second budgets and 1,024 MiB limit. Very small limits can expire before a feasible incumbent exists. The external memory guard samples process RSS. These results establish measured compliance for the tested runs. |
| CN-270, CN-286 | The explicitly configured reporting profile includes modeled cohort survival in the supplemental score and exports expected survival as a separate statistic. The historical submission profile has no demographic calibration. Modeled survival is conditional on the supplied hazard and available resource accounts. Observed survival remains unavailable. |
| CN-272–274 | Fully implemented as objective terms through scenario appraisals, including time-adjusted completion credit in the supplement. The brief leaves the exact score to students. Independent economic, scientific and territorial dynamics remain outside the model. |
| CN-278, CN-281 | Fully implemented at the objective and evaluation level. Failure is penalized explicitly in the realized supplement and reduces timely service when an obligation goes unserved. Computational cost is measured and enters the separate overall evaluation. These penalties retain their documented relationship to the historical search objectives. Official coefficients remain unspecified. |
| CN-280 | The common-unit ledger covers realized flight energy, served stationary Energy load, and declared embodied energy of completed projects. Reported energy depends on scenario inputs. Undeclared activities and energy spent on incomplete projects are outside the model. |
| CN-298–299 | Whole-plan replay visits and defined subproblem state visits are counted separately from routing expansions. The reduction requirement is implemented as the percentage of inspected route extensions pruned, with unavailable values for empty denominators. The brief gives no global denominator and does not require unique-state counts. |
| CN-344, CN-408 | Fully implemented as experimental demonstrations. Closure, scarcity, production-cut and budget-pressure cases cover adverse behavior. These experiments do not prove worst-case completion or quality. |
| CN-379 | The submitted implementation, documented scenarios, and reproducible evidence cover the mandatory scope of the brief. The energy and demographic boundaries still apply. |

### Common-unit operational energy ledger

For a calibrated external scenario, choose one energy unit and supply `operational_energy_per_fuel_unit` and `operational_energy_per_inventory_unit` in that unit per source unit. Set a positive `operational_energy_reference` in the same unit. An infrastructure project can declare `construction_energy` in the common energy unit. Omission means zero separately modeled embodied energy. The ledger computes:

```text
Eflight = actual fuel consumed × energy per fuel unit
Estationary = Σ max(0, Energy requested − Energy unserved) × energy per inventory unit
Econstruction = Σ declared embodied energy of projects that completed
Etotal = Eflight + Estationary + Econstruction
Energy loss = Etotal / (Etotal + operational energy reference)
```

Stationary loads are the intended source of Energy-account demand. They can include settlement, station, or facility loads declared by the scenario. Enter construction energy as a separate increment only when it is outside that demand. Keep spacecraft fuel energy outside stationary load. Fuel already consumed on simulated departures, including empty flights, contributes through the flight term once. Delivered Energy, storage changes, unserved demand, and gross Energy generation are tracked separately and do not enter this sum as consumption. Embodied energy is recognized at completion, once per project, even if the project emits several production events. Partial construction work has no measured energy schedule. The supplement charges the energy loss once and adds no separate fuel penalty. Legacy, Expanded, planner selection, and flight-only historical supplement behavior retain their prior definitions.

The loss ratio is invariant to a common change of units. Its reference gives a half penalty at the reference consumption. The synthetic acceptance profile uses `--energy-per-fuel=1 --energy-per-inventory=1 --energy-reference=1000 --deprivation-half-life=10`. This is a declared accounting convention, not a physical calibration. Generated projects have no declared embodied energy. The exact infrastructure test exercises a nonzero construction term and checks that unserved stationary load and gross production are excluded. Use `kaggle/compliance_preflight.py SOURCE OUTPUT --energy-accounting` to reproduce the short Linux checks.

The final private Kaggle build passed the energy checks and completed final simulation in all four cases. These results validate the accounting on the submitted source and the stated synthetic configuration. [Final Linux acceptance results](ChronosNexus/benchmark-results/final-energy/acceptance.csv)

The [Civilization Objective audit](ChronosNexus/OBJECTIVE.md) documents the legacy and opt-in expanded models, the professor's objective coverage, and scoring assumptions.

The experimental `--balanced-priority` Phase 3 option compares fixed normalized security and service bands, using the expanded score to break ties. Legacy remains the default.

Enable the experimental security-priority policy with `--security-priority` in Phase 3 or `"objective_model": "security-priority"` in scenario JSON. It compares essential consumption coverage, colony critical shortages, and timely external service before breaking ties with the expanded score. The legacy objective remains the default.

The [computational budget and anytime planner](ChronosNexus/ANYTIME.md) describes the optional time and working-set controls, validated schedule prefixes, and separate forecast and simulation statuses.

The [extended civilization search](ChronosNexus/ANYTIME.md#extended-civilization-search) adds opt-in fixed and adaptive multistart search and recoverable checkpoints. The [original eight-hour Small experiment](ChronosNexus/benchmark-results/baselines/README.md) and the [matched repair measurements](ChronosNexus/benchmark-results/README.md#long-search-repair-evaluation) document search efficiency and solution quality. Existing benchmark modes remain available for comparison.

The [exact hybrid experiment](ChronosNexus/ANYTIME.md#exact-hybrid-for-small-instances) systematically combines spacecraft itineraries and construction portfolios on Small instances. Its certificates concern the enumerated decision menu.

The experimental [expanding itinerary master](ChronosNexus/ANYTIME.md#expanding-itinerary-master) persists generated itineraries and compatibility search progress. The welfare-priority policy can be evaluated independently of the search mode.

The budgeted Phase 3 benchmark can use `--indexed-initial` to reuse route-search storage during initial scheduling. The [sequential comparison](ChronosNexus/benchmark-results/README.md#initial-scheduling-scalability) reports assignment equivalence, throughput and memory for this experimental option.

## Abstract

Chronos Nexus is a C++20 simulator and anytime planner for allocating resources, scheduling spacecraft, selecting infrastructure, and recovering from disruptions in a directed galaxy network. It combines weighted shortest-path search, greedy allocation and scheduling, budget-constrained dynamic programming, and coordinated schedule reconstruction. The submission preflight returned validated nonempty plans and completed event simulation on all four dataset sizes on Kaggle Linux, including the million-route Extreme case. The experiments distinguish time-limited planning, final simulation, and historical baselines.

## Problem formulation

Given a directed network, initial inventories and their production and consumption rates, a fleet, requested missions, and a construction budget, the system produces resource transfers, ship assignments, and a construction plan. A discrete-event simulator evaluates those decisions against disruptions, stock levels, and actual ship availability.

Locations include planets, colonies, and stations. Each directed edge has an identity, distance, travel time, fuel requirement, cargo limit, risk, and reliability. Parallel edges remain distinct. Travel times are expressed in days at a reference speed and divided by the assigned ship's speed multiplier. Operating cost is route distance multiplied by the ship's cost per distance unit. Risk is an additive exposure index. Inventories are indexed by location and resource type, with independent capacity and production and consumption rates.

The implementation treats cargo as indivisible within a mission. A planned departure requires a ship at the origin with sufficient fuel and cargo capacity, an eligible route, and an arrival no later than the deadline. Execution additionally checks origin stock and actual ship state. Construction selection uses an integer budget and additive strategic value.

## System design

| Stage | Method |
|---|---|
| Routing | Dijkstra search minimizes a weighted sum of distance, fuel, reference travel time, risk, and a reliability penalty. Edges that are blocked or cannot carry the mission cargo are excluded. The result retains exact edge IDs and separate physical totals. |
| Resource allocation | Receivers are processed by priority. A search on the reversed graph finds the cheapest eligible supplier for each transfer. The logistics planner converts transfers into aid missions and can shorten their deadline using projected stock depletion. |
| Mission scheduling | Missions are considered by descending priority and then earliest deadline. The scheduler evaluates ships at the projected origin and updates the selected ship's projected state. The custom ranking balances normalized travel time, unused cargo capacity, and the fraction of tank capacity consumed, with weights 0.50, 0.35, and 0.15. When the weighted route yields no feasible assignment, the scheduler also tests minimum-fuel and minimum-time routes. |
| Infrastructure | A descending-budget 0/1 Knapsack recurrence selects projects under the construction budget. Scheduled construction completions can increase resource production. |
| Event simulation | A time-ordered queue processes disruptions, departures, and arrivals. The simulator validates exact routes before departure and attempts a new route if the planned route is infeasible. Ship location and availability follow actual arrivals. |

## Correctness and complexity

Dijkstra's early exit is valid for finite, nonnegative edge costs. The same argument applies to the first eligible supplier settled in the reversed graph. The allocation step respects each supplier's modeled surplus, and a local choice can consume the only supplier available to a later receiver. The scheduler applies feasibility checks to each assignment and uses a restricted route set and a greedy mission order. The simulator prevents overlapping flights by checking actual ship availability. Knapsack compares the value of including or excluding each project. Descending budget iteration prevents reuse of positive-cost projects, and each zero-cost project updates each state once.

Let **V** and **E** denote locations and edges, **M** missions, **P** projects, and **B** integer budget units.

| Component | Cost |
|---|---|
| Graph | O(V + E) storage. Edge lookup and update by ID take expected O(1) time. |
| Dijkstra | O((V + E) log(2 + E)) worst-case time and O(V + E) auxiliary space with lazy heap entries. Early termination can visit substantially fewer vertices. |
| Route-aware allocation | O(V + E) to construct the reversed graph, plus receiver sorting and at most one shortest-path query per transfer and one unsuccessful query per receiver. |
| Scheduling | O(M log M) for ordering, followed by up to three route queries per mission with local candidates and the corresponding ship checks. |
| Simulation | O(log A) per queue operation for A queued actions. Route repair adds up to three route queries per affected departure. |
| Infrastructure | O(PB) recurrence time and up to O(PB) reconstruction storage. The bound is pseudo-polynomial in the budget. |

The regression entry point checks route identity, capacity, fuel, overlapping departures, directed allocation, shortage prediction, inventory events, and Knapsack against exhaustive subset enumeration on a small instance.

## Historical raw benchmark diagnostic

The earlier benchmark modes report the following unnormalized diagnostic.

```text
10 × completed − 10 × failed − 5 × rejected + delivered
− ending shortage − unserved demand − waste
− 0.01 × transportation cost − risk + construction strategic value
```

Completed and failed missions are execution outcomes. Rejections occur during planning. Delivered cargo is the quantity accepted at destinations, ending shortage is the deficit against stock targets, and unserved demand accumulates when inventories are depleted. Waste includes overflow and cargo lost in flight. Construction contributes the assigned strategic value of selected projects.

The weights define an experimental trade-off. Mission completion, cargo delivery, and shortage reduction can all reflect the same shipment. Generated aid also changes the set of missions exposed to the rejection penalty. Population survival, economic growth, scientific progress, territorial expansion, energy use, and computational cost have no direct terms. Runtime, memory, and fuel are reported independently. The competition coefficients and evaluation procedure are unspecified.

## Findings and limitations

The recorded comparisons show higher delivered quantity for route-aware allocation on all three completed sizes and modest completion gains for the custom scheduler on medium and large. Conditional route repair reduced the number of route searches under paired closures while preserving the measured delivery and completion outcomes. Scheduling dominated the large run and was the stage at which extreme timed out. Detailed values, evidence, and run commands are in the [experimental evaluation](ChronosNexus/benchmark-results/README.md).

The scheduler can miss feasible routes outside its tested alternatives. Empty repositioning and refueling are outside the flight model. The event simulator can reassign pending work after spacecraft loss or route closure, and proactive scenario runs can schedule preventive deliveries after production changes. Planning uses conservative travel-time bounds and reliability-aware route selection. Coverage and fuel are proxies for population survival and energy use.

### Optional inventory-aware scheduling

The `inventory` mode reserves stock against nominal production, consumption, and committed deliveries. One append-only retry pass can recover rejected missions and test up to four alternative suppliers for an aid obligation. The `custom` mode remains the default. Use `inventory-uncached` to isolate the effect of route reuse.

Inventory-aware scheduling can improve timely service while increasing aggregate ending shortage when stock and ships are scarce. It does not protect a supplier's target stock as a hard reserve, revise previously accepted assignments, or recover every dependent chain in a single retry pass. Unexpected production cuts can invalidate nominal reservations. Subsequent optimization should evaluate completion, weighted timely fulfillment, ending shortages, and fuel together on fixed obligations.

The optional mode caches exact forward shortest-path results within one planning call. The key includes endpoints, cargo, and all route weights. The cache admits up to 12,288 entries with a combined 2 MiB limit on allocated path-vector payload. Container and entry overhead are separately bounded by the entry limit. Changes to graph topology, route availability, or risk invalidate the cache. Reverse supplier searches remain live because their eligible donors depend on current ship locations.

### Experimental solution improvement

The `phase2` mode improves a cached inventory-aware plan through bounded, dependency-aware local search. It evaluates changes to ship tails and the affected inventory accounts, including fuel and deadline constraints and guards against increases in forecast shortages. The [algorithm note](ChronosNexus/PHASE2.md) provides pseudocode, feasibility arguments, complexity, and limits. The [experimental evaluation](ChronosNexus/benchmark-results/README.md) gives the test evidence and reproduction commands.

## Build and reproduce

Use the [execution and recovery guide](ChronosNexus/RUNNING.md) for the four benchmark configurations, metric interpretation, and Windows and Kaggle recovery. The [Visual Studio build and troubleshooting guide](ChronosNexus/BUILD.md) covers Release x64 and regression testing.

### External JSON scenarios

Open `ChronosNexus/ChronosNexus.slnx` in Visual Studio and select **Release | x64**. In **ChronosNexus > Properties > Configuration Properties > Debugging**, set **Working Directory** to `$(ProjectDir)` and **Command Arguments** to the following, then press **Ctrl+F5**.

```text
--scenario-file "$(ProjectDir)examples\scenario.json" --output "$(TargetDir)scenario-result.json"
```

Use the [example scenario](ChronosNexus/ChronosNexus/examples/scenario.json) as a template. Set `"version": 1` and provide `budget` and the `locations`, `routes`, `inventory`, `spacecraft`, and `missions` arrays. The horizon defaults to 30 simulation days. `projects` and `events` are optional. Routes are directed. Every input mission needs a matching resource account at both endpoints. Mark both donor and recipient inventory accounts with `"aid": true` to allow automatic aid proposals for that resource.

Distances, fuel, cargo, and operating costs use the scenario's consistent units. Time is measured in simulation days, production and consumption in resource units per day, and construction cost and budget in whole credits. Supported resource names are `food`, `water`, `energy`, `fuel`, `medicine`, `rare_minerals`, and `construction_materials`. The simulator accepts `route_blocked`, `wormhole_collapse`, `pirate_blockade`, `route_risk_increase`, `ship_destroyed`, `ship_failure`, and `production_decrease`. A production decrease can be marked `"announced": true` to include it in the forecast. Construction projects can increase food production.

The JSON mode uses the existing civilization planner with the balanced objective profile. The result's `planned` section reports proposed allocations, committed assignments and route IDs, selected construction, and a nominal forecast. The `simulation` section reports realized deliveries, mission status, resource outcomes, and aggregate costs and replanning. A planning rejection appears in `rejected_mission_ids`. Its simulator status may remain pending. Realized route traces are unavailable from the simulator. The output file is written to the build directory in the Visual Studio example above. Successful runs produce the report file without printing a console summary.

### Dynamic replanning

The simulator repairs pending assignments after a spacecraft becomes unavailable or an exact route edge closes. A route delay can also invalidate later bookings on the same spacecraft. When an `urgent_mission` or `emergency_medical_request` event arrives, its nested `mission` uses the same fields as an input mission and becomes eligible at the event time. Mission IDs are unique across initial and urgent missions. Medical requests must carry medicine.

The simulator keeps pending actions indexed separately from completed and in-flight missions. For each invalidated assignment or new request, it checks local spacecraft slots, reserved fuel, and the two affected resource accounts. Candidates compete over the existing weighted, minimum-fuel, and minimum-time paths. Fixed bookings keep their departure time, route, and spacecraft when feasible. A successful repair reserves cargo and storage over time before the new departure is queued. This is a bounded heuristic. It can miss feasible alternatives that require an empty repositioning trip, a different path from the three searches, or moving an unrelated booking. A later event can invalidate a successful repair.

A spacecraft event scans the pending list. A route event additionally checks each pending path for its exact route ID. For one repair attempt with `P` pending bookings, sorting ship bookings takes at most `O(P log P)`. The attempt measures existing booked paths, makes at most three shortest-path searches, and checks a bounded number of departure times per compatible slot against the affected inventory timelines. It does not regenerate the civilization plan.

In the Visual Studio JSON command above, replace `examples\scenario.json` with `examples\replanning.json` and the output name with `replanning-result.json`. Inspect `simulation.replanning_decisions` for the triggering event, previous assignment, and replacement. A null replacement means recovery found no feasible assignment. Compare with `simulation.missions` for the final outcome.

### Proactive shortage prediction

JSON scenarios forecast each resource balance to the specified horizon. The inventory timeline applies production and consumption between scheduled and in-flight deliveries, departures, announced production changes, and selected infrastructure completions. With constant net consumption, depletion occurs after `stock / (consumption - production)` days. A delivery that arrives exactly as stock would reach zero can cover demand without a gap. Ending shortage measures stock below target at the horizon. The forecast also reports unmet demand or planned cargo withdrawals during the horizon.

When a forecast finds depletion, the simulator uses the existing recovery planner to find deliveries due strictly before that time. A priority queue orders all eligible suppliers by projected surplus and then by location ID. The planner checks spacecraft availability, cargo and route capacity, fuel, deadlines, storage, reservations, and donor security. It searches for cargo that fits the selected route and spacecraft, reducing the quantity when inventory constraints require it. A delivery must improve the recipient forecast. After accepting it, the planner reserves the delivery, recalculates the remaining need, and updates only the selected supplier's priority. Suppliers can contribute repeatedly while they have surplus and a feasible spacecraft slot. The search stops when the forecast clears or no remaining candidate can improve it. Each accepted trip uses a distinct slot for this destination and consumes surplus, so no supplier or mission count limit is needed.

A production event refreshes forecasts for the changed accounts. Scheduled deliveries already count toward the forecast and reduce the remaining need. The planner retains the existing weighted, minimum-fuel, and minimum-time route searches and the existing departure-time candidates. It can miss feasible plans that need a different route, an empty repositioning leg, or moving an existing booking. Historical benchmark modes retain their existing configuration.

For an account with `K` inventory events, building its ordered timeline takes `O(K log K)` time and `O(K)` space. A forecast sweeps that timeline in `O(K)` time. The simulator collects pending and in-flight inventory entries once per checkpoint. For an at-risk account with `D` eligible suppliers and `M` accepted deliveries, donor queue operations cost `O((D + M) log(D + 1))` time and `O(D)` space. Each acceptance adds at most one new supplier evaluation, so there are at most `D + M` replanner calls. Each call checks spacecraft bookings and runs up to six shortest-path searches using the requested and minimum meaningful cargo quantities. When a trial cannot carry its full quantity, bisection requires `O(log(U / ε))` inventory checks per candidate departure, where `U` is the cargo upper bound and `ε` is the precision derived from the scale of the account balances.

Run the [shortage example](ChronosNexus/ChronosNexus/examples/shortage.json) with `--scenario-file "$(ProjectDir)examples\shortage.json" --output "$(TargetDir)shortage-result.json"`. Inspect `planned.forecast.shortage_prediction` for the nominal forecast and `simulation.shortage_prediction` for forecasts and preventive decisions during the actual simulation. Each decision includes before and after projections and the assignment, if feasible. The example starts with the specification’s 10,000 food units and net consumption of 400 units/day, for a day-25 depletion forecast before intervention.

### Route uncertainty

JSON routes use `travel_time` for expected travel time at reference speed. Optional `travel_time_min` and `travel_time_max` default to that time. Bounds must be nonnegative and enclose the expected time. Supply either `reliability` or `failure_probability`, both in `[0, 1]`. The default is reliability 1. Routes with certain failure are excluded. The `risk` field remains independent.

Path times add across edges. The existing time weight uses the upper bound, and the existing reliability weight penalizes the sum of edge failure probabilities. Under independent failures, the exported route reliability is the product of edge reliabilities. It is separate from the existing additive risk score. The scheduler and the replanner divide the upper travel time by spacecraft speed when checking deadlines and reserving spacecraft and cargo. The simulator follows the same conservative timing and handles disruptions through events. It does not sample travel times or generate random failures.

JSON flight records report estimated earliest, expected, and latest arrivals, route reliability, failure probability, and risk. `scheduled_arrival` is the conservative time used by the plan. The upper-bound deadline guarantee applies while travel stays within the supplied bounds and the route and other resources remain available. This policy can reject a mission that would meet its deadline in faster realizations. The change adds constant work per edge and preserves the asymptotic costs of route search, scheduling, and replanning.

### Cost-aware civilization planning

The JSON workflow and `phase3` rank candidate missions by cargo-weighted priority and importance and include operating cost and spacecraft reliability when comparing feasible assignments. If importance is declared, the planner also evaluates a priority-first candidate. The local improver can replace a terminal booking with a rejected mission and a feasible successor. Each move rechecks ship state and affected inventory accounts. The civilization planner evaluates the resulting complete candidates using the existing objective.

Aid proposals use the priority-ordered receiver allocator by default. The alternative ranking is experimental and can be selected with `"experimental_allocator": true` in scenario JSON or `--experimental-allocator` after the benchmark mode. The downstream scheduler checks shipment capacity, inventory, and deadlines. A risk increase can trigger a targeted route comparison.

The realized civilization score includes initial missions and every external urgent request activated within the horizon. Failed requests receive zero service credit. Aid and preventive supply missions affect inventory and operating costs without expanding the service obligation set. The nominal forecast uses the initial obligations. When an urgent request cannot use spare capacity, the replanner can compare replacing a terminal booking against retaining it. Both sides use the same objective and obligations known at event time, including shared projected bookings, inventory, construction, and incurred costs. A replacement must pass inventory, spacecraft, and upper-bound deadline checks and strictly improve the forecast score. The comparison assumes other reservations execute as planned, so its improvement applies to the event-time forecast.

An urgent request that fits spare capacity needs one recovery search. Otherwise, the simulator identifies terminal bookings in `O(P log S)` time for `P` pending bookings and `S` spacecraft and can try at most one terminal booking per spacecraft. It builds the common forecast once when a feasible replacement is found. Later trials replay only the changed inventory accounts, while scoring scans the known obligations and critical resource outcomes. Working storage is linear in the number of accounts, timeline entries, bookings, and obligations, plus the existing route-search workspace.

The experimental allocator's scarcity regressions were traced to the proposal stage. An earlier allocation to cheaper recipients could leave too little proposed cargo for a critical colony, even when the later scheduler found the original spacecraft and route. The scheduler reserves the amounts in the proposals, which limits what it can recover by switching suppliers. The default uses the priority-ordered allocator while ship-aware proposal feasibility and critical-demand protection remain topics for further evaluation.

### Experimental feasibility-aware allocation

Select the new mode with `"feasibility_aware_allocator": true` in JSON or `--feasibility-aware-allocator` in Phase 3. Phase 3 first schedules the fixed obligations and selects construction. The aid pass builds stock timelines from the resulting bookings and known production changes. It considers critical colony shortages first, then other essential resources, depletion time, and priority. Donors must have projected surplus and a spacecraft that can reach their location through current bookings. The existing recovery planner tests the routes, spacecraft, amounts, and departure times. Only a feasible partial or full shipment commits to the trial timeline. A failed probe leaves inventory and spacecraft bookings available to the rest of the pass.

The planner replays the augmented candidate once and retains it only if every committed shipment arrives in full by its deadline and the existing objective improves. This protects the fixed obligations under the nominal event stream. Unexpected disruptions use the existing targeted repair. The aid pass does not displace fixed bookings or rerun its allocation after every event.

Within the aid pass, validated spacecraft tails are indexed by location. A non-loop shipment cannot precede a fixed booking because the fixed booking starts where the previous leg leaves the ship. An inserted shipment would move it to a different location. The original feasibility checks therefore admit only tail insertions for this pass. The index projects each existing itinerary once and appends only the newly accepted leg on the affected ship. It keeps the old ship iteration order for deterministic quantity and tie handling. The index lives only inside the day-zero transaction, where the graph, clock, and original bookings are fixed. The runtime replanner uses its original event-time validation logic. Use `--legacy-aid-search` with `--feasibility-aware-allocator` to reproduce the previous full-ship search.

The separate `--reverse-aid-bounds` experiment uses one reverse minimum-time tree per processed recipient account that has a candidate carrier. Reversed arcs represent available directed routes and use the upper travel times. The search relaxes cargo, fuel, and inventory constraints, which can only make the shortest time more optimistic. For a projected spacecraft tail, its availability plus the bound divided by its speed is a lower bound on arrival. A donor probe is skipped only when every eligible carrier misses the deadline by that bound or has no path in the relaxed graph. Bounds are rounded conservatively and live only within the immutable day-zero graph snapshot. The actual weighted searches and feasibility checks still decide all surviving proposals.

For a graph with `V` locations and `E` arcs, the reverse adjacency takes `O(V + E)` time and space. A lazy-heap reverse tree has worst-case time `O((V + E) log(V + E))` and workspace `O(V + E)`. Only the active recipient's tree is retained. The full worst case includes one tree per processed account in addition to the existing donor and weighted-search work. Recipients with no candidate carrier need no tree. Small or easy cases may pay for a tree without avoiding any weighted searches.

For `A` inventory accounts and `K` timeline changes, building the starting projections takes up to `O(A + K log K)` time and `O(A + K)` space. For each recipient, screening donors scans the relevant accounts and timelines, then orders eligible donors by surplus. A failed donor probe retires that donor for this recipient. A success reduces the projected deficit and consumes a feasible spacecraft slot, so the donor can be reconsidered only while further physical progress is possible. Worst-case time adds a donor scan for each recipient, the sum of recovery probe costs, and one nominal replay. Each recovery probe checks pending bookings, uses the existing weighted route searches, and can bisect cargo to the existing numerical precision. The route and departure-time heuristics can miss feasible combinations, and the final replay can reject the whole batch when a smaller batch would improve the score.

See [decision regressions](ChronosNexus/ChronosNexus/tests/Test-DecisionMaking.ps1) for controlled comparisons of the old and new executables. The script takes `-Executable` and optionally `-Baseline` and reports JSON engine time and the observed process peak. The in-process suite is available through `--self-test`. The [fixture results](ChronosNexus/benchmark-results/decision-making-fixtures.csv) and [paired Phase 3 benchmark results](ChronosNexus/benchmark-results/decision-making-benchmarks.csv) record the measured quality and execution costs.

## Project structure

The Visual Studio solution and benchmark runner are in `ChronosNexus/`. The C++ project is in `ChronosNexus/ChronosNexus/`.

| Location | Responsibility |
|---|---|
| `main.cpp` | Dispatches the demonstration, benchmarks, regression tests, and external scenario mode. |
| `models/`, `graph/` | Domain records and the directed weighted graph. |
| `algorithms/`, `simulation/` | Planning algorithms and discrete-event execution. |
| `benchmarks/` | Benchmark orchestration, deterministic dataset generation, and measurement and reporting utilities. |
| `tests/` | Regression suites for routing, simulation, allocation, inventory, scheduling, construction, and plan improvement. |
| `examples/` | Console demonstrations and an example JSON scenario. |
| `scenario/` | Validates external scenarios and exports plans and simulation outcomes. |
| `ChronosNexus/benchmark-results/` | Archived CSV evidence and regression summaries. New runs default to the ignored `runs/` subdirectory. |

## Experimental civilization objective

The `phase3` mode compares a bounded set of joint logistics and construction plans. The earlier modes remain available, and `custom` remains the default. The historical civilization score is retained for continuity. Its raw terms combine unlike scales and can reward the same shipment through completion, delivery, and a smaller shortage. Phase 1's scarce-fleet test illustrates the disconnect. Timely fulfillment improved while ending shortage rose. Phase 2 also increased realized shortage by 36 units on the small continuity seed despite its nominal guard.

For a nonnegative quantity `x` and fixed scenario reference `r`, define `p(x,r) = x / (x + max(1,r))`. The objective uses the following dimensionless components.

| Component | Definition |
|---|---|
| Security `S` | One minus the mean of normalized ending shortage and cumulative unserved demand. References are initial stock targets and horizon consumption, respectively. |
| Critical security `K` | The same calculation restricted to colony food and medicine. This is a resource-stability proxy. It does not estimate survival or population change. If no colonies exist, use overall security. |
| Service `F` | Priority-weighted accepted input cargo delivered by its deadline divided by priority-weighted requested input cargo. All original requests remain in the denominator. Generated aid enters through the inventory consequences; all-obligation fulfillment is also reported separately. |
| Infrastructure `I` | Selected strategic value divided by the total nonnegative strategic value of the offered projects. Production impacts are simulated separately; strategic value is treated as a proxy for other benefits. |
| Operational penalty `O` | Mean of normalized transport credits, fuel, and construction spending. References are one credit and one fuel unit per requested input cargo unit, and the construction budget, respectively. |
| Waste and risk `W, R` | Normalized waste and additive route risk with references of requested cargo plus horizon consumption, and one exposure unit per input mission, respectively. |

The balanced score is `30S + 25K + 20F + 5I − 10O − 5W − 5R`. Security receives 55 of 100 weight points to emphasize the project's resource-security objective. The critical slice gives essential colony stocks additional emphasis. Service receives 20 points, construction strategic value receives five, and the remaining points penalize operations, waste, and exposure. These are policy preferences with fixed reference scales, and the official competition coefficients remain unknown. The security profile uses `35,35,10,5,5,5,5`, while the service profile uses `20,15,40,5,10,5,5`. Custom coefficients can be supplied as seven nonnegative values with `--objective=` and are normalized to sum to 100. Zero-denominator service and infrastructure components contribute zero.

### Submission scoring

**Planning policy.** Protected welfare compares plans lexicographically by lower critical unmet consumption, lower critical ending shortage, higher population-weighted essential coverage, higher urgent service, higher external service, and finally higher Expanded Balanced score. Finite coordinates with magnitude below \(10^{15}\) are rounded to nine decimal places for comparison. This ordering protects critical outcomes before trading off service and operating costs. The benchmark's default profile is already `balanced`. Explicitly passing `--objective=balanced` selects the same profile.

**Normalization.** For finite nonnegative outcomes, define bounded loss as `b(x,r) = x / (x + max(1,r))`. A loss equal to its effective reference yields 0.5. Expanded and Supplemental handle nonpositive losses as zero and positive infinity or NaN as one. Let `C` be total external cargo requested, `N` the number of external obligations, `D` the horizon times the sum of initial consumption rates, `S0` the sum of initial stock targets, and `B` the construction budget. Critical references restrict `D` and `S0` to colony Food and Medicine. Activated external urgent requests enter the realized obligation set. Generated aid and preventive deliveries affect inventory and operating outcomes while leaving the external service denominator fixed by the obligations. Cargo-based transport and fuel references are scenario scales. They do not convert transport or fuel into physical cargo units.

**Legacy Balanced.** The exact formula is `30G + 25Gc + 20M + 5I − 10O − 5W − 5R`. General security `G = 1 − (b(ending shortage,S0) + b(unserved,D))/2`. Critical security `Gc` uses the critical outcomes and references and falls back to `G` if there are no colonies. `M` is capped timely delivered cargo divided by requested cargo, with both weighted by `max(0, priority)`. `I` is selected strategic value divided by the sum of nonnegative strategic values of all offered projects. A zero denominator gives zero for either benefit. `O = (b(transport,C) + b(fuel,C) + b(construction cost,B))/3`, `W = b(waste,C+D)`, and `R = b(risk,N)`. Security and critical security deliberately overlap to protect essential colony stocks. Legacy remains a historical cross-score.

**Expanded Balanced.** Let `A` be the applicable coordinates below. Expanded reports `100 × sum(w × clip(v,0,1) for A) / sum(w for A)`.

| Coordinate `v` | Weight | Definition |
|---|---:|---|
| Essential coverage | 20 | One minus the population-weighted mean of clipped unmet-demand fractions for Food and Medicine. A site's population weight is divided equally across its applicable essential accounts. |
| Resource security | 25 | One minus the weighted mean of clipped ending-shortage/target fractions and unmet-demand fractions outside the population coverage term. Applicable account terms use weight `1 + ln(1 + max(0, account priority))`. |
| Timely external service | 25 | Capped timely delivered cargo divided by requested cargo, weighted on both sides by `max(1, priority)`. |
| Economic, research, colony appraisals | 4 each | For each dimension, selected appraisal divided by total appraisal of individually eligible proposed projects. Rescaling both by the catalog maximum leaves the ratio unchanged. |
| Transport and fuel efficiency | 5 each | `1 − b(transport,C)` and `1 − b(fuel,C)`. |
| Waste and construction efficiency | 4 | `1 − (b(waste,C+D) + b(selected project cost,B))/2`. |
| Risk efficiency | 4 | `1 − b(risk,N)`. |

Each account's demand reference is its initial rate times the horizon. Missing account outcomes incur full loss on that account's applicable terms. Projects are eligible when proposed and individually within the horizon and budget. An invalid, duplicate, or over-budget selection scores zero. Remove inapplicable coverage, security, service, and development coordinates from both sums. The four efficiency coordinates always apply. The denominator is 100 with all terms active and 88 when only the development terms are absent. This keeps the score on a common numerical scale while changing its effective weights, so compare results within matched scenarios. The balanced profile allocates 70 weight points to coverage, resource security, and service when all terms apply. Logarithmic account priority limits the influence of unusually large priorities. Development appraisals represent scenario-declared benefits.

**Realized Supplemental report.** Its pre-energy score is:

```text
U = 35P + 25Gexpanded + 10Economic + 10Science + 5Expansion + 15Mi
    − 5 b(transport,C) − 3 b(waste,C+D) − 5 Fi − 4 b(risk,N)
```

`P` averages one minus the worst clipped unmet/requested fraction across modeled Food, Water, and Medicine accounts, weighted by initial site population. Sites without modeled essential demand are excluded. Development uses the Expanded catalog references and counts completed projects, prorating each project's contribution by the fraction of the horizon after completion. `Mi` weights timely cargo for external obligations due within the horizon by `max(1, priority) × (1 + max(0, importance))`. `Fi` is the share of those mission weights classified as failed, without multiplying by cargo. With no applicable denominator, service defaults to one and failure to zero. An execution failure can lose service credit and incur the separate penalty.

The supplement assigns 60 benefit points to survival and security, 25 to development, and 15 to service. With a modeled population but without calibrated energy, present the conditional interval `[U−3, U]`. This interval covers energy alone. With a scenario mortality hazard and calibrated energy, the separate modeled score is `U + 35 × (expected cohort survival rate − P) − 3 × energy loss`. The loss function depends on the declared energy scope. The survival model estimates outcomes under stated assumptions. Observed survival and independently measured economic, scientific, and territorial growth are unavailable. [Energy ledger and normalization](#common-unit-operational-energy-ledger)

**Budget-relative Experimental Overall Score.** Compute this offline for completed realized runs, alongside the historical overall score. Use the same scenario, event stream, budget definitions, and hardware for algorithm comparisons. Report budget compliance independently and leave the realized composite unavailable when simulation is incomplete or its required inputs are missing.

```text
Q = (Legacy general security + Legacy critical security
     + Expanded timely external service + Legacy infrastructure attainment) / 4
Rops = (Expanded transport + fuel + waste + risk + construction penalties) / 5
OverallBudget = 1.0 Q − 0.05 (process wall seconds / assigned wall seconds)
                     − 0.05 (peak process resident bytes / assigned memory bytes)
                     − 0.10 Rops
```

Use externally measured elapsed time from process launch through exit and the reported peak resident memory (RSS on Linux, peak working set on Windows). Record the exact time and memory limits, using 1,024 MiB = 1,073,741,824 bytes for the submission preflight. Ratios are unclipped. A full budget of either resource costs 0.05 score units. This makes computational effort visible at each tested duration. The quality term excludes operating penalties because those enter through `Rops`. It remains narrower than the professor's full objective, so present raw quality outcomes and the Supplemental report alongside it.

The executable's historical overall output keeps its 28,800-second time reference, engine timing at evaluation, and 1,024 MiB memory reference. A resumed run's historical overall adds saved engine time and uses the current process peak. For an offline comparison spanning multiple invocations, use the total measured process wall time and maximum measured process peak over all segments under a common declared budget. A missing measurement leaves that comparison unavailable. The historical values and optimizer behavior are preserved. The professor's coefficients are unspecified. [Objective implementation](ChronosNexus/ChronosNexus/algorithms/CivilizationObjective.cpp) and [historical overall implementation](ChronosNexus/ChronosNexus/algorithms/CivilizationPlanner.cpp).

When an archived log contains the historical composite but lacks its component values, recover the quality-minus-operations subtotal by adding back the historical time and memory deductions. Then subtract the new budget-relative deductions. If the historical peak and assigned memory reference are both 1,024 MiB for normalization and the same peak measurement is used, the memory correction cancels. For a single run, the resulting calculation is `OverallBudget ≈ historical overall + 0.05 × engine seconds / 28800 − 0.05 × measured wall seconds / assigned wall seconds`. The approximation applies when only the later engine timing sample is available.

#### Sensitivity on saved experiments

Rescoring the same Medium scarcity Legacy solution gives 50.60 under Balanced, 64.40 under Security, and 34.03 under Service. Those are differences in evaluation of one fixed solution. In the separate matched 5-second Expanded scarcity runs, Security, Balanced, and Service completed 0, 32, and 50 missions respectively, all with a critical ending shortage of 350. Fuel was 0, 1,271.08, and 1,966.92. These results support keeping the explicit critical-security ordering and using Balanced to report the wider trade-off. [Legacy study](ChronosNexus/benchmark-results/objective-study.csv) and [matched profile study](ChronosNexus/benchmark-results/security-priority-small-medium.csv).

| Saved short Linux case | Historical overall | Budget-relative overall | Budget-relative, both compute coefficients doubled |
|---|---:|---:|---:|
| Small | 0.78196 | 0.74571 | 0.70801 |
| Medium | 0.73819 | 0.70034 | 0.66072 |
| Large | 0.76983 | 0.73087 | 0.68715 |
| Extreme | 0.66842 | 0.63379 | 0.55998 |

These offline recomputations hold the quality and operational contributions fixed. They are approximate because the logged engine metrics were sampled slightly later than the historical overall evaluation. On Extreme, the time deduction increased from approximately 0.000072 at the historical reference to 0.0347 with the assigned budget. In four previously saved matched routing-cache pairs, neither budget-relative normalization nor doubled compute coefficients changed the winner within a pair. The evidence supports using the assigned budget as the reference and retaining the existing coefficients. The four sizes are distinct workloads, so their rows are diagnostic examples rather than a comparative ranking. [Linux measurements](ChronosNexus/benchmark-results/linux-compliance/summary.json) and [routing-cache study](ChronosNexus/benchmark-results/selective-routing/README.md).

Changing Supplemental weights also changes apparent priorities. Moving 10 benefit points from the coverage proxy to timely service changed the pre-energy scores from 83.40 to 78.26 on Small, 79.07 to 70.11 on Medium, 84.12 to 77.51 on Large, and 81.75 to 72.56 on Extreme. No plan changed. Keep the published supplemental weights and interpret them with the underlying outcome measures. [Linux evaluation](ChronosNexus/benchmark-results/linux-compliance/README.md).

### Planning heuristic

```text
seed ← cached inventory-aware schedule on fixed obligations
standard construction ← budgeted strategic-value Knapsack
targeted construction ← Knapsack with projected production-deficit bonuses
propose the seed with standard construction and with no construction
propose the Phase 2 local-search result with standard construction
for standard and targeted construction:
    reprioritize obligations using projected inventory and construction timing
    shortlist alternate donors for up to 24 aid obligations
    generate a feasible schedule with one of the existing ship rankings
simulate each candidate with committed construction and without surprise events
discard candidates with nominal execution failures, clipped cargo, or late deliveries
select the feasible candidate with the greatest civilization score
```

Fixed obligations retain their identities, destinations, quantities and deadlines. Their original priorities define the evaluator. A candidate can change solver priorities, suppliers, and ship choices. Nominal replay includes committed construction and can receive explicitly announced production cuts. The benchmark passes no future disruption events to the planner. Unexpected route or production changes are supplied to the final simulation and remain outside this phase's planning model. The simulator enforces the physical and stock conditions, and Knapsack bounds construction spending. If no candidate passes, the planner can return an empty feasible plan and all obligations remain unserved for scoring.

The original techniques are Dijkstra, greedy scheduling, 0/1 Knapsack, and event simulation. The Phase 3 contribution is the fixed-denominator score, deficit-based construction and supplier proposals, and joint selection by replay using known production completions. The heuristic tests five joint candidates and at most one empty fallback. With scheduler cost `A`, local-search cost `L`, nominal replay cost `E`, shortest-path query cost `D`, and `P` projects and budget `B`, additional planning time is bounded by `O(2A + L + 6E + 48D + PB)`, plus inventory indexing, obligation sorting, and project lookup. The candidates are evaluated sequentially. Storage holds a bounded number of schedules and inventory/graph snapshots, plus the existing scheduler, search, and Knapsack workspace.

Benchmarks can opt into size-aware routing reuse with `--candidate-route-cache`. It enables exact shortest-path reuse for timed Small search and fixed-work Medium planning. All other configurations use the regular routing path. The cache keys include graph revision and query inputs. The selected path table has a 2 MiB accounting cap. The experimental `=paths`, `=constrained`, `=bounds`, and `=all` forms isolate cache components under the same Large and Extreme guard. `TOTAL_ROUTING_WORK` reports actual expanded states and examined arcs across candidates. Its constrained counts are subsets of the totals. `CANDIDATE_ROUTE_CACHE` reports hit/miss pairs for paths, constrained alternatives, and reverse bounds, followed by the sum of table peak byte charges. Equal wall-clock budgets can yield different explored candidates even when cache hits return identical routes. See the [selective routing study](ChronosNexus/benchmark-results/selective-routing/README.md) for methodology and measured results.

The proposal budget can miss better supplier combinations, time-phased transport, or construction portfolios. Candidate generation uses approximate deficit priorities and the existing freight planner. The final nominal replay checks timed construction effects exactly as the simulator models them. The [benchmark evaluation](ChronosNexus/benchmark-results/README.md) reports sensitivity and realized outcomes.

## Submission requirements check

The original specification controls this check. Tracker items CN-001 through CN-018 correspond to the 18 core requirements. The tracker splits wider specification details into separate tasks, so its status cells are not used as a substitute for program evidence.

| ID | Requirement | Delivery status and evidence |
|---|---|---|
| CN-001 | Large weighted dynamic graph | Verified. Directed graph, route lookup and revision updates, including the one-million-edge run. |
| CN-002 | Model major entities | Verified at core-model level. The scenario generator and JSON reader use planets, colonies, stations, spacecraft, resources, routes, missions and events. |
| CN-003 | Efficient routing | Verified. Weighted Dijkstra, indexed workspace and exact initial pruning. |
| CN-004 | Multiple route objectives | Verified. Distance, fuel, time, risk and reliability enter weighted route selection. |
| CN-005 | Allocate limited resources | Verified. Greedy proposals and feasibility-aware aid account for competing receivers, donors and booked capacity. |
| CN-006 | Constrained scheduling | Verified. Inventory reservations, capacity, fuel, availability and deadlines are checked at construction and replay. |
| CN-007 | Budgeted infrastructure | Verified. Knapsack, feasible candidate portfolios and construction events. Extreme returned before this phase. |
| CN-008 | Dynamic routes, resources, spacecraft and missions | Route, spacecraft, production, urgency and construction events are supported. JSON also supports colony discovery with local accounts and connecting routes, additive population events, and temporary production outages. |
| CN-009 | Detect invalid decisions | Verified on route closure, risk escalation and spacecraft outage cases. |
| CN-010 | Replan affected decisions | Verified by targeted recovery and end-to-end event runs. The benchmark CSV includes measured replanning times. |
| CN-011 | Forecast and prevent shortages | Verified by deterministic shortage fixtures and scenario export. The ordinary dataset benchmark and the proactive JSON path use distinct simulation configurations. |
| CN-012 | Account for uncertainty | Verified for conservative travel ranges and reliability-aware route choices. Simulation does not estimate survival through stochastic mortality. |
| CN-013 | At least three algorithmic techniques | Verified. Dijkstra, greedy optimization, Knapsack dynamic programming and local search. |
| CN-014 | Team-designed or substantially modified algorithm | Implemented and tested. Inventory-aware multi-criteria scheduling and coordinated shortage recovery combine original project logic with standard algorithms. |
| CN-015 | Time and space analysis | Documented throughout this README and the linked algorithm reports. |
| CN-016 | Experiments at increasing scale | Verified at all four dimensions. Extreme evidence is a complete replay of a validated partial plan. |
| CN-017 | Search-space reduction | Verified on matched work. Earlier experiments quantify exact prechecks and route-search reductions. |
| CN-018 | Solution under a computational budget | Fully implemented. The original requirement is “Produce a solution within a predefined computational time and memory budget.” The final private Linux run verified all four sizes, with measured wall times of 5.06, 9.08, 23.39, and 41.39 seconds, and peaks of 29.5, 36.1, 96.9, and 801.2 MiB. Each case produced a validated incumbent and completed event simulation. |

The simulator can report expected population survival under an explicit scenario hazard and the legacy consumption-coverage proxy alongside it. Observed survival remains unavailable. The JSON report distinguishes candidate evaluations, instrumented routing expansions and local pruning rates. A global unique-state count and a global search-space reduction percentage remain unavailable. No official competition scoring coefficients are assumed.

### Completion effects and demographic accounting

External JSON scenarios can declare `population_impact` on a construction project as an additive expected entrant count applied once at completion. `energy_supplied_per_day` adds production to an existing Energy account at completion. It is an alternative to declaring an Energy production effect in the project's resource array. Gross facility energy generated is integrated over realized time and is distinct from energy consumed or stored. A production cut or outage reduces realized generation.

`population_increase` adds `population_added` at the event time. `new_colony_discovered` introduces a fresh location ID with optional population, local inventory and directed links to existing locations. The topology becomes available during simulation. Initial input missions and their endpoints are fixed. `resource_unavailable` suspends all local production of the specified resource for `duration` days. Stock already held and inbound deliveries remain usable. Overlapping suspensions keep production at zero until the last active window ends. Production changes during the suspension modify the rate restored when it ends.

The optional `deprivation_mortality_per_day` is a scenario parameter, measured per equivalent day of complete deprivation. For each of Food, Water and Medicine with fixed positive demand rate `c`, an increment of unserved quantity `u` contributes `u/c` days of exposure. With combined exposure increment `d` and scenario hazard `h`, the expected living cohort is multiplied by `exp(-h*d)` before entrants are added. The reported rate divides expected survivors by initial population plus entrants. Multiplicative survival updates compose over arbitrary event partitions, so entrants inherit exposure only after arrival. The model assumes additive hazards and fixed institutional inventory demand. It does not feed deaths or arrivals back into demand, infer exposure for unmodeled accounts, or measure observed mortality. Without a declared hazard the estimate is null.

Flight-only scenarios retain the historical bounded loss with the energy reference floored at one. The common-unit ledger uses the positive reference as declared so scaling all energy quantities and the reference by the same factor leaves the loss unchanged. Both scopes retain the published supplemental weights and use one energy penalty. The declared conversions and hazard need domain calibration before physical interpretation.

### Correctness, costs, and metric scope

Each inventory account advances once to the time of each relevant state change before the new rate applies. The recurrence clips inventory to its storage interval, with deficits and overflow accumulated separately. A reported construction completion is keyed by project ID, so a portfolio with multiple production effects adds its population impact once. Each outage inserts one restoration action and tracks its end in the affected account's ordered set. The forecast applies known restoration and committed rate changes, while unannounced future outages enter only when activated.

For `A` resource accounts and `L` demographic locations, final aggregation takes expected O(A + L) time and O(A + L) result storage. An ordinary population or construction event advances only the affected location's accounts, with O(k) time for its `k` accounts. An outage update costs O(log Q + log O) for a queue of size `Q` and `O` outstanding end times for its account, plus the existing targeted forecast/repair work. Installing a discovered vertex and its links and accounts is expected O(k + r) after a mutable graph exists. The first graph mutation copies O(V + E) time and space. The added persistent state is O(L + U + D), where `U` is the number of outstanding outages and `D` is discovered graph and inventory data. Legacy inputs with no demographic events or hazard allocate no initial cohort map. Average hash-container costs assume ordinary hashing. The algorithm makes no distributional runtime claim for the heuristic repair workload.

| Major search stage | Best-case work | Worst-case work and storage |
|---|---|---|
| Weighted route query | O(1) at the starting destination with a prepared workspace | O((V + E) log(2 + E)) time and O(V + E) auxiliary space. |
| Greedy scheduling | An empty mission list requires no route search. A failed static precheck can skip all routing for an individual mission. | O(M log M) to order M missions, plus the sum of route queries, carrier checks and inventory reservation work. A carrier scan costs O(S) checks for S eligible carriers. Bookings and timelines are stored in addition to the routing workspace. |
| Budgeted construction | O(P + B) when no eligible project enters the recurrence, including input validation and array initialization | O(P + B + PB) time and space including project indexing, budget arrays, and persistent reconstruction records. |
| Coordinated and anytime search | Empty or exhausted neighborhoods require no candidate replay. | With C visited candidates, add the sum of their construction, route-query, reservation and replay costs. For an operator visiting W insertion windows, charge all W trials, including infeasible trials. Only current plans, bounded history and itinerary pools, and active trial workspaces are retained. The time budget is cooperative and makes no polynomial guarantee for solving the complete optimization problem. |

Feasibility of an accepted plan is checked by replay under the declared planning inputs. Realized unexpected events can subsequently invalidate bookings. Dijkstra uses nonnegative edge costs. Knapsack is exact for its specified budget/value subproblem. The search operators do not furnish an approximation ratio for the joint objective. The targeted fixtures and archived trials test individual invariants and observed outcomes.

The benchmark graph-node counters include instrumented searches across discarded candidate evaluations. Queue expansions can revisit the same vertex or count different labels at it. The route-extension pruning percentage uses only inspected extensions in its declared scope. JSON fields for global unique states and global search-space reduction are null because neither denominator is enumerated. The JSON timing field ends before serialization. The CLI's `SCENARIO_END_TO_END` line samples elapsed time and peak process resident memory after file close. Cooperative planning budgets and full process supervision remain separate.

### Reporting calibration and planner-state visits

The submission configuration keeps its original scores. For synthetic sensitivity reporting only, pass `--deprivation-half-life=10 --energy-per-fuel=1 --energy-reference=1000` to a benchmark. The half-life sets the exponential hazard to ln(2)/10 per equivalent deprivation day, so two equal deprivation intervals compose and ten days leave half the exposed cohort in expectation. Ten days is a declared scenario assumption. It does not estimate mortality from observations. A conversion of one defines a synthetic flight-energy unit per fuel unit. The reference of 1,000 puts 1,000 such energy units at half of the configured penalty. It is a demonstration reference whose relative strictness varies by workload. The parameters affect the realized supplement alone. Unmodeled accounts contribute no deprivation exposure, so report modeled expected survival, the hazard, and the existing coverage proxy together.

`PLANNER_STATE_VISITS` reports per-invocation counts in this order: complete-plan replay starts, replay returns, Knapsack transitions, scheduler carrier/route probes, recovery departure probes, reconstruction trials, allocation probes, and partial-plan visits. A complete-plan visit is one admission to a nominal validation replay or coordinated aid simulation in the civilization planner. A return counts even when validation later rejects the plan. An interrupted replay counts only as a start. Final event simulation is separate from nominal plan replay. Allocation visits count suppliers, reverse donor queries, or integrated allocation attempts according to the algorithm. Partial-plan visits count exact master enumeration prefixes and leg/carrier probes in chain reconstruction. The corresponding named fields appear under `performance.planner_state_visits` in scenario results.

The counters cover discarded and retained work and reset on resume. A duplicate skipped before replay is excluded from the full-plan visits, while an equivalent plan actually replayed counts again. Repeated route states are measured separately by `TOTAL_ROUTING_WORK`. The categories represent different units of work, so their sum is not a unique state count. Candidate filtering and other primitive operations can occur without visiting one of these declared states.

### Mission routing preferences and budget verification

An external mission, including an urgent request, can supply `"route_weights": {"time": 1, "risk": 3}`. Supported keys are distance, fuel, time, risk, and reliability. Omitted keys in this object default to zero. At least one finite nonnegative weight must be positive. An omitted object inherits the existing policy. The weighted query is the primary search. Capacity, reserves, availability, and deadlines still govern feasibility. Fuel- and time-oriented fallback routes are eligible when the preferred route cannot be assigned. Repair considers the declared weights among its route queries and applies its existing assignment-preservation rules. Bounded search may retain an existing feasible route or accept another feasible route to improve the civilization objective. Route weights express a preference and do not create a hard constraint. Older checkpoint mission rows omit the optional weights field and remain readable.

The [Linux preflight supervisor](ChronosNexus/kaggle/compliance_preflight.py) sets a separate process wall deadline for each case. Timing starts before process launch and ends after exit. It also polls resident memory on Linux and terminates the process if a sample crosses the memory threshold. These guards are independent of the engine's earlier planning cutoff and finalization reserve. The memory guard is sampled, so a brief spike between observations may escape it. Process termination after a deadline is subject to host scheduling latency. Any interruption is reported with its exit status and the checkpoint already published by the engine can be inspected. The preflight measures whether these cases return a validated plan and realized simulation within their limits. It does not establish that every scenario will return a nonempty plan or complete final simulation.

### Additional complexity details

Let I be the number of forecast-relevant inventory entries, A the number of accounts, Q the maximum event queue length, and K the number of executed event and booking actions. Inventory construction can sort I entries in O(I log(2 + I)) time and store them in O(A + I) space. A single account balance replay scans its sorted entries. If a call proposes H departure windows, charge all H reservation checks against the affected timelines. Empty timelines make a single-account feasibility check constant time. No independence assumption justifies treating H or the timeline length as constant for every scenario.

An event run has O(K log(2 + Q)) queue work, plus setup, final account aggregation, and every invoked forecast, graph update and repair. Ordinary actions have constant expected identity-lookup overhead. The first graph mutation copies O(V + E) graph data. Repair work includes scanning affected booking dependencies, constructing retained timelines, and evaluating the tested spacecraft, departure windows and route queries. A run without disruptive events avoids this repair term. Simulator workspace is linear in the live graph, timelines, active bookings and queued actions, plus routing and recovery scratch space. Logged repair and forecast rows add storage proportional to the number of records produced.

For bounded constrained routing, let X be the number of inspected arcs, L the active-label cap per vertex and Z the maximum number of queued labels. A probe costs O(X(L + log(2 + Z))) time plus reconstruction of returned paths, and O(X + Z) auxiliary label and queue space. The configured caps bound the probe and can exclude feasible routes. Reconstruction also uses ordinary shortest-path fallbacks and indexed scans. Its trial budget bounds completed trial starts, while setup, filtered targets and carrier scans remain separate costs. Include these costs even when a trial emits no candidate.

The route-aware allocation pass builds one reversed graph in O(V + E) time and space. Ordering A requests costs O(A log(2 + A)). With P accepted transfer proposals, the greedy pass performs at most P successful searches and at most one unsuccessful search per receiving request. Each weighted search costs at most the Dijkstra bound above. In the integrated allocator, donor screening, inventory windows and recovery are charged separately. A candidate that survives screening pays for every route search and reservation check it triggers. If the supply shortlist is empty, no route or reservation check is needed for that account.

For coordinated trials that rebuild C chains of at most B affected bookings in total, an exhaustive order-only backtrack has at most C choices at each step and total order prefixes O((C+1)^B). This is a conservative combinatorial bound before considering route and departure alternatives. If a represented booking has at most R route alternatives and H departure windows in a trial, O((1+CRH)^B) bounds the number of prefixes in that restricted tree. A prefix is charged its route construction, reservation, and ship-state work. A depth-first exploration stores O(B) frames plus the sum of live per-frame snapshots and route/slot lists. The implementation also applies explicit trial, arc, and scheduling bounds. Therefore the unbounded combinatorial expression is a ceiling for the represented tree, not a claim about how many trials are executed or the size of the complete feasible set.

Restricted exact recombination with compatible itinerary menus of sizes c₁ through cₛ explores at most their product in complete combinations, plus prefix feasibility work. Interrupted enumeration cannot certify optimality. A completed enumeration can certify an optimum only for its stated menu and evaluation. Storage includes the menus, traversal stack, incumbent and replay workspace. The empirical benchmarks characterize measured throughput and memory on specific inputs. The analysis does not assume a probability distribution for graph topology, demand, disruptions, or feasible assignments.

[End-to-end measurements and reproduction](ChronosNexus/benchmark-results/README.md#submission-verification) · [Objective formulas and proxies](ChronosNexus/OBJECTIVE.md) · [Eight-hour run and recovery](ChronosNexus/ANYTIME.md#submission-runner)
