param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateRange(15,300)][int]$Seconds = 60
)

$ErrorActionPreference = 'Stop'
$runner = Join-Path $PSScriptRoot 'Run-LongSearch.ps1'
$options = @{
    Executable = $Executable
    Size = 'small'
    Scenario = 'dynamic'
    Seed = 20261217
    Strategy = 'expanding-hybrid'
    Welfare = $true
    MemoryMiB = 64
}
& $runner @options -OutputDirectory $OutputDirectory -Seconds $Seconds
$original = Join-Path $OutputDirectory 'incumbent.json'
$originalHash = (Get-FileHash -LiteralPath $original).Hash
$before = Get-Content -LiteralPath $original -Raw | ConvertFrom-Json
$first = Get-Content -LiteralPath (Join-Path $OutputDirectory 'final-results.json') -Raw | ConvertFrom-Json
if (!$first.validated_plan -or !$first.simulation_complete -or $before.evicted -lt 1 -or
    $before.master_duplicates -lt 1 -or $before.duplicates -lt 1 -or
    $before.admitted -ne $before.pool.Count + $before.evicted) {
    throw 'The pressure fixture did not demonstrate valid eviction and duplicate suppression.'
}
if ($first.stop_reason -ne 'time' -or $first.search_process_seconds -gt $Seconds + 1 -or
    $first.peak_working_set_bytes -gt 64MB) {
    throw 'The pressure fixture exceeded its process budget.'
}

$resumed = "$OutputDirectory-resume"
if (Test-Path -LiteralPath $resumed) { throw 'Choose a fresh resume output directory.' }
Copy-Item -LiteralPath $OutputDirectory -Destination $resumed -Recurse
& $runner @options -OutputDirectory $resumed -Seconds 12 -Resume
$after = Get-Content -LiteralPath (Join-Path $resumed 'incumbent.json') -Raw | ConvertFrom-Json
$second = Get-Content -LiteralPath (Join-Path $resumed 'final-results.json') -Raw | ConvertFrom-Json
if (!$second.validated_plan -or !$second.simulation_complete -or
    $after.evaluated -le $before.evaluated -or $after.elapsed -le $before.elapsed -or
    $after.admitted -le $before.admitted -or $after.evicted -lt $before.evicted -or
    $after.improvements -lt $before.improvements -or
    (Get-FileHash -LiteralPath $original).Hash -ne $originalHash) {
    throw 'Resume failed to continue search or changed the source checkpoint.'
}
if ($null -ne $before.best_found_seconds -and $after.improvements -eq $before.improvements -and
    $after.best_found_seconds -ne $before.best_found_seconds) {
    throw 'Resume changed the discovery time of the retained incumbent.'
}

$incompatible = "$OutputDirectory-incompatible"
if (Test-Path -LiteralPath $incompatible) { throw 'Choose a fresh rejection-test directory.' }
Copy-Item -LiteralPath $OutputDirectory -Destination $incompatible -Recurse
$badCheckpoint = Join-Path $incompatible 'incumbent.json'
$before.version = 1
$before | ConvertTo-Json -Depth 100 -Compress | Set-Content -LiteralPath $badCheckpoint
$rejected = $false
try {
    & $runner @options -OutputDirectory $incompatible -Seconds 5 -Resume
} catch {
    $latest = Get-ChildItem -LiteralPath $incompatible -Filter 'run-*.log.stderr' |
        Sort-Object Name | Select-Object -Last 1
    $rejected = $latest -and [bool](Select-String -LiteralPath $latest.FullName -SimpleMatch 'checkpoint is incompatible')
}
if (!$rejected) { throw 'The repaired optimizer did not explicitly reject a historical checkpoint version.' }
'Long-search pressure and checkpoint checks passed.'
