param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('small','medium','large','extreme')][string]$Size = 'large',
    [ValidateSet('standard','scarcity','production-cut','dynamic')][string]$Scenario = 'dynamic',
    [uint32]$Seed = 20271119,
    [ValidateRange(5,4294967)][int]$Seconds = 60,
    [ValidateRange(1,1048576)][int]$MemoryMiB = 1024
)

$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a fresh comparison directory.' }
$root = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$runner = Join-Path $PSScriptRoot 'Run-LongSearch.ps1'

$summary = foreach ($mode in 'indexed', 'fixed', 'progressive') {
    $out = Join-Path $root $mode
    $strategy = if ($mode -eq 'indexed') { 'baseline' } else { 'fixed' }
    $failure = $null
    try {
        $options = @{
            Executable=$Executable; OutputDirectory=$out; Size=$Size; Scenario=$Scenario; Seed=$Seed
            Seconds=$Seconds; MemoryMiB=$MemoryMiB; Strategy=$strategy; Welfare=$true
            Progressive=$mode -eq 'progressive'
        }
        Write-Verbose "Running $mode on $Size with seed $Seed."
        & $runner @options | Out-Null
    } catch {
        $failure = $_.Exception.Message
    }
    $resultPath = Join-Path $out 'final-results.json'
    $result = if (Test-Path -LiteralPath $resultPath) { Get-Content -LiteralPath $resultPath -Raw | ConvertFrom-Json }
    $log = if ($result) { Join-Path $out $result.search_log }
    $routing = $null
    $incumbent = $null
    if ($log) {
        $routing = (Select-String -LiteralPath $log -Pattern '^INITIAL_PROFILE,' | Select-Object -Last 1).Line -split ','
        $incumbent = (Select-String -LiteralPath $log -Pattern '^INCUMBENT,' | Select-Object -Last 1).Line -split ','
    }
    [pscustomobject]@{
        size=$Size; scenario=$Scenario; seed=$Seed; budget_s=$Seconds; memory_mib=$MemoryMiB
        mode=$mode; engine_s=$result.search_process_seconds; peak_bytes=$result.peak_working_set_bytes
        stop_stage=$result.stop_stage; validated=$result.validated_plan; simulated=$result.simulation_complete
        completed=$result.realized.completed; failed=$result.realized.failed
        nominal_unassigned=if ($incumbent.Count -gt 6) { $incumbent[6] }
        nominal_expanded=if ($incumbent.Count -gt 3) { $incumbent[3] }
        realized_expanded=$result.realized.expanded; timely_service=$result.realized.timely_service
        critical_shortage=$result.realized.critical_ending; total_shortage=$result.realized.total_ending
        unmet_consumption=$result.realized.unserved; essential_coverage=$result.realized.essential_coverage
        evaluated=$result.candidates_evaluated; improvements=$result.improvements
        initial_route_calls=if ($routing.Count -gt 5) { $routing[3] }
        initial_nodes=if ($routing.Count -gt 5) { $routing[5] }
        initial_routing_s=if ($routing.Count -gt 11) { $routing[10] }
        initial_inventory_s=if ($routing.Count -gt 11) { $routing[11] }
        initial_stock_prunes=if ($routing.Count -gt 20) { $routing[20] }
        search_start_s=$result.progressive_profile.search_start_seconds
        candidate_routes=$result.progressive_profile.candidate_route_calls
        candidate_cache_hits=$result.progressive_profile.candidate_route_hits
        validation_s=$result.progressive_profile.validation_seconds
        executable_sha256=$result.configuration.executable_sha256; error=$failure
    }
}
$summary | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $root 'comparison.csv')
$summary
