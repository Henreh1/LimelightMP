[CmdletBinding()]
param(
    [ValidatePattern('^[A-Za-z0-9_.-]+\.exe$')]
    [string]$OutputName = 'LimelightMPRelay.exe'
)

$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$outputRoot = Join-Path $projectRoot 'Build'
$vswhere =
    Join-Path ${env:ProgramFiles(x86)} `
        'Microsoft Visual Studio\Installer\vswhere.exe'

if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio Installer could not be found. Install the Desktop development with C++ workload.'
}

$visualStudioRoot =
    (& $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath).Trim()

if ([string]::IsNullOrWhiteSpace($visualStudioRoot)) {
    throw 'Visual Studio 2022 with the C++ toolchain is required.'
}

$vsDevCmd =
    Join-Path $visualStudioRoot 'Common7\Tools\VsDevCmd.bat'

$devEnvironment = & $env:ComSpec /d /s /c "`"$vsDevCmd`" -arch=x64 -host_arch=x64 >nul && set"
$importedNames =
    [System.Collections.Generic.HashSet[string]]::new(
        [System.StringComparer]::OrdinalIgnoreCase)

foreach ($line in $devEnvironment) {
    $separator = $line.IndexOf('=')
    if ($separator -le 0) {
        continue
    }

    $name = $line.Substring(0, $separator)

    # A few launchers preserve both PATH and Path. VsDevCmd emits
    # the useful compiler PATH first, so I keep the first spelling I meet.
    if (-not $importedNames.Add($name)) {
        continue
    }

    [System.Environment]::SetEnvironmentVariable(
        $name,
        $line.Substring($separator + 1),
        'Process')
}

$compiler =
    (Get-Command cl.exe -ErrorAction Stop).Source

New-Item -ItemType Directory -Path $outputRoot -Force | Out-Null
& $compiler `
    /nologo `
    /std:c++20 `
    /EHsc `
    /O2 `
    /Brepro `
    /W4 `
    /DUNICODE `
    /D_UNICODE `
    "/I$projectRoot" `
    (Join-Path $projectRoot 'relay.cpp') `
    "/Fe:$outputRoot\$OutputName" `
    "/Fo:$outputRoot\$([System.IO.Path]::GetFileNameWithoutExtension($OutputName)).obj" `
    /link /Brepro ws2_32.lib xinput.lib user32.lib
if ($LASTEXITCODE -ne 0) {
    throw "LimelightMP relay build failed with exit code $LASTEXITCODE."
}

Write-Host "LimelightMP relay ready: $outputRoot\$OutputName"
