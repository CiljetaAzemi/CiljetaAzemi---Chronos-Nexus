param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [switch]$GuardChecks
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $Executable).Path
if (Test-Path $OutputDirectory) { throw "Choose a fresh output directory." }
$out = (New-Item -ItemType Directory $OutputDirectory).FullName
$cases = @(
    @('small', 20261217, 'dynamic', 7000, 2000),
    @('small', 20261218, 'scarcity', 7000, 2000),
    @('small', 20261219, 'standard', 7000, 2000),
    @('medium', 20271117, 'scarcity', 12000, 3000),
    @('medium', 20271118, 'dynamic', 12000, 3000),
    @('medium', 20271119, 'standard', 12000, 3000)
)
if ($GuardChecks) {
    $cases = @(@('large', 20271119, 'dynamic', 30000, 3000),
               @('extreme', 20271121, 'standard', 60000, 20000))
}
$manifest = @()
foreach ($case in $cases) {
    $size, $seed, $scenario, $ms, $reserve = $case
    $regimes = if ($GuardChecks) { @('timed') } else { @('fixed', 'timed') }
    foreach ($regime in $regimes) {
        $modes = if ($GuardChecks) { @('off', 'selective') }
            elseif ($seed % 2) { @('off', 'paths', 'constrained', 'bounds') }
            else { @('bounds', 'constrained', 'paths', 'off') }
        foreach ($mode in $modes) {
            $stem = Join-Path $out "$size-$seed-$scenario-$regime-$mode"
            $options = @('--benchmark', $size, $seed, 'phase3', "--scenario=$scenario",
                '--diverse-infrastructure', '--memory-budget-mib=1024', '--protected-welfare',
                '--pruned-initial', '--feasibility-aware-allocator', '--reverse-aid-bounds')
            if ($regime -eq 'timed') {
                $options += @("--time-budget-ms=$ms", "--reserve-ms=$reserve",
                    '--coordinated-search', '--scalable-coordination', '--progressive-initial',
                    ('--search-progress="' + $stem + '.csv"'), '--report-seconds=1')
            }
            if ($mode -eq 'selective') { $options += '--candidate-route-cache' }
            elseif ($mode -ne 'off') { $options += "--candidate-route-cache=$mode" }
            $watch = [Diagnostics.Stopwatch]::StartNew()
            $processArgs = @{ FilePath = $exe; ArgumentList = $options; RedirectStandardOutput = "$stem.log";
                RedirectStandardError = "$stem.err"; WindowStyle = 'Hidden'; PassThru = $true }
            $p = Start-Process @processArgs
            $timeout = !$p.WaitForExit(75000)
            if ($timeout) { $p.Kill(); $p.WaitForExit() }
            "BENCH_EXIT,$($p.ExitCode),$($watch.Elapsed.TotalSeconds),$timeout" | Add-Content "$stem.log"
            $manifest += [pscustomobject]@{ file = (Split-Path $stem -Leaf); arguments = ($options -join ' ');
                exit = $p.ExitCode; timeout = $timeout; wall_seconds = $watch.Elapsed.TotalSeconds }
            $manifest | Export-Csv (Join-Path $out 'manifest.csv') -NoTypeInformation
            Write-Output "$(Split-Path $stem -Leaf) exit=$($p.ExitCode) timeout=$timeout"
        }
    }
}
