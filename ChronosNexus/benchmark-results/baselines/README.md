# Original eight-hour experiment

The reference run began on 27 November 2026. It used the Small dynamic scenario, seed `20261217`, the expanding-hybrid strategy, welfare priority, and a requested budget of 28,800 seconds. The executable fingerprint is recorded in the archived configuration.

The original run directory is `x64/submission-eight-hour/` at the repository root. The [complete archive](submission-eight-hour.zip) preserves its eight files, including the incumbent checkpoint, raw log, final JSON, progress and milestone CSVs, and convergence plot and data. The [SHA-256 manifest](submission-eight-hour.sha256) covers each original file and the ZIP. Every ZIP entry was verified against the corresponding original file. The archive preserves the recorded executable hash.

## Recorded performance

| Measure | Original result |
|---|---:|
| Engine elapsed time | 28,797.31 s |
| Peak working set | 120.31 MiB |
| Candidate evaluations reported in final JSON | 68,437,725 |
| Improvements reported in final JSON | 57 |
| Best incumbent found at | 12,408.79 s |
| External assignments in final nominal plan | 24 of 50 original inputs |
| Final nominal Legacy / Expanded score | 58.45717 / 74.39562 |
| Realized Legacy / Expanded score | 57.81174 / 73.49312 |
| Realized experimental overall score | 0.56787 |
| Realized completed / failed missions | 29 / 1 |
| Realized timely external fulfillment | 30.4844% |
| Realized essential consumption coverage | 99.8461% |
| Realized critical ending shortage / unmet critical consumption | 0 / 0 |
| Realized total ending shortage / total unmet consumption | 143.30028 / 12.11995 |
| Realized resources delivered | 670.99981 |
| Realized transportation cost / fuel | 1,304.28 / 1,321.27 |
| Realized waste / risk | 0 / 5.79 |
| Realized infrastructure projects / construction cost | 2 / 24 |
| Dynamic events applied / unsupported / replans | 15 / 0 / 1 |

The engine returned a validated incumbent when time expired during long search. Planning was flagged incomplete and event simulation completed. The nominal incumbent trace shows about 4 h 33 min without another improvement after the best incumbent was found. This observation applies to the recorded scenario and configuration. The completion count includes planner-generated missions and uses a different population from the 24 nominal external assignments. The overall score uses the project's experimental definition.

The final `EXPANDING_MASTER` record reports 1,177,725,416 spacecraft itinerary observations and 1,044,158,295 matches against previously admitted itinerary keys (88.66%). It reports 133,534,929 capacity rejections, including observations that may repeat earlier capacity rejections. The master tried 357,495 plans and accepted ten incumbent improvements. The pool reached 32,192 itineraries and the 8 MiB serialized-key charge at 220.79 seconds and stayed full. The final progress record separately reports 88,072,170 generator iterations and 19,991,954 recent full-plan repeats. These counters have different units and denominators. The first-minute milestone accounts for about 99.3% of the net nominal Expanded cross-score increase, while the welfare comparator also evaluates higher-ranked outcomes before the Expanded score.

## Comparison protocol

- Treat the original run and archive as read-only evidence. Use a new output directory for every subsequent run. For recovery experiments, copy the checkpoint into the new directory before resuming.
- For matched comparisons, retain the same input scenario, seed, event stream, external obligations, welfare policy, scoring definitions, and budget. Record executable hashes, changed flags, and measurement conditions.
- Compare nominal values with nominal values and realized outcomes with realized outcomes. Record completion status, elapsed time, peak working set, and time to best incumbent. Use matching counters when comparing search effort.
- If a correction changes how any metric is computed, preserve the original reported value and label any reevaluation separately. Compute numerical deltas only for like-for-like measurements.
