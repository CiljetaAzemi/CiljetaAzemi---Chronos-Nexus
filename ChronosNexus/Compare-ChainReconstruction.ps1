param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a fresh comparison directory.' }
$root = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$runner = Join-Path $PSScriptRoot 'Run-LongSearch.ps1'
$cases = @(
    @{Size='small'; Scenario='dynamic'; Seed=20261217; Seconds=16; Strategy='expanding-hybrid'},
    @{Size='medium'; Scenario='scarcity'; Seed=20271117; Seconds=18; Strategy='coordinated'},
    @{Size='large'; Scenario='dynamic'; Seed=20271119; Seconds=26; Strategy='fixed'},
    @{Size='extreme'; Scenario='standard'; Seed=20271121; Seconds=26; Strategy='fixed'},
    @{Size='small'; Scenario='production-cut'; Seed=20271129; Seconds=12; Strategy='expanding-hybrid'},
    @{Size='medium'; Scenario='production-cut'; Seed=20271129; Seconds=15; Strategy='coordinated'}
)
foreach ($case in $cases) {
    foreach ($mode in 'baseline', 'chains') {
        $out = Join-Path $root "$($case.Size)-$($case.Scenario)-$mode"
        $larger = $case.Size -ne 'small'
        try {
            & $runner @case -Executable $Executable -OutputDirectory $out -Welfare -Progressive:$larger `
                -ProtectedWelfare:$larger -ReconstructChains:($mode -eq 'chains') *> "$out.log"
        } catch {
            Write-Warning "$out did not complete. $($_.Exception.Message)"
        }
    }
}
