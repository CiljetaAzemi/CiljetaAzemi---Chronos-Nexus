param(
    [Parameter(Mandatory)][string]$Control,
    [Parameter(Mandatory)][string]$Candidate,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('small','medium')][string[]]$Sizes = @('small','medium'),
    [ValidateRange(5,1800)][int[]]$Budgets = @(120,300,900),
    [ValidateRange(1,10)][int]$Repeats = 1
)

$ErrorActionPreference = 'Stop'
$controlExe = (Resolve-Path -LiteralPath $Control).Path
$candidateExe = (Resolve-Path -LiteralPath $Candidate).Path
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a fresh output directory.' }
$root = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$runner = Join-Path $PSScriptRoot 'Run-LongSearch.ps1'
foreach ($size in $Sizes) {
    $medium = $size -eq 'medium'
    $case = if ($medium) {
        @{Scenario='scarcity'; Seed=20271117; Strategy='coordinated'}
    } else {
        @{Scenario='production-cut'; Seed=20271129; Strategy='expanding-hybrid'}
    }
    foreach ($seconds in $Budgets) {
        foreach ($repeat in 1..$Repeats) {
            $variants = if ($repeat % 2) { @('control','candidate') } else { @('candidate','control') }
            foreach ($variant in $variants) {
                $exe = if ($variant -eq 'control') { $controlExe } else { $candidateExe }
                $out = Join-Path $root "$size-$seconds-$repeat-$variant"
                try {
                    & $runner @case -Size $size -Seconds $seconds -Executable $exe -OutputDirectory $out `
                        -Welfare -Progressive:$medium -ProtectedWelfare:$medium -ReconstructChains *> "$out.log"
                } catch {
                    Write-Warning "$out failed. $($_.Exception.Message)"
                }
            }
        }
    }
}
