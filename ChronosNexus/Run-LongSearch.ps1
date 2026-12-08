param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('small','medium','large','extreme')][string]$Size = 'small',
    [ValidateSet('standard','scarcity','production-cut','dynamic')][string]$Scenario = 'standard',
    [uint32]$Seed = 20261228,
    [ValidateRange(0.0166666666666667,1193)][double]$Hours = 8,
    [ValidateSet('adaptive','fixed','baseline','neighborhood','neighborhood-greedy','exact-hybrid','expanding-hybrid','coordinated')][string]$Strategy = 'adaptive',
    [switch]$Welfare,
    [switch]$ProtectedWelfare,
    [switch]$Progressive,
    [switch]$ReconstructChains,
    [switch]$ExpandedCoordination,
    [switch]$ScalableCoordination,
    [ValidateRange(1,1048576)][int]$MemoryMiB = 1024,
    [ValidateRange(5,4294967)][int]$Seconds,
    [switch]$Resume
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $Executable).Path
$baseline = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../x64/submission-eight-hour'))
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$outputPath = $outputPath.TrimEnd([IO.Path]::DirectorySeparatorChar, [IO.Path]::AltDirectorySeparatorChar)
if ($outputPath -ieq $baseline -or $outputPath.StartsWith($baseline + [IO.Path]::DirectorySeparatorChar,
        [StringComparison]::OrdinalIgnoreCase)) {
    throw 'The original eight-hour experiment is a read-only baseline. Choose another output directory.'
}
if (!$Resume -and (Test-Path -LiteralPath $OutputDirectory)) { throw 'Choose a fresh output directory.' }
if ($Resume) { $root = (Resolve-Path -LiteralPath $OutputDirectory).Path }
else { $root = (New-Item -ItemType Directory -Path $OutputDirectory).FullName }
$milliseconds = [uint64][Math]::Round($Hours * 3600000)
if ($Seconds) { $milliseconds = [uint64]$Seconds * 1000 }
$common = @('--benchmark',$Size,"$Seed",'phase3',"--scenario=$Scenario",
    '--pruned-initial',"--memory-budget-mib=$MemoryMiB",'--reserve-ms=3000',
    '--feasibility-aware-allocator','--reverse-aid-bounds','--trace-plan',
    "--evaluation-time-reference=28800")
$search = switch ($Strategy) {
    'fixed' { '--long-search-fixed' }
    'neighborhood' { '--neighborhood-search' }
    'neighborhood-greedy' { '--neighborhood-greedy' }
    'exact-hybrid' { '--exact-hybrid' }
    'expanding-hybrid' { '--expanding-hybrid' }
    'coordinated' { '--coordinated-search' }
    default { '--long-search' }
}
$checkpoint = Join-Path $root 'incumbent.json'
$progress = Join-Path $root 'progress.csv'
$manifest = Join-Path $root 'configuration.json'
$configuration = [ordered]@{size=$Size; scenario=$Scenario; seed=$Seed; strategy=$Strategy;
    welfare=$Welfare.IsPresent; executable_sha256=(Get-FileHash -LiteralPath $exe).Hash}
if ($MemoryMiB -ne 1024) { $configuration.memory_budget_mib = $MemoryMiB }
if ($ProtectedWelfare) { $configuration.protected_welfare = $true }
if ($Progressive) {
    if ($Strategy -in 'baseline','exact-hybrid') { throw 'Progressive construction requires a non-exact search strategy.' }
    $configuration.progressive = $true
    $common += '--progressive-initial'
}
if ($ReconstructChains) {
    if ($Strategy -in 'baseline','exact-hybrid') { throw 'Chain reconstruction requires a non-exact search strategy.' }
    $configuration.reconstruct_chains = $true
    $common += '--reconstruct-chains'
}
if ($ExpandedCoordination) {
    if ($Strategy -ne 'coordinated' -or !$ReconstructChains) { throw 'Expanded coordination requires coordinated search and chain reconstruction.' }
    $configuration.expanded_coordination = $true
    $common += '--expanded-coordination'
}
if ($ScalableCoordination) {
    if ($Strategy -in 'baseline','exact-hybrid') { throw 'Scalable coordination requires long search.' }
    $configuration.scalable_coordination = $true
    $common += '--scalable-coordination'
}
$identity = $configuration | ConvertTo-Json -Compress
if ($Resume) {
    if (!(Test-Path -LiteralPath $manifest) -or (Get-Content -LiteralPath $manifest -Raw).Trim() -cne $identity) {
        throw 'Run configuration or executable differs from the original run.'
    }
} else {
    Set-Content -LiteralPath $manifest -Value $identity
}
if ($ProtectedWelfare) { $common += '--protected-welfare' }
elseif ($Welfare) { $common += '--welfare-priority' }
$arguments = $common + "--time-budget-ms=$milliseconds"
if ($Strategy -ne 'baseline') {
    $arguments += @($search,"--checkpoint=$checkpoint","--search-progress=$progress",'--report-seconds=15')
    if ($Resume) { $arguments += '--resume-search' }
} elseif ($Resume) { throw 'The baseline does not write recoverable checkpoints.' }
if ($Resume -and !(Test-Path -LiteralPath $checkpoint)) { throw 'Checkpoint is missing.' }
$log = Join-Path $root ('run-' + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff') + '.log')
& $exe @arguments 2> "$log.stderr" | Tee-Object -FilePath $log
if ($LASTEXITCODE) { throw "Search returned $LASTEXITCODE." }
function Read-LastRecord($Path, $Prefix) {
    Get-Content -LiteralPath $Path | Where-Object { $_.StartsWith($Prefix + ',') } | Select-Object -Last 1
}
$status = Read-LastRecord $log 'ANYTIME'
$outcome = Read-LastRecord $log 'ANYTIME_OUTCOME'
if (!$status) { throw 'Executable returned without a planning result.' }
$simulationLog = $null
if (!$outcome -and $Strategy -ne 'baseline' -and (Test-Path -LiteralPath $checkpoint)) {
    $simulationLog = Join-Path $root "replay-$([IO.Path]::GetFileName($log))"
    & $exe @common $search "--checkpoint=$checkpoint" --replay-checkpoint --time-budget-ms=120000 |
        Tee-Object -FilePath $simulationLog
    if ($LASTEXITCODE) { throw 'Final checkpoint replay failed. The saved incumbent remains available.' }
    $outcome = Read-LastRecord $simulationLog 'ANYTIME_OUTCOME'
}
$s = $status.Split(',')
$result = [ordered]@{configuration=$configuration; requested_additional_seconds=$milliseconds / 1000;
    validated_plan=$s[1] -eq '1'; planning_complete=$s[2] -eq '1'; simulation_complete=[bool]$outcome;
    candidates_evaluated=[long]$s[6]; improvements=[long]$s[7];
    search_process_seconds=[double]$s[11]; peak_working_set_bytes=[long]$s[12]; stop_reason=$s[13];
    stop_stage=$s[14]; search_log=[IO.Path]::GetFileName($log); replay_log=$null; realized=$null}
if ($simulationLog) { $result.replay_log = [IO.Path]::GetFileName($simulationLog) }
$coverage = Read-LastRecord $log 'SEARCH_COVERAGE'
if ($coverage) {
    $fields = $coverage.Split(',')
    $result.search_coverage = [ordered]@{
        routing_state_expansions=[long]$fields[1]; constrained_route_states_expanded=[long]$fields[2];
        route_extensions_examined=[long]$fields[3]; route_extensions_pruned=[long]$fields[4];
        route_extension_pruned_percent=if ($fields[5] -eq 'NA') { $null } else { [double]$fields[5] }
    }
}
$repair = Read-LastRecord $log 'SEARCH_REPAIR'
$coordinated = Read-LastRecord $log 'COORDINATED'
if ($coordinated) {
    $c = $coordinated.Split(',')
    $result.coordinated_search = [ordered]@{
        proposals=[long]$c[2]; local_moves=[long]$c[3]; repeats_skipped=[long]$c[4];
        operator_trials=[long]$c[5]; incumbent_improvements=[long]$c[6]; operator_seconds=[double]$c[7]
    }
}
$phase = Read-LastRecord $log 'PROGRESSIVE_PROFILE'
if ($phase) {
    $p = $phase.Split(',')
    $result.progressive_profile = [ordered]@{
        initial_end_seconds=[double]$p[1]; candidate_start_seconds=[double]$p[2];
        search_start_seconds=[double]$p[3]; construction_deferred=$p[4] -eq '1';
        candidate_scheduler_seconds=[double]$p[5]; candidate_routing_seconds=[double]$p[6];
        candidate_inventory_seconds=[double]$p[7]; candidate_route_calls=[long]$p[8];
        candidate_route_hits=[long]$p[9]; candidate_route_nodes=[long]$p[10]; validation_seconds=[double]$p[11];
        repeated_scheduler_inputs=[long]$p[12]
    }
    if ($p.Count -gt 14) {
        $result.progressive_profile.local_improvement_seconds = [double]$p[13]
        $result.progressive_profile.aid_coordination_seconds = [double]$p[14]
    }
}
if ($repair) {
    $r = $repair.Split(',')
    $result.search_repair = [ordered]@{columns_admitted=[long]$r[2]; columns_evicted=[long]$r[3];
        repeated_construction_inputs=[long]$r[4]; repeated_master_candidates=[long]$r[5];
        repeated_neighborhood_candidates=[long]$r[6]}
}
if ($outcome) {
    $values = $outcome.Split(',')
    $fields = 'legacy','expanded','completed','failed','timely_service','critical_ending','total_ending',
        'unserved','transport','fuel','waste','risk','events_applied','essential_coverage','critical_unserved',
        'delivered','construction_cost','projects','essential_unserved'
    $result.realized = [ordered]@{}
    for ($i=0; $i -lt $fields.Count; ++$i) { $result.realized[$fields[$i]] = [double]$values[$i+1] }
    $outcomeLog = if ($simulationLog) { $simulationLog } else { $log }
    $original = Read-LastRecord $outcomeLog 'ORIGINAL_OUTCOME'
    if ($original) {
        $fields = $original.Split(',')
        $result.realized.original_completed = [long]$fields[1]
        $result.realized.original_obligations = [long]$fields[2]
    }
    $details = Read-LastRecord $outcomeLog 'RESULT'
    if ($details) {
        $detail = $details.Split(',')
        $result.realized.distance = [double]$detail[10]
        $result.realized.graph_nodes_retained_plan_and_simulation = [long]$detail[14]
        $result.realized.unsupported_events = [long]$detail[18]
        $result.realized.replans = [long]$detail[19]
        $result.realized.average_replan_seconds = if ($detail[27] -ne 'NA') { [double]$detail[27] } else { $null }
    }
    $overall = Read-LastRecord $outcomeLog 'LONG_REALIZED_OVERALL'
    $result.realized.experimental_overall = if ($overall) { [double]$overall.Split(',')[1] } else { $null }
}
$rows = @()
if ($Strategy -ne 'baseline' -and (Test-Path -LiteralPath $progress)) {
    $rows = Import-Csv -LiteralPath $progress
    if ($rows) {
        $last = $rows[-1]
        $result.nominal_search = [ordered]@{
            cumulative_seconds=[double]$last.seconds; best_found_seconds=[double]$last.best_found_seconds
            seconds_since_best=[double]$last.last_improvement_seconds
            search_replays=[long]$last.evaluated; feasible_search_replays=[long]$last.feasible
            repeats_skipped=[long]$last.duplicates; external_assigned=[long]$last.assigned
            legacy=[double]$last.legacy; expanded=[double]$last.expanded; timely_service=[double]$last.service
            essential_coverage=[double]$last.coverage; critical_shortage=[double]$last.critical_ending
        }
    }
}
$result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $root 'final-results.json')
if ($rows) {
    $curve = foreach ($second in @(0,60,300,900,1800,3600,7200,14400,28800)) {
        if ($second -gt [double]$rows[-1].seconds + 3) { continue }
        $row = if (!$second) { $rows[0] } else {
            $rows | Where-Object {[double]$_.seconds -le $second} | Select-Object -Last 1
        }
        if ($row) { $row | Select-Object @{n='target_seconds';e={$second}},* }
    }
    $curve | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $root 'milestones.csv')
    $rows | Select-Object @{n='run';e={"$Size-$Seed-$Scenario"}},* |
        Export-Csv -NoTypeInformation -LiteralPath (Join-Path $root 'curve-data.csv')
    & (Join-Path $PSScriptRoot 'Plot-LongSearch.ps1') -ProgressCsv (Join-Path $root 'curve-data.csv') -OutputSvg (Join-Path $root 'convergence.svg')
}
if (!$outcome) { throw 'No completed event simulation. See final-results.json and the run logs.' }
