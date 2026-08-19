[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$componentRoot = $PSScriptRoot
$vendorRoot = Join-Path $componentRoot 'Native\vendor'
$ue4ssRoot = Join-Path $vendorRoot 'RE-UE4SS-c2ac2464'
$ue4ssCommit = 'c2ac246447a8bcd92541070cb474044e7a2bbbe6'
$ue4ssRepository = 'https://github.com/UE4SS-RE/RE-UE4SS.git'

if (Test-Path -LiteralPath (Join-Path $ue4ssRoot '.git')) {
    $installedCommit =
        (& git -C $ue4ssRoot rev-parse HEAD).Trim()

    if ($installedCommit -eq $ue4ssCommit) {
        Write-Host 'The pinned UE4SS source is already ready.'
        return
    }

    throw "Native\vendor contains UE4SS commit $installedCommit instead of $ue4ssCommit. Move that checkout aside before bootstrapping."
}

if (Test-Path -LiteralPath $ue4ssRoot) {
    throw 'Native\vendor\RE-UE4SS-c2ac2464 already exists but is not a Git checkout.'
}

New-Item -ItemType Directory -Path $vendorRoot -Force |
    Out-Null

# I fetch the exact loader revision instead of letting today's latest build
# quietly reinterpret yesterday's Unreal objects. That would be adventurous.
& git clone --filter=blob:none --no-checkout $ue4ssRepository $ue4ssRoot
if ($LASTEXITCODE -ne 0) {
    throw 'UE4SS could not be downloaded.'
}

& git -C $ue4ssRoot checkout $ue4ssCommit
if ($LASTEXITCODE -ne 0) {
    throw 'The pinned UE4SS commit could not be checked out.'
}

& git -C $ue4ssRoot submodule update --init --recursive
if ($LASTEXITCODE -ne 0) {
    throw 'UE4SS submodules could not be prepared.'
}

Write-Host "Pinned UE4SS source ready: $ue4ssRoot"
