param([Parameter(Mandatory)][string]$OutputZip)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputZip)
if ([IO.Path]::GetExtension($output) -ine '.zip' -or (Test-Path -LiteralPath $output) -or
    $output -match '(?i)(^|[\\/])submission-eight-hour([\\/]|$)') {
    throw 'Choose a fresh ZIP outside the original experiment directory.'
}
$tracked = @(git -C $project ls-files -- ChronosNexus)
if ($LASTEXITCODE -or !$tracked) { throw 'Could not list project sources.' }
$files = @($tracked | Where-Object { $_ -match '\.(cpp|h|hpp)$|(^|/)(LICENSE|COPYING)([._-].*)?$' })
$files += 'ChronosNexus/CMakeLists.txt', 'kaggle/run.py', 'kaggle/fixed_work.py'
$files += 'kaggle/compliance_preflight.py', 'kaggle/test_compliance_preflight.py'
$files += 'ChronosNexus/examples/scenario.json', 'ChronosNexus/examples/replanning.json', 'ChronosNexus/examples/shortage.json'
$archive = [IO.Compression.ZipFile]::Open($output, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in $files) {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,
            (Join-Path $project $file), $file) | Out-Null
    }
} finally {
    $archive.Dispose()
}
Get-FileHash -LiteralPath $output
