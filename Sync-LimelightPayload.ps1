[CmdletBinding()]
param(
    [string]$PayloadDirectory =
        (Join-Path $PSScriptRoot 'artifacts\payload'),

    [string]$LimelightRoot =
        (Join-Path $PSScriptRoot '..\Limelight')
)

$ErrorActionPreference = 'Stop'

$limelightProject =
    Join-Path $LimelightRoot 'Limelight.csproj'

if (-not (Test-Path -LiteralPath $limelightProject -PathType Leaf)) {
    throw "'$LimelightRoot' is not a Limelight source directory."
}

$manifestPath =
    Join-Path $PayloadDirectory 'multiplayer-manifest.json'

if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw 'Build the LimelightMP payload before synchronising it.'
}

$manifest =
    Get-Content -LiteralPath $manifestPath -Raw |
        ConvertFrom-Json

$files = @(
    [pscustomobject]@{ Name = 'host.lua'; Entry = $manifest.hostScript },
    [pscustomobject]@{ Name = 'client.lua'; Entry = $manifest.clientScript },
    [pscustomobject]@{ Name = 'LimelightMPNative.dll'; Entry = $manifest.nativeBridge },
    [pscustomobject]@{ Name = 'LimelightMPRelay.exe'; Entry = $manifest.relay },
    [pscustomobject]@{ Name = 'LimelightMPUI.pak'; Entry = $manifest.uiPak },
    [pscustomobject]@{ Name = 'LimelightMPUI.utoc'; Entry = $manifest.uiUtoc },
    [pscustomobject]@{ Name = 'LimelightMPUI.ucas'; Entry = $manifest.uiUcas }
)

foreach ($file in $files) {
    $path = Join-Path $PayloadDirectory $file.Name

    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "The packaged payload is missing $($file.Name)."
    }

    $actualFile = Get-Item -LiteralPath $path
    $actualHash =
        (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash

    if ($actualFile.Length -ne [long]$file.Entry.size -or
        $actualHash -ne [string]$file.Entry.sha256) {
        throw "$($file.Name) does not match the generated manifest."
    }
}

$destination =
    Join-Path $LimelightRoot 'Payloads\Multiplayer'
New-Item -ItemType Directory -Path $destination -Force |
    Out-Null

foreach ($file in $files) {
    Copy-Item -LiteralPath (Join-Path $PayloadDirectory $file.Name) `
        -Destination (Join-Path $destination $file.Name) `
        -Force
}

Copy-Item -LiteralPath $manifestPath `
    -Destination (Join-Path $destination 'multiplayer-manifest.json') `
    -Force

Write-Host "Limelight now bundles LimelightMP $($manifest.version) protocol $($manifest.protocolVersion)."
