# Chronos Nexus

**Autonomous planning for a resource-constrained interstellar civilization**

A colony can have enough food today and still run out before the next freighter arrives. Sending the nearest ship may avert that shortage, but it can also leave a medical mission without a carrier or draw down another colony’s reserves. Chronos Nexus studies these interdependent decisions in a changing galaxy.

The project is a C++20 planner and discrete-event simulator. It distributes supplies, schedules spacecraft, selects routes and construction projects, and responds to disruptions. It seeks to protect essential consumption and fulfill missions while accounting for transportation, fuel, waste, and risk. Forecasts guide the planner. The simulator measures what the retained plan actually achieves under the scenario’s event stream.

- **Constrained logistics.** Assign cargo, routes, departure times, and spacecraft while respecting stock, storage, fuel, capacity, and deadlines.
- **Proactive supply and local recovery.** Predict depletion, coordinate preventive deliveries, and repair bookings affected by events.
- **Budgeted optimization.** Improve a validated incumbent through coordinated schedule changes, with checkpoints for replay and continuation.
- **Reproducible evaluation.** Load JSON scenarios or generate seeded benchmarks, then export plans, realized outcomes, and performance statistics.

## Quick start

On Windows, install Visual Studio with **Desktop development with C++**, open [the solution](ChronosNexus/ChronosNexus.slnx), and select **Release | x64**. From Developer PowerShell at the repository root:

```powershell
msbuild .\ChronosNexus\ChronosNexus\ChronosNexus.vcxproj /m /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$PWD/build-submission/"
& .\build-submission\ChronosNexus.exe --self-test
& .\build-submission\ChronosNexus.exe --scenario-file ChronosNexus/ChronosNexus/examples/scenario.json --output result.json
$result = Get-Content result.json -Raw | ConvertFrom-Json
$result.simulation | Select-Object scheduled, completed, failed, delivered_amount | Format-List
```

The example sends food from Origin to Haven, proposes medicine aid, and includes a production decrease. The validated run exported the following outcome. The program prints a separate timing and memory record to the console.

```text
scheduled        : 2
completed        : 2
failed           : 0
delivered_amount : 8
```

On Linux, use a C++20 compiler and CMake:

```bash
cmake -S ChronosNexus/ChronosNexus -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/ChronosNexus --scenario-file ChronosNexus/ChronosNexus/examples/scenario.json --output result.json
```

Open the JSON and inspect `planned.assignments`, `planned.infrastructure`, and `planned.forecast` for the proposed decisions. The `simulation` object contains mission outcomes, stock and depletion accounting, and replanning records. Try the separate shortage and route disruption fixtures to observe recovery. [Example scenarios](ChronosNexus/ChronosNexus/examples/)

## Model and workflow

The galaxy is a directed graph $G=(V,E)$. Vertices represent planets, colonies, and stations. Location attributes include population, technology, defense, coordinates, and strategic importance. An edge carries distance, expected travel time and its bounds, fuel, cargo capacity, route risk, reliability, and current availability. Scenario data also specify resource accounts, fleet capabilities, mission priorities and importance, construction projects, and timed events.

For each accepted mission the planner chooses a carrier, route, and departure time. Generated aid may use a partial load. An empty repositioning flight changes the carrier’s location and consumes time, fuel, and operating resources. Route capacity and carrier capacity both constrain the load. Conservative planning checks $t_{\mathrm{depart}}+\sum_{e\in r} \overline{t}_e/v \le d_j$ for route $r$, carrier speed $v$, and deadline $d_j$. Bookings on one carrier must be compatible in time, location, and fuel.

Between events, a resource account changes at production minus consumption. Departures subtract cargo and arrivals add it. Storage overflow becomes waste and demand that cannot be met becomes unmet consumption. Ending shortage is measured against a separate stock target. Construction selects binary decisions $x_p$ with $\sum_p c_p x_p\le B$. Facility effects start at completion. The benchmark horizon is at least 30 days. JSON scenarios can specify a different horizon.

```mermaid
flowchart LR
    A["Scenario or seeded dataset"] --> B["Graph, fleet and stock timelines"]
    B --> C["Construct a feasible plan"]
    C --> D["Coordinate and replay alternatives"]
    D -->|"Search budget remains"| D
    D --> E["Best validated plan and checkpoint"]
    E --> F["Simulate scenario events"]
    F -->|"Disruption"| G["Repair affected decisions"]
    G --> F
    E --> H["Forecast results"]
    F --> I["Realized results and performance"]
```

The graph uses adjacency lists and indexed edge IDs. Booking chains track spacecraft commitments, inventory timelines track reservations, and a priority queue orders simulation actions. The [C++ project](ChronosNexus/ChronosNexus/) separates graph, models, algorithms, simulation, scenario I/O, benchmarks, and tests. The solution directory also contains PowerShell runners, a Kaggle CPU workflow, and the score reference.

## Civilization objective

The primary reported quality measure is **Expanded Balanced Civilization Score**. It is a weighted mean of utilities in $[0,1]$:

$$
\mathrm{Expanded}=100\frac{\sum_{i\in A}w_i u_i}{\sum_{i\in A}w_i},
$$

where $A$ contains the applicable components for the fixed scenario. The planner uses **protected welfare** to rank feasible forecasts by lower critical unmet consumption, lower critical ending shortage, higher essential coverage, higher urgent service, and higher external service, followed by Expanded Balanced. Food and medicine at colonies are critical accounts.

| Expanded utility | Weight | Measurement |
|---|---:|---|
| Essential consumption coverage | 20 | Population-weighted share of modeled essential demand served |
| Resource security | 25 | Account-weighted utility from ending shortage and unmet consumption |
| Timely external fulfillment | 25 | Timely cargo credited against fixed external obligations |
| Economic, scientific, and colony development | 4 each | Shares of eligible scenario-declared appraisals |
| Transportation and fuel efficiency | 5 each | Complements of normalized transport and fuel losses |
| Waste and construction efficiency | 4 | Mean of the two normalized efficiencies |
| Route-risk efficiency | 4 | Complement of normalized additive route-risk exposure |

A bounded penalty has the form $x/(x+\max(1,r))$, where $x$ is a measured loss and $r$ is a scenario reference. Reference scales include requested cargo, consumption, stock targets, and construction budget. Benefits without an applicable denominator are omitted. Coverage, security, and service account for 70 of the 100 nominal points because consumption and delivery outcomes are directly evaluated by the simulator. Coverage receives 20 because it is a proxy for population welfare. The three development appraisals share 12 points equally because their values come from scenario inputs. The remaining 18 points account for operating efficiency. Equal transport and fuel weights recognize distinct monetary and physical burdens, while waste and construction share a weight to limit their combined influence. The protected-welfare comparison resolves critical shortages before the weighted tie-break, so a small operating saving cannot offset a deterioration in the highest-priority criteria. These weights express policy preferences. The Medium comparison below illustrates their sensitivity and the importance of checking raw outcomes.

Generated aid affects stocks and operations while external service is measured against original and activated urgent obligations. Unserved obligations receive zero timely credit. Development is appraisal-based and population survival is modeled from deprivation when the scenario supplies a calibration. The Supplemental score accounts for explicit mission failures and modeled operational energy. Legacy is retained for historical comparison. Experimental Overall separates quality from runtime, memory, and operating burden. Official competition coefficients are unspecified. [Exact utility definitions, secondary formulas, assumptions, and sensitivity](ChronosNexus/OBJECTIVE.md)

## Algorithms

The implementation combines graph search, greedy optimization, dynamic programming, and replay-validated local search. The consolidated complexity analysis below distinguishes individual queries from complete planning runs.

### Multi-objective routing with Dijkstra

**Purpose.** Find routes compatible with a mission’s priorities and physical constraints.

**Implementation.** Use nonnegative weighted edge costs for distance, fuel, time, and risk, with reliability and uncertainty represented separately. Mission-specific weights can change the trade-off. Reject unavailable or capacity-incompatible edges. Try bounded constrained alternatives when the lowest-cost route is unsuitable. Optimistic travel-time bounds screen paths that cannot meet the deadline, while the booking check uses conservative timing.

```text
initialize origin label and minimum-cost queue
while queue is nonempty:
    extract cheapest current label
    if it reaches the destination, return the route for this search
    for each available, compatible outgoing edge:
        relax its nonnegative weighted cost
        retain feasible alternatives where constrained search applies
```

**Correctness and cost.** Dijkstra settles the least-cost label for its filtered nonnegative-weight search. That guarantee applies to the single weighted search. Bounded alternatives can miss feasible itineraries. A same-vertex query can finish in constant time with prepared storage. A priority-queue search takes $O((V+E)\log(2+E))$ worst-case time and $O(V+E)$ auxiliary space. Alternative-label search adds time and space proportional to the labels and extensions it processes. [Routing implementation](ChronosNexus/ChronosNexus/algorithms/Dijkstra.cpp)

### Greedy allocation and inventory-aware scheduling

**Purpose.** Assign resources and carriers to competing requests while preserving commitments made earlier in the schedule.

**Implementation.** Production, consumption, and existing deliveries determine departure-time donor surplus. Indexed candidate selection narrows the donor and spacecraft sets. For each tentative assignment, check the route, load, fuel, arrival time, and shared inventory reservations. Construction can retain partial aid shipments and consider previously omitted requests again.

```text
order requests using mission importance, urgency, and scheduling policy
for each request:
    identify eligible donors and spacecraft
    test routes and feasible departure windows
    reserve cargo and carrier time if prior commitments remain feasible
    retain the selected booking or leave the request unassigned
```

**Correctness and cost.** A reservation must remain feasible along the relevant stock timeline. Greedy choices can still consume an opportunity a later request would use better. Ordering $J$ jobs takes $O(J\log J)$ time. Total trial cost is the sum of donor and carrier checks, route searches, and timeline scans. An empty eligible set avoids these searches. Worst-case construction can test every eligible combination admitted by its search policy. Storage grows with indexes, bookings, and reservation entries in addition to routing workspace. [Resource allocator](ChronosNexus/ChronosNexus/algorithms/ResourceAllocator.cpp) · [Mission scheduler](ChronosNexus/ChronosNexus/algorithms/MissionScheduler.cpp)

### Infrastructure selection with 0/1 Knapsack

**Purpose.** Choose affordable projects that provide the largest additive value for a portfolio proposal.

**Implementation.** For integral budget $B$, update each budget cell in descending order and keep enough information to recover the selected projects. Simulation applies modeled facility effects at completion. The project model covers production, population, energy, and strategic or development appraisals where those effects are declared.

```text
for each eligible project p:
    for b from B down to cost[p]:
        best[b] ← max(best[b], best[b - cost[p]] + value[p])
recover the projects from the recorded choices
```

**Correctness and cost.** Descending updates prevent using a project twice. The recurrence gives an exact optimum for the additive portfolio subproblem. The joint scheduling and development problem remains coupled through completion times and inventory effects. The dynamic program is pseudo-polynomial in the integral budget. [Infrastructure optimizer](ChronosNexus/ChronosNexus/algorithms/InfrastructureOptimizer.cpp)

### Original contribution — Inventory-aware coordinated chain reconstruction

**Purpose.** Recover opportunities a one-mission insertion misses. Serving an omitted mission can require repositioning a carrier, moving an existing booking to another ship, or preserving an earlier delivery that supplies the necessary stock.

**Implementation.** Select a bounded group of interacting bookings and omitted requests. Release their reservations in a trial, reconstruct affected chains using alternative assignments and routes, and propagate inventory and timing consequences. Select operators within the remaining budget and adapt the explored neighborhood to instance size. Replaying the candidate checks the plan as a whole before incumbent replacement.

```text
incumbent ← validated construction or compatible checkpoint
while search budget remains:
    select an omitted request or affected chain group
    release the affected reservations in a trial
    rebuild dependent bookings with feasible carriers, routes, and times
    discard incomplete, infeasible, or already evaluated trials
    replay the surviving trial using known effects
    if replay succeeds and protected welfare prefers the trial:
        incumbent ← trial
    publish the validated incumbent at checkpoint intervals
return incumbent for final event simulation
```

**Correctness and cost.** The incumbent changes only after a completed feasibility replay and a favorable comparison. Full simulation can still invalidate a forecast when an unexpected event occurs. If a trial affects $L$ decisions, each with at most $C$ carrier, $R$ route, and $H$ departure-window options, an unpruned represented tree has at most $O((1+CRH)^L)$ prefixes. Screening can cut off a trial before replay. Across the run, cost is construction plus the sum of screening, reconstruction, and replay costs for the tested trials. Memory includes the incumbent, live reconstruction records, and bounded search history. Checkpoints and the finalization reserve protect feasible work under cooperative interruption. [Plan improvement](ChronosNexus/ChronosNexus/algorithms/PlanImprover.cpp) · [Anytime planner](ChronosNexus/ChronosNexus/algorithms/CivilizationPlanner.cpp)

### Stockout forecasting and event-driven replanning

**Purpose.** Intervene before depletion and repair only bookings affected by a disruption.

**Implementation.** Project inventory across ordered departures, arrivals, and known rate changes. For stock $q$ and negative net rate $-a$, the stockout occurs after $q/a$ time units if no intervening event changes the balance. For example, 10,000 units with net consumption of 400 per day last 25 days. Preventive aid can combine donors. The event queue applies route closures or risk changes, spacecraft losses or outages, production changes, urgent requests, colony discoveries, population changes, and temporary resource unavailability under the supported event model.

```text
advance to the next event and update affected inventories or graph records
find pending bookings whose routes, carriers, or stock assumptions changed
recheck those bookings and recompute affected depletion forecasts
reroute, reassign, or schedule aid where feasible
preserve completed missions and unaffected commitments
```

**Correctness and cost.** A forecast sweep is exact for a fixed piecewise-constant stock trajectory, including modeled jumps and storage bounds. An ordered sweep over $U$ relevant entries takes $O(U)$ time after the timeline is available. Simulation queue work is $O(K\log(2+Q))$ for $K$ processed actions and peak queue size $Q$. Add affected-booking identification, inventory replay, and route and assignment searches. An event with no affected bookings needs no reconstruction. In the worst case a disruption affects every pending booking. Space includes the graph, queue, live schedules, and reservation timelines. [Simulation engine](ChronosNexus/ChronosNexus/simulation/SimulationEngine.cpp) · [Recovery planner](ChronosNexus/ChronosNexus/simulation/RecoveryPlanner.cpp)

## Time and space complexity analysis

Bounds apply to the operation in each row. Space is auxiliary unless stated otherwise. Let $V$ and $E$ count vertices and edges, $J$ count requests, $P$ count projects, and $B$ be the integral construction budget. Performance depends on the number of trials and affected bookings, so an average-case bound would require an explicit input distribution.

| Operation | Best case or early exit | Worst-case time | Space and justification |
|---|---|---|---|
| Graph construction and weighted Dijkstra | $O(V+E)$ to build. A same-vertex query can return in $O(1)$ with prepared workspace. | $O((V+E)\log(2+E))$ per weighted query | $O(V+E)$ for graph or query workspace. Adjacency lists bound edge scans and the heap can retain stale entries after relaxation. Constrained alternatives add work in proportion to the labels and extensions tested. |
| Greedy allocation and scheduling | An empty eligible set skips route and reservation checks for that request. Ordering and index preparation still apply. | $O(J\log(2+J)+D+\sum_{i=1}^{D}(R_i+I_i))$ after indexes are available. $D$ counts tested alternatives, $R_i$ is routing work, and $I_i$ is timeline work. | Index entries, bookings, inventory reservations, and routing workspace. The sum accounts for repeated route searches and timeline checks instead of assuming a constant-time assignment. |
| Infrastructure selection | $O(P+B)$ when no project is eligible and the budget arrays are initialized. | $O(P+B+PB+PK_p)$ where $K_p$ is the number of selected projects. | $O(P+B+PB)$. The DP scans budget cells, saves improving choices, and looks up each recovered project’s cost in the input list. |
| Coordinated reconstruction | A quick constraint check can reject a trial before replay. | For $L$ affected decisions, at most $O((1+CRH)^L)$ represented prefixes before pruning, with up to $C$ carriers, $R$ routes, and $H$ windows per decision. Multiply by a bound on work per prefix and add the costs of completed replays. | Live reconstruction records, bounded search history, incumbent and trial state, plus replay workspace. The exponential count describes a local neighborhood, not the complete planning domain. |
| Stock forecasts and event recovery | An event with no affected bookings requires no booking reconstruction. | $O(U)$ for one sweep over $U$ ordered timeline entries. Queue work is $O(K\log(2+Q))$ for $K$ processed actions and peak queue size $Q$, plus booking identification and repair work. | An ordered stock sweep can advance a running balance. Simulation retains $O(Q)$ queued actions plus the graph, live bookings, reservations, and repair workspace. |

## Optimization techniques and search-space reduction

- **Index before routing.** Edge IDs, donor indexes, and indexed spacecraft locations narrow lookups and candidate lists. Reverse travel-time lower bounds and capacity or fuel screens can reject candidates before a route search or replay.
- **Limit the neighborhood.** Reconstruction changes interacting bookings and reservations, with size-dependent bounds on alternatives. Duplicate detection avoids some repeated evaluations. These heuristics save work at the cost of potentially skipping useful schedules.
- **Repair locally and retain feasible progress.** Dynamic recovery targets decisions invalidated by an event. Planning reserves time for validation and finalization and can return its best validated incumbent when the search stops.

The pruning study measures route searches and node expansions against matched controls. A matching assignment hash supports decision equivalence for those cases. These figures measure routing work within the tested scope. They do not estimate the percentage of the global solution space eliminated.

## Experimental evaluation

The final Linux results use GCC 13.3 on Kaggle CPU with a 1,024 MiB limit. Small, Medium, Large and Extreme contain respectively 100/500/50, 1,000/10,000/500, 10,000/100,000/5,000 and 100,000/1,000,000/50,000 planets/routes/original missions. Every acceptance case published a validated nonempty incumbent and completed simulation. Planning itself was time-limited. The [evaluation guide](ChronosNexus/benchmark-results/README.md) identifies the commands, seeds and evidence behind each figure.

### Final acceptance results

| Verified realized result | Small | Medium | Large | Extreme |
|---|---:|---:|---:|---:|
| Original missions completed | 30/50 (60.00%) | 57/500 (11.40%) | 2,046/5,000 (40.92%) | 3,682/50,000 (7.36%) |
| All missions completed / failed | 30 / 2 | 73 / 0 | 2,553 / 16 | 3,682 / 7 |
| Legacy Balanced | 62.13737 | 57.27375 | 58.76642 | 54.71361 |
| **Expanded Balanced** | **78.40852** | **70.76180** | **77.21339** | **74.44750** |
| Modeled Supplemental | 81.38841 | 76.57587 | 81.07326 | 78.61798 |
| Timely external fulfillment | 46.90% | 7.67% | 33.41% | 5.94% |
| Essential consumption coverage | 99.13% | 98.66% | 99.76% | 98.88% |
| Critical ending shortage | 0.00 | 0.00 | 1,027.38 | 17,500.00 |
| Total ending shortage | 251.00 | 5,621.00 | 21,383.56 | 205,371.10 |
| Total unmet consumption | 143.62 | 1,599.00 | 2,733.70 | 132,897.36 |
| Delivered cargo | 855.00 | 1,490.18 | 65,477.62 | 88,644.00 |
| Transportation cost | 1,430.09 | 3,545.96 | 118,701.60 | 70,274.34 |
| Fuel used | 1,644.21 | 3,739.49 | 121,129.82 | 75,068.90 |
| Waste | 3.00 | 0.00 | 287.00 | 276.00 |
| Route risk exposure | 7.52 | 19.19 | 557.37 | 248.62 |
| End-to-end wall time / budget (s) | 5.07 / 7 | 9.06 / 12 | 23.39 / 30 | 41.39 / 60 |
| Peak RSS (MiB) | 29.74 | 36.19 | 99.55 | 801.17 |

Mission totals include generated supply trips where labeled “All.” Failed counts are simulator outcomes, so unscheduled obligations are outside that count. Medium’s critical ending shortage rounds to zero. Supplemental scores use the acceptance scenario’s modeled survival and energy inputs. The acceptance record does not provide a comparable Experimental Overall value for this table. [Verified acceptance data](ChronosNexus/benchmark-results/acceptance.csv) · [Original run summary](ChronosNexus/benchmark-results/summary.json)

<img src="ChronosNexus/benchmark-results/figures/scores.svg" alt="Realized Legacy, Expanded Balanced and modeled Supplemental scores" width="640">

<img src="ChronosNexus/benchmark-results/figures/runtime-memory.svg" alt="Runtime and peak resident memory in separate panels" width="640">

Extreme completed 3,682 of 50,000 original missions and retained 17,500 units of critical ending shortage. Large completed 2,046 of 5,000 and retained 1,027.38 units. Successful execution at scale therefore coexists with substantial service gaps.

### Chain reconstruction versus the fixed-planner baseline

An archived ablation ran the same executable and fixed strategy with chain reconstruction disabled or enabled, using matched seeds, scenarios, and budgets. This isolates the historical reconstruction operator more directly than comparing two complete planner configurations.

| Scenario | Seed | Budget (s) | Original completions, off → on | Realized Expanded, off → on | Critical ending shortage, off → on |
|---|---:|---:|---:|---:|---:|
| Small dynamic | 20261217 | 16 | 24 → 24 | 73.28146 → 73.39426 | 0 → 0 |
| Medium production cut | 20271129 | 15 | 209 → 210 | 74.32059 → 74.25590 | 0 → 0 |
| Medium scarcity | 20271117 | 18 | 54 → 52 | 66.35336 → 66.31661 | 0 → 0 |
| Large dynamic | 20271119 | 26 | 2,004 → 2,004 | 73.58814 → 73.58744 | 20 → 20 |
| Extreme standard | 20271121 | 26 | 110 → 110 | 69.74904 → 69.74901 | 20,000 → 20,000 |

Small improved by 0.11279 Expanded points with the same original completions. Medium production cut gained one completion while its score fell, fuel use increased, and unmet consumption rose by three units. Medium scarcity lost two completions. Large and Extreme were essentially unchanged. This ablation shows mixed operator effects. The final acceptance runs measure the full system, including later construction and recovery changes. [Complete reconstruction ablation](ChronosNexus/benchmark-results/chain-reconstruction.csv)

### Objective-policy comparison

<img src="ChronosNexus/benchmark-results/figures/comparison.svg" alt="Matched Medium policy comparisons" width="640">

The matched Medium scarcity cases show the service trade-off across weights. Security, balanced, and service profiles completed 0, 32, and 50 missions respectively, all with critical ending shortage of 350. Strict security-priority with indexed aid reached 67 completions and zero critical ending shortage, with fuel rising from 1,271.08 to 3,579.82 versus the indexed weighted baseline. Compare raw outcomes across profiles because the scalar formulas differ.

### Six-hour CPU experiments

The four archived runs each used about six hours of search. They used a different configuration from the short acceptance runs, so the two series are reported separately.

| Dataset | Original missions completed | Realized Expanded | Critical ending shortage | Search peak RSS (MiB) |
|---|---:|---:|---:|---:|
| Small | 30/50 (60.00%) | 77.42722 | 0.00 | 84.85 |
| Medium | 97/500 (19.40%) | 68.38295 | 0.00 | 99.34 |
| Large | 2,031/5,000 (40.62%) | 74.74323 | 20.00 | 91.59 |
| Extreme | 19,271/50,000 (38.54%) | 74.00974 | 137.00 | 767.57 |

Peak RSS comes from the original search runs. Extreme's original simulation did not finish. Its realized outcomes come from replaying the saved incumbent under a separate simulation budget, which took 5.43 seconds. The forecast traces show limited late improvement. [Six-hour realized outcomes](ChronosNexus/benchmark-results/six-hour-outcomes.csv) · [Forecast milestones](ChronosNexus/benchmark-results/six-hour-milestones.csv) · [Supplementary eight-hour Small experiment](ChronosNexus/benchmark-results/README.md#historical-eight-hour-small-experiment)

### Exact routing prechecks

| Matched case | Fewer route searches | Fewer node expansions | Assignment hashes match |
|---|---:|---:|:---:|
| Small standard | 46.88% | 61.41% | Yes |
| Medium scarcity | 42.13% | 41.43% | Yes |
| Large standard | 40.30% | 44.65% | Yes |

In the matched Large standard case, exact prechecks cut route searches from 8,402 to 5,016 and node expansions from 11,295,748 to 6,252,758. The assignment hash matched the indexed control. The separate cache ablation reduced routing expansions, but the timed Medium scarcity case lost one completion and served less demand. The submission profile leaves cross-candidate caching off. Expansion counts are measured visits, and local pruning ratios use only their declared denominator.

### Dynamic replanning under route closures

| Replanning strategy | Route recomputations | Recompute time (ms) | Total engine time (ms) | Completed / failed |
|---|---:|---:|---:|---:|
| All eligible routes | 215 | 12.915 | 102.824 | 207 / 66 |
| Conditional recovery | 35 | 8.257 | 110.193 | 207 / 66 |

Conditional recovery reduced route recomputation work, but total engine time rose in this matched run. The completion, failure, and delivered-cargo outcomes were unchanged. Closure, scarcity, production-cut, and budget-pressure fixtures demonstrate difficult cases. The planner can still exhaust its budget before a useful plan or completed replay on other inputs.

## Reproducing the experiments

The acceptance summary records the exact executable arguments, scenario settings, seeds, budget, and memory limits. Use matching inputs and measurement boundaries for paired comparisons. Prefer fixed-work runs when comparing scheduling decisions across machines. Time-limited runs can reach different incumbents on different hardware. Use a fresh output directory for each run.

```bash
python3 ChronosNexus/kaggle/compliance_preflight.py ChronosNexus/ChronosNexus /tmp/chronos-preflight --energy-accounting
```

The preflight builds on Linux, runs the self-tests, and executes the four short acceptance scenarios. For benchmark replay, repeat the recorded strategy and scenario settings and pass a copy of the saved checkpoint with `--replay-checkpoint`. For continuation, use `--resume-search` with a new segment budget and fresh progress path. Export Kaggle outputs before the session ends. [Kaggle CPU instructions](ChronosNexus/kaggle/KAGGLE.md) · [Recorded commands and measurements](ChronosNexus/benchmark-results/summary.json)

## Outputs and specification coverage

JSON separates forecasts and assignments from actual deliveries, failures, shortages, waste, distance, fuel, transportation cost, risk, survival estimates, and civilization scores. It records dynamic decisions, event handling, and replanning time. Benchmark reports add elapsed time, peak memory, expanded graph states, candidate evaluations, and planner-state visits. Pruning percentages refer to the measured routing extensions in their stated scope. The size of the global search space and its unique-state count are unavailable. The requirements tracker maps the professor’s core requirements, deliverables, and optional challenges to implementation and evidence. [Requirements tracker](docs/Chronos_Nexus_Complete_Requirements_Tracker.xlsx) · [Experimental evidence](ChronosNexus/benchmark-results/README.md)

## Limitations

The full problem includes knapsack and coupled resource-constrained fleet scheduling. Exact optimization is practical for selected subproblems and test fixtures. The integrated heuristic has no demonstrated global optimality gap or approximation ratio. Conservative travel times and bounded neighborhoods can exclude productive schedules. Development appraisals and survival projections depend on scenario inputs. The measured Extreme run demonstrates bounded execution on a large instance and also exposes low mission coverage and substantial shortages. The archived traces provide limited evidence of sustained improvement under extended budgets.

## Conclusion

Chronos Nexus demonstrates how graph search, dynamic programming, and coordinated scheduling can work together in a changing system. Its main contribution is the ability to revise interdependent fleet and inventory decisions while keeping a validated incumbent and measuring the difference between forecast benefits and realized outcomes.
