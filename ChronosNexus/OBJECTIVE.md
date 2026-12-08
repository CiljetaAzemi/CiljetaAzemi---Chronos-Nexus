# Score definitions

## Previous objective

Write `p(x,r) = x/(x + max(1,r))`. Let `E` be total ending shortage, `U` unserved consumption, `T` the sum of stock targets, and `D` the sum of consumption rates multiplied by the scenario horizon. A subscript `c` restricts sums to food and medicine at colony locations. Let `C` be external cargo requested, `N` the number of external missions, `B` the construction budget, and `I` aggregate positive strategic value of all listed projects.

| Term | Exact legacy definition |
|---|---|
| Resource security | `1 - (p(E,T) + p(U,D))/2` |
| Critical security | `1 - (p(Ec,Tc) + p(Uc,Dc))/2`, or the general security term if there are no colonies |
| Service | Timely accepted cargo clipped to each requested amount and weighted by `max(0,priority)`, divided by the sum of identically weighted requests. Zero if the denominator is zero. |
| Infrastructure | Selected strategic value divided by `I`, or zero when `I = 0`. |
| Operating penalty | Mean of `p(transport credits,C)`, `p(fuel units,C)`, and `p(construction credits,B)`. |
| Waste penalty | `p(waste,C+D)`. |
| Risk penalty | `p(additive route risk,N)`. |

The formula is the weighted sum of the first four terms minus the weighted sum of the last three. Balanced weights are `30,25,20,5,10,5,5`, security weights are `35,35,10,5,5,5,5`, and service weights are `20,15,40,5,10,5,5`. Custom nonnegative weights are normalized to sum to 100. Given valid finite outcomes and normal construction accounting, the loose balanced bound is `[-20,80]` (security `[-15,85]`, service `[-20,80]`). Finite feasible outcomes need not reach these endpoints.

A failed or omitted mission gets zero timely credit. A delayed delivery earns credit only if it still arrives by its deadline. A timely partial delivery earns proportional credit. The legacy formula treats priority zero as zero-weight service. The nominal objective includes initial external obligations, while realized scoring also includes external urgent requests activated through the horizon, whether served or unserved. Generated aid and preventive trips affect stock and operating outcomes. Their cargo does not enter either model's external service reference. Candidate replay uses known production effects. Realized simulation adds the actual event stream. JSON's exported nominal forecast also includes its preventive supply pass, so it can differ from the nominal score used to select the earlier candidate.

## Coverage against the specification

| Objective | Legacy coverage | Expanded coverage and evidence still needed |
|---|---|---|
| Population survival | Indirect through critical colony stock | Population-weighted modeled coverage of essential consumption. Actual survival requires demographic or health data and a validated consequence model. |
| Resource security | Direct ending shortage and unserved consumption, with critical amounts also included in general security | Normalized per-account ending and unserved fractions. Account priority supplies relative importance. Population-covered consumption enters coverage only. |
| Economic growth | Missing as a separate outcome. Production affects stock. | Optional incremental economic development appraisal. Stock effects still come from the simulator. Real growth needs output quantities, valuations, and an economic baseline. |
| Scientific progress | Missing. Location technology is a static input. | Optional research appraisal assigned to an eligible completed project. No technology progression rate is inferred. Observed progress requires milestones or simulated technology changes. |
| Territorial expansion | Missing. Existing colony locations are inputs. | Optional incremental colony-development appraisal. The project must be selected and finish within the horizon. No discoveries, new territory, or acquired area are inferred. |
| Mission success | Direct timely priority-weighted fulfillment | Direct timely fulfillment with positive minimum weight for each external obligation. |
| Transportation cost | Measured route distance times ship operating cost, combined with other penalties | Explicit normalized transportation penalty using the same physical accounting. |
| Resource waste | Direct simulated waste | Explicit normalized waste using fixed reference cargo and consumption. |
| Mission failures | Indirect through lost timely fulfillment | Explicit external service loss `1 - service`, counted once. Raw failure counts remain separate. |
| Risk | Direct additive route-risk exposure | Explicit normalized exposure. Reliability and uncertainty also affect feasibility and route choice. This exposure is not a probability. |
| Energy consumption | Fuel proxy inside operating penalty | Separate fuel penalty. An energy measure requires fuel conversion or direct per-route energy data. |
| Computational cost | External benchmark timing and memory | Still external. Including runtime in decisions would change the meaning of otherwise identical plans and could double-count competition penalties. |

## Expanded mathematical formulation

Each utility is on `[0,1]`. At resource account `a`, divide ending shortage by its positive stock target, and unmet consumption by its positive horizon demand. Clip each loss to one. General security is one minus the weighted mean of the applicable account losses with weight `1 + log(1 + max(priority,0))`. A target of zero contributes no ending term. Zero consumption contributes no consumption term. Critical consumption with population coverage is taken out of this mean so it is counted only in the coverage term.

For each populated location with modeled food or medicine consumption, divide its population equally across the applicable essential accounts. Coverage is one minus the mean unmet essential fraction using these population weights. The proxy measures whether essential consumption is served at populated locations. It estimates neither lives saved nor mortality. Locations without positive essential consumption do not inflate coverage.

The three development utilities divide the sum of selected, eligible project appraisals by the sum of the corresponding appraisal over the fixed eligible project catalog. Eligibility requires a proposed project affordable individually and scheduled to complete within the horizon. JSON accepts nonnegative `economic_appraisal`, `research_appraisal`, and `colony_appraisal`, defaulting to zero. These are scenario-provided estimates of incremental benefits distinct from inventory effects. A scenario author must avoid duplicating the same benefit in multiple appraisals. Appraisals use no assumed growth rate. Selected project IDs are checked against the eligible catalog and combined budget. Without a declared appraisal the component is unavailable.

Service uses the legacy timely cargo ratio with importance `max(1,priority)` per unit. Mission loss is the complementary fraction. Actual cost, fuel, risk, waste and construction spending use the same rational loss function `p` with references `C, C, N, C+D, B`, respectively. Fuel stands for the modeled fuel burden, with no conversion to electricity. The utility for each cost is one minus the loss. Waste and construction spending split one weight equally. An unnecessary trip cannot increase service on its own, and an unused construction project with no declared incremental benefit earns no development utility. A trip may improve both obligation fulfillment and resource security because contract service and stock availability are separate outcomes.

| Utility | Balanced | Security | Service |
|---|---:|---:|---:|
| Essential coverage proxy | 20 | 25 | 15 |
| Resource security | 25 | 35 | 15 |
| External timely fulfillment | 25 | 10 | 40 |
| Economic appraisal | 4 | 4 | 4 |
| Research appraisal | 4 | 4 | 4 |
| Colony appraisal | 4 | 4 | 4 |
| Transportation | 5 | 5 | 5 |
| Fuel | 5 | 5 | 5 |
| Waste and construction spending | 4 | 4 | 4 |
| Route risk | 4 | 4 | 4 |

The balanced profile emphasizes measurable security and service. Coverage receives less than either to reflect proxy uncertainty. Each declared development appraisal receives a small equal weight because the simulator has no observed development trajectory. Transportation and fuel have equal weights for distinct monetary and physical burdens. Waste and budget share a smaller weight, and risk receives a separate weight. The security and service profiles move weight among the three main benefits and keep the cost preferences fixed. These are policy choices for sensitivity testing, with no statistical calibration.

Expanded score is `100 * sum(w_i * utility_i) / sum(active w_i)`, bounded by zero and 100. Coverage, security, service and appraisals only participate when their fixed references are positive. Cost and risk utilities always participate, with reference floors of one. Unavailable benefits do not earn free points. Scaling requested cargo and project appraisals before summing preserves their ratios while avoiding overflow in large finite inputs. Identical algorithms are compared on the same input, active components and weights. Cross-scenario scores can mix different active components and reference scales. Compare raw outcomes alongside paired scores.

## Integration and performance

Phase 3 compares the existing feasible replay candidates under the selected objective. Expanded mode proposes an additional appraised construction portfolio if its selection differs, and uses appraisals instead of generic strategic value in the deficit-targeted construction candidate. Indexed feasibility-aware allocation accepts an augmented schedule only after feasibility replay and improvement under the same objective. Urgent displacement uses the same model for keep/replace, with obligations known at event time and common projected contributions. Baseline allocation, per-mission ordering, spacecraft and route searches, and the preventive planner remain heuristic proposal mechanisms. The objective selects among tested plans. It does not solve the complete planning problem optimally.

With `A` accounts, `M` external obligations, `P` project inputs, and `K` selected projects, expanded setup takes expected `O(A+M+P)` time and space. An evaluation with an empty scenario takes constant time. In general it takes expected `O(A+M+K)` time, with `O(K)` extra space to detect duplicate selections. This assumes ordinary hash-table behavior. Pathological collisions can make hash lookup linear in container size. The bounded candidate set may add one Knapsack call and one replay when appraisals produce a distinct portfolio. The extra Knapsack call costs `O(PB)` time for integral budget `B`, with `O(B+PB)` worst-case storage for the reconstruction records. No all-candidate replay was added to individual routing or assignment checks.

## Competition boundary and reproduction

The professor's possible competition formula combines quality, time, memory and risk or operating cost. The coefficients and exact quality definition are unknown. The internal expanded score already accounts for risk and operating costs. A competition evaluator should use raw outcomes or separate benefit and cost terms so those costs are charged only once. The project exports raw cost, fuel, waste, shortage and risk alongside wall time and peak working set. There is no claimed official competition score.

Set `"objective_model": "expanded"` and optionally `"objective_profile": "security"` or `"service"` in scenario JSON. JSON returns both scores for the same plan. For benchmarks use `--expanded-objective` with Phase 3. [Experimental reproduction](benchmark-results/README.md)

For the scaling and preference interpretation of weighted sums, see Marler and Arora, *The weighted sum method for multi-objective optimization: new insights*. [Primary research article](https://doi.org/10.1007/s00158-009-0460-7)

# Supplemental realized evaluation

`realized_supplement_v1` is emitted only after final simulation. It is independent of incumbent acceptance and keeps Legacy, Expanded, and the experimental overall score available under their existing definitions.

- **Modeled survival** averages the fraction of essential demand supported across populated sites with measured demand. Each site's fraction is one minus its largest unmet fraction across Food, Water, and Medicine accounts. The report includes both the initial population and the size of the modeled cohort. This is a resource-supported survival estimate. Observed deaths and survivors are unavailable.
- **Resource security** uses the existing evaluated security dimension. **Timely service** weights each due external obligation by cargo and by `max(1, priority) Ã— (1 + max(0, importance))`. **Execution failure** uses the same due cohort and the same priority and importance weight without cargo weighting. Unassigned missions reduce service. Simulator failures additionally incur the failure penalty. Activated urgent requests are included. Internal aid is excluded from that cohort.
- **Development** credits scenario economic, research, and colony appraisals only for selected projects with a recorded completion by the horizon. Their eligible-catalog fractions are multiplied by the fraction of the horizon remaining. Completion records currently cover projects whose modeled production effect was applied. Appraisals do not measure an economy, discoveries, or territory directly.
- **Energy** reports fulfilled Energy inventory consumption and realized facility generation separately. With both conversion factors declared, the supplemental energy loss uses common-unit flight energy, served stationary demand, and separately declared embodied energy recognized at project completion. Flight-only inputs retain their previous scoring convention. Without a conversion, the supplement still reports a conditional interval from the full 3-point energy penalty to zero. The common-unit ledger charges total modeled consumption once as `E / (E + E_ref)` and reports generation separately. The synthetic acceptance calibration uses unit conversions, a 1,000-unit energy reference, and a ten-day deprivation half-life. These values are scenario assumptions.

The weights put 60 points on survival and security, 15 on service, and 25 on the three development dimensions. The explicit deductions are 5 for transport, 3 for waste, 5 for execution failure, 4 for risk, and 3 for energy, each multiplied by its normalized measure. These are experimental weights. The pre-energy score uses the existing bounded transport, waste, and risk scales derived from scenario obligations and demand, and the interval is conditional on the mortality proxy and appraisal model. It is not an official competition score.

A versioned external scenario can also supply a nonnegative mortality hazard per equivalent day of deprivation. The estimated living cohort is advanced by the exponential survival law before adding entrants. Unserved quantity divided by the corresponding fixed consumption rate gives equivalent deprivation time. The denominator is the initial population plus all entrants. The modeled score substitutes this expected survival and the stated energy penalty for the corresponding proxy terms. Missing calibration leaves the modeled score unavailable. No realized demographic observations, scientific output, economic growth rate, or territorial expansion rate can be inferred from the archived benchmarks.

Project appraisals represent incremental benefits chosen by the scenario author. A completed project's contribution is scaled by the fraction of the horizon it remained in operation. The model records facility completion and production effects. It does not simulate an economy, scientific discovery process, or territorial development feedback. Realized appraisal-based benefits should be compared only within a matched scenario and normalization.

The explicit importance-weighted failure penalty is supplemental. Rejected or unserved external obligations remain in the service denominator, while the failure term counts attempted missions classified as failed. This distinction intentionally penalizes failures separately from their lost service in the supplement. The historical optimization formulas remain available on their original terms. The experimental overall score handles computational time and memory separately, allowing the planner to compare civilization quality without changing the objective as the clock advances.

Search reporting retains routing state expansions and the fraction of observed route extensions pruned. These counts describe instrumented search work. They do not estimate the number of unique complete plans or the percentage of the global feasible space removed.
