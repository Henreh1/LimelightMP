[CmdletBinding()]
param(
    [string]$OutputDirectory =
        (Join-Path $PSScriptRoot 'artifacts\payload'),

    [switch]$SkipBuild,

    [string]$RelayBinary,

    [string]$NativeBinary,

    [string]$UiPayloadDirectory =
        (Join-Path $PSScriptRoot '..\LimelightMPAssets\Payload'),

    [switch]$SyncToLimelight,

    [string]$LimelightRoot =
        (Join-Path $PSScriptRoot '..\Limelight')
)

$ErrorActionPreference = 'Stop'

$componentRoot = $PSScriptRoot
$version =
    (Get-Content -LiteralPath (Join-Path $componentRoot 'VERSION') -Raw).Trim()
$protocolVersion =
    [int](Get-Content -LiteralPath (Join-Path $componentRoot 'PROTOCOL_VERSION') -Raw).Trim()
$protocolHeader =
    Get-Content -LiteralPath (Join-Path $componentRoot 'Relay\protocol.hpp') -Raw

if ($protocolHeader -notmatch
    "protocol_version\s*=\s*$protocolVersion\s*;") {
    throw 'PROTOCOL_VERSION does not match Relay\protocol.hpp.'
}

if (-not $SkipBuild) {
    & (Join-Path $componentRoot 'Relay\Build-Relay.ps1')
    & (Join-Path $componentRoot 'Native\Build-Native.ps1')
}

if ([string]::IsNullOrWhiteSpace($RelayBinary)) {
    $RelayBinary =
        Join-Path $componentRoot 'Relay\Build\LimelightMPRelay.exe'
}

if ([string]::IsNullOrWhiteSpace($NativeBinary)) {
    $embeddedNative =
        Join-Path $LimelightRoot 'Payloads\Multiplayer\LimelightMPNative.dll'
    if ($SkipBuild -and (Test-Path -LiteralPath $embeddedNative -PathType Leaf)) {
        # I said skip the native build, so I reuse the byte-for-byte bridge that
        # Limelight already trusts instead of adopting a stray workshop DLL.
        $NativeBinary = $embeddedNative
    }
    else {
        $NativeBinary =
            Join-Path $componentRoot 'Native\Build\LimelightMPNative\Mods\LimelightMPNative\dlls\main.dll'
    }
}

$sources = [ordered]@{
    'host.lua' = Join-Path $componentRoot 'Runtime\host.lua'
    'client.lua' = Join-Path $componentRoot 'Runtime\client.lua'
    'LimelightMPNative.dll' = $NativeBinary
    'LimelightMPRelay.exe' = $RelayBinary
    'LimelightMPUI.pak' = Join-Path $UiPayloadDirectory 'LimelightMPUI.pak'
    'LimelightMPUI.utoc' = Join-Path $UiPayloadDirectory 'LimelightMPUI.utoc'
    'LimelightMPUI.ucas' = Join-Path $UiPayloadDirectory 'LimelightMPUI.ucas'
}

foreach ($source in $sources.GetEnumerator()) {
    if (-not (Test-Path -LiteralPath $source.Value -PathType Leaf)) {
        throw "The payload source '$($source.Value)' does not exist. Build it first or provide an explicit binary path."
    }
}

New-Item -ItemType Directory -Path $OutputDirectory -Force |
    Out-Null

foreach ($source in $sources.GetEnumerator()) {
    Copy-Item -LiteralPath $source.Value `
        -Destination (Join-Path $OutputDirectory $source.Key) `
        -Force
}

function New-PayloadEntry {
    param(
        [Parameter(Mandatory)]
        [string]$FileName,

        [Parameter(Mandatory)]
        [string]$ResourceName
    )

    $path = Join-Path $OutputDirectory $FileName
    $file = Get-Item -LiteralPath $path

    return [ordered]@{
        resourceName = $ResourceName
        size = $file.Length
        sha256 = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
    }
}

$sourceCommit = 'working-tree'
$sourceDirty = $true

try {
    $candidateCommit =
        (& git -C $componentRoot rev-parse HEAD 2>$null).Trim()
    $commitResolved = $LASTEXITCODE -eq 0

    if ($commitResolved -and
        -not [string]::IsNullOrWhiteSpace($candidateCommit)) {
        $sourceCommit = $candidateCommit
        $sourceDirty =
            [bool](& git -C $componentRoot status --porcelain -- .)
    }
}
catch {
    # I leave the honest working-tree label when this component has not had its
    # first commit yet. A fictional commit hash would look impressive, though.
}

$manifest = [ordered]@{
    schemaVersion = 1
    version = $version
    protocolVersion = $protocolVersion
    sourceCommit = $sourceCommit
    sourceDirty = $sourceDirty
    ue4ssVersion = '3.0.1-1009'
    ue4ssCommit = 'c2ac246447a8bcd92541070cb474044e7a2bbbe6'
    hostScript = New-PayloadEntry 'host.lua' 'Limelight.Payloads.Multiplayer.host.lua'
    clientScript = New-PayloadEntry 'client.lua' 'Limelight.Payloads.Multiplayer.client.lua'
    nativeBridge = New-PayloadEntry 'LimelightMPNative.dll' 'Limelight.Payloads.Multiplayer.LimelightMPNative.dll'
    relay = New-PayloadEntry 'LimelightMPRelay.exe' 'Limelight.Payloads.Multiplayer.LimelightMPRelay.exe'
    uiPak = New-PayloadEntry 'LimelightMPUI.pak' 'Limelight.Payloads.Multiplayer.LimelightMPUI.pak'
    uiUtoc = New-PayloadEntry 'LimelightMPUI.utoc' 'Limelight.Payloads.Multiplayer.LimelightMPUI.utoc'
    uiUcas = New-PayloadEntry 'LimelightMPUI.ucas' 'Limelight.Payloads.Multiplayer.LimelightMPUI.ucas'
}

$manifestPath =
    Join-Path $OutputDirectory 'multiplayer-manifest.json'
$manifestJson =
    $manifest | ConvertTo-Json -Depth 6

[System.IO.File]::WriteAllText(
    $manifestPath,
    $manifestJson + [Environment]::NewLine,
    [System.Text.UTF8Encoding]::new($false))

Write-Host "LimelightMP $version protocol $protocolVersion payload ready: $OutputDirectory"

if ($SyncToLimelight) {
    & (Join-Path $componentRoot 'Sync-LimelightPayload.ps1') `
        -PayloadDirectory $OutputDirectory `
        -LimelightRoot $LimelightRoot
}
