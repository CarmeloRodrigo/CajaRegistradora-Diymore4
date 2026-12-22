param([Parameter(ValueFromRemainingArguments=$true)][string[]]$PioArgs)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$sibling = Join-Path (Split-Path -Parent $project) 'CajaRegistradora'
$local = Join-Path $project '.venv\Scripts\pio.exe'
$shared = Join-Path $sibling '.venv\Scripts\pio.exe'
if (Test-Path -LiteralPath $local) {
    $pio = $local
    $env:PLATFORMIO_CORE_DIR = Join-Path $project '.pio-core'
} elseif (Test-Path -LiteralPath $shared) {
    $pio = $shared
    $env:PLATFORMIO_CORE_DIR = Join-Path $sibling '.pio-core'
} else {
    $pio = 'pio'
}
$env:PYTHONUTF8 = '1'
$env:PYTHONIOENCODING = 'utf-8'
Set-Location -LiteralPath $project
& $pio @PioArgs
exit $LASTEXITCODE
