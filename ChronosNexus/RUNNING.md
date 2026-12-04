# Build, benchmark and recovery guide

Open `ChronosNexus.slnx` in Visual Studio, select **Release | x64**, and choose **Build Solution**. In the startup project's Debugging properties, set **Working Directory** to `$(ProjectDir)`. Use `--self-test` in **Command Arguments** and press **Ctrl+F5** to run regressions. Clear the arguments for the demonstration. See [build instructions](BUILD.md) for compiler and output paths.

The same build can be run from a Visual Studio Developer PowerShell at the repository root.

```powershell
msbuild ./ChronosNexus/ChronosNexus.slnx /m /p:Configuration=Release /p:Platform=x64
```

## Windows benchmark commands

To reproduce the progressive continuation of the validated 31-mission Small result, use the original feasibility-final binary and checkpoint. Each segment copies its predecessor into a fresh directory. The requested cumulative additions are 5, 15, and 30 minutes.

```powershell
$parent = './x64/reproduce-small-continuation'
New-Item -ItemType Directory -Path $parent -ErrorAction Stop | Out-Null
$source = './x64/feasibility-final/small-continuation'
foreach ($segment in @(@(300,300), @(900,600), @(1800,900))) {
    $output = "$parent/small-$($segment[0])"
    Copy-Item -LiteralPath $source -Destination $output -Recurse -ErrorAction Stop
    ./ChronosNexus/Run-LongSearch.ps1 -Executable ./x64/feasibility-final/ChronosNexus.exe `
        -OutputDirectory $output -Size small -Scenario production-cut -Seed 20271129 `
        -Seconds $segment[1] -Strategy expanding-hybrid -Welfare -ReconstructChains -Resume
    $source = $output
}
```

Until a segment replaces `final-results.json`, that file contains its predecessor's result. Check `requested_additional_seconds` and the newest raw log before treating the segment as complete. A second executable requires its own fresh run unless checkpoint compatibility is verified separately.

To test committed-flight reconstruction, point the runner at `./x64/committed-flight-repair/ChronosNexus.exe` and pass `-ReconstructChains` for Small and Medium as well as Extreme. For comparison with the measured Large reconstruction run, pass the same switch for Large. Use the matching fallback executable and identical switches in a separate output directory. The restricted Small reference uses `-Strategy exact-hybrid -Welfare` without `-Progressive` or `-ReconstructChains`.

Run from the repository root. Set `$exe` to the executable from the build output. The commands use the same routes, objective policies, and controls as the integrated matrix. Use fresh output directories for each independent run.

```powershell
$exe = './x64/integrated-final/ChronosNexus.exe'
$run = './ChronosNexus/Run-LongSearch.ps1'
& $run -Executable $exe -OutputDirectory ./x64/trial-small -Size small -Scenario dynamic -Seed 20261217 -Seconds 16 -MemoryMiB 1024 -Strategy expanding-hybrid -Welfare
& $run -Executable $exe -OutputDirectory ./x64/trial-medium -Size medium -Scenario scarcity -Seed 20271117 -Seconds 18 -MemoryMiB 1024 -Strategy coordinated -Welfare -Progressive -ProtectedWelfare
& $run -Executable $exe -OutputDirectory ./x64/trial-large -Size large -Scenario dynamic -Seed 20271119 -Seconds 40 -MemoryMiB 1024 -Strategy fixed -Welfare -Progressive -ProtectedWelfare
& $run -Executable $exe -OutputDirectory ./x64/trial-extreme -Size extreme -Scenario standard -Seed 20271121 -Seconds 60 -MemoryMiB 1024 -Strategy fixed -Welfare -Progressive -ProtectedWelfare -ReconstructChains
```

Choose `standard`, `scarcity`, `production-cut`, or `dynamic` with `-Scenario`. Supply a reproducible integer seed with `-Seed`. Use `-Seconds` or replace it with `-Hours` for the desired time budget. Memory is in MiB and enforced cooperatively. Small expanding-hybrid and Medium coordinated are established controls. For Large and Extreme, use fixed progressive search. On Extreme, enable chain reconstruction to use the direct-route seed. Keep the V7 binary for comparisons. The integrated pipeline reduces some critical shortage, but the strongest matched V7 Extreme standard run completed more original missions with lower overall unmet consumption.

For interruption, press **Ctrl+C** and retain the latest published `incumbent.json`. Resume with the same executable, output directory, seed, scenario, strategy, objective and memory settings. Time means additional budget on resume.

```powershell
& $run -Executable $exe -OutputDirectory ./x64/trial-small -Size small -Scenario dynamic -Seed 20261217 -Seconds 8 -MemoryMiB 1024 -Strategy expanding-hybrid -Welfare -Resume
```

## Read and compare results

| Field group | Interpretation |
|---|---|
| Validation and completion flags | A validated incumbent passed nominal replay. Planning may stop with obligations unassigned. Use realized values only when simulation completes, including a separately labeled checkpoint replay. |
| Original completions and obligations | Completed original workload divided by the fixed original workload. Total completed and failed also cover generated work when applicable. |
| Coverage, timely service and delivered cargo | Coverage represents essential consumption served under the reported weighting. Timely service measures weighted external obligations delivered by their deadlines. Delivered cargo is total delivered units. |
| Critical and total ending shortages | Positive stock deficits against targets at the horizon. Unmet consumption measures demand that went unserved during the simulation. |
| Operating measures | Fuel, transportation credits, accumulated route risk, wasted cargo, construction spending and selected infrastructure report distinct effects. |
| Legacy, Expanded and overall | Legacy and Expanded are different project quality definitions. The experimental overall score additionally accounts for runtime and memory under fixed reference values. |
| Runtime, memory and phase times | Runtime is the search process measurement. Separate simulation may add time. Windows reports peak working set and Linux reports peak RSS. Phase durations can be censored by the budget. |
| Convergence and evaluated work | Best-found time and progress traces describe nominal incumbents. Replay counts count validations, and replay skips count recent duplicate plans. Route expansions and pruned extensions count graph work. None is a global unique-plan count. |

Use the same serialized input or seed and generator version, event stream, objective, budget, build profile, and machine. Change one factor per comparison where possible. Alternate the order and repeat timed runs. Compare realized service, shortages, costs and failure counts alongside scores. See the [metric formulas](OBJECTIVE.md), [requirements matrix](../README.md#submission-requirements-check), and [benchmark evidence](benchmark-results/CHAIN-CONTINUATION.md).

## Kaggle CPU

Use the [Kaggle guide](kaggle/KAGGLE.md) to build the source archive, import the notebook, run the native preflight, and export recovery ZIPs. The runner selects the scenario and seed from `CONFIGS` for each size. Keep the same configuration and binary when resuming. The standalone runner accepts `--seconds` and `--resume-from`; see the guide for the exact Linux commands. Native Linux verification remains pending. Compare measured speed and memory within platform, and use serialized inputs for cross-platform decision equivalence.

The requirements matrix records support for the 18 core items. The illustrative dynamic event categories for colony discovery, population change, and temporary resource unavailability remain unsupported. Empty ship repositioning and unrestricted joint chain repair also remain outstanding. The reported search reduction covers matched work, and the project has no official competition coefficients.

For the tuned three-carrier build, set `$exe = './x64/three-carrier-tuned/ChronosNexus.exe'` in the Windows benchmark commands above. Pass `-ReconstructChains` on Small and Medium to enable the revised search. For convergence comparisons set `-Seconds 120` or `-Seconds 300` and use a fresh directory for each repeat. Upload the tuned source ZIP to the Kaggle notebook and run the build, self-tests, fixed-work checks and checkpoint preflight before enabling an experiment. Native Linux validation remains pending.
