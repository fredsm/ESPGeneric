# Shared Windows VS Code entry point; delegates all configuration and building to ESPGeneric.
param(
    [Parameter(Mandatory = $true)] [string]$SdkPath,
    [string]$Configuration,
    [ValidateSet('Build', 'Flash', 'Monitor')] [string]$Action = 'Build',
    [string]$Port
)

if ($Action -ne 'Build' -and $Port -notmatch '^COM[1-9][0-9]*$') {
    Write-Error 'Flash and Monitor require an explicit Windows COM port (for example COM5).'
    exit 1
}
if ($Action -eq 'Build' -and $Port) {
    Write-Error 'A serial port is only valid for Flash or Monitor.'
    exit 1
}

if (-not (Test-Path -LiteralPath (Join-Path $SdkPath 'export.ps1') -PathType Leaf)) {
    Write-Error 'Select a valid ESP-IDF v5.5.2 setup with ESP-IDF: Select Current ESP-IDF Version.'
    exit 1
}

# EIM uses this standard Windows tools root; an explicit environment wins.
if (-not $env:IDF_TOOLS_PATH -and (Test-Path -LiteralPath 'C:\Espressif\tools\python_env' -PathType Container)) {
    $env:IDF_TOOLS_PATH = 'C:\Espressif\tools'
}

$projectRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $SdkPath
try {
    . (Join-Path $SdkPath 'export.ps1')
} finally {
    Pop-Location
}

# The existing build frontend verifies the actual SDK version and resolves
# all board/profile selection, avoiding the Windows idf.py.exe launcher.
Set-Location -LiteralPath $projectRoot
$buildArgs = @('tools/build.py')
if ($Configuration) {
    $buildArgs += @('--configuration', $Configuration)
} else {
    $buildArgs += '--interactive'
}
if ($Action -ne 'Build') {
    $buildArgs += @(('--' + $Action.ToLowerInvariant()), '--port', $Port)
}
& python @buildArgs
exit $LASTEXITCODE
