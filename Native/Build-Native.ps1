[CmdletBinding()]
param(
    [switch]$Clean,
    [switch]$BuildOnly,
    [switch]$Configure
)

$ErrorActionPreference = 'Stop'

$projectRoot = $PSScriptRoot
# Ninja's build lock can stall inside a OneDrive-synchronized folder. Keep the
# disposable compiler output in the local temp directory and package only the
# finished mod back into the project.
$buildRoot = Join-Path ([System.IO.Path]::GetTempPath()) 'LimelightMPNative-Standalone-UE4SS-c2ac2464'
$packageRoot = Join-Path $projectRoot 'Build\LimelightMPNative\Mods\LimelightMPNative'
$ue4ssRoot =
    Join-Path $projectRoot 'vendor\RE-UE4SS-c2ac2464'

if ($BuildOnly -and ($Clean -or $Configure)) {
    throw 'BuildOnly cannot be combined with Clean or Configure.'
}

if (-not (Test-Path -LiteralPath (Join-Path $ue4ssRoot 'CMakeLists.txt'))) {
    throw 'Pinned UE4SS source is missing. Run ..\Bootstrap-Dependencies.ps1 first.'
}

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
$bundledCmake =
    Join-Path $visualStudioRoot `
        'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'

if ($Clean -and (Test-Path -LiteralPath $buildRoot)) {
    Remove-Item -LiteralPath $buildRoot -Recurse -Force
}

$cmakeCache = Join-Path $buildRoot 'CMakeCache.txt'
if ($BuildOnly -and -not (Test-Path -LiteralPath $cmakeCache)) {
    throw 'The native build has not been configured yet. Run Build-Native.ps1 once without BuildOnly.'
}

# I keep the expensive dependency configuration until it is actually stale.
# Configure forces a refresh when we change CMake files or pinned dependencies.
$shouldConfigure =
    -not $BuildOnly -and
    ($Clean -or $Configure -or -not (Test-Path -LiteralPath $cmakeCache))

# Import Visual Studio's x64 compiler, SDK, and library paths. NMake avoids an
# MSBuild bug triggered by duplicate Path/PATH entries in some launcher shells
# and does not use Ninja's build lock.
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
    $value = $line.Substring($separator + 1)

    if (-not $importedNames.Add($name)) {
        continue
    }

    [System.Environment]::SetEnvironmentVariable($name, $value, 'Process')
}

$cmake =
    if (Test-Path -LiteralPath $bundledCmake) {
        $bundledCmake
    }
    else {
        (Get-Command cmake.exe -ErrorAction Stop).Source
    }

$nmake = (Get-Command nmake.exe -ErrorAction Stop).Source
$compiler = (Get-Command cl.exe -ErrorAction Stop).Source
$assembler = (Get-Command ml64.exe -ErrorAction Stop).Source
$resourceCompiler = (Get-Command rc.exe -ErrorAction Stop).Source
$manifestTool = (Get-Command mt.exe -ErrorAction Stop).Source
$rustCompiler = (Get-Command rustc.exe -ErrorAction Stop).Source
$rustCargo = (Get-Command cargo.exe -ErrorAction Stop).Source

# CMake writes these values into generated source files. Forward slashes keep
# Windows paths from becoming accidental \P and \U escape sequences.
$nmake = $nmake.Replace('\', '/')
$compiler = $compiler.Replace('\', '/')
$assembler = $assembler.Replace('\', '/')
$resourceCompiler = $resourceCompiler.Replace('\', '/')
$manifestTool = $manifestTool.Replace('\', '/')
$rustCompiler = $rustCompiler.Replace('\', '/')
$rustCargo = $rustCargo.Replace('\', '/')

if ($shouldConfigure) {
    # Corrosion 0.3 treats Rust's MSVC /defaultlib switch as a file dependency
    # under NMake. The C++ target already links the MSVC CRT.
    & $cmake -S $projectRoot -B $buildRoot -G 'NMake Makefiles' `
        "-DCMAKE_MAKE_PROGRAM=$nmake" `
        "-DCMAKE_C_COMPILER=$compiler" `
        "-DCMAKE_CXX_COMPILER=$compiler" `
        "-DCMAKE_ASM_MASM_COMPILER=$assembler" `
        "-DCMAKE_RC_COMPILER=$resourceCompiler" `
        "-DCMAKE_MT=$manifestTool" `
        "-DRust_COMPILER=$rustCompiler" `
        "-DRust_CARGO=$rustCargo" `
        '-DRust_CARGO_TARGET_LINK_NATIVE_LIBS=kernel32;ntdll;userenv;ws2_32;dbghelp' `
        '-DLIMELIGHTMP_OFFLINE_DEPENDENCIES=OFF' `
        '-DCMAKE_BUILD_TYPE=Game__Shipping__Win64'
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configuration failed with exit code $LASTEXITCODE."
    }
}

# The first configure may download missing source. Every actual compile is
# sealed to that completed cache, which keeps repeat builds quick and boring.
& $cmake -S $projectRoot -B $buildRoot `
    '-DLIMELIGHTMP_OFFLINE_DEPENDENCIES=ON'
if ($LASTEXITCODE -ne 0) {
    throw "Offline CMake configuration failed with exit code $LASTEXITCODE."
}

& $cmake --build $buildRoot --target LimelightMPNative --parallel
if ($LASTEXITCODE -ne 0) {
    throw "Native build failed with exit code $LASTEXITCODE."
}

$builtDll = Join-Path $buildRoot 'Output\Game__Shipping__Win64\LimelightMPNative\bin\main.dll'
if (-not (Test-Path -LiteralPath $builtDll)) {
    $builtDll = Get-ChildItem -LiteralPath $buildRoot -Filter main.dll -Recurse |
        Where-Object { $_.FullName -notlike '*vendor*' } |
        Select-Object -First 1 -ExpandProperty FullName
}

if (-not $builtDll -or -not (Test-Path -LiteralPath $builtDll)) {
    throw 'The build succeeded, but main.dll could not be located.'
}

$dllsRoot = Join-Path $packageRoot 'dlls'
New-Item -ItemType Directory -Path $dllsRoot -Force | Out-Null
Copy-Item -LiteralPath $builtDll -Destination (Join-Path $dllsRoot 'main.dll') -Force
New-Item -ItemType File -Path (Join-Path $packageRoot 'enabled.txt') -Force | Out-Null

Write-Host "LimelightMPNative package ready: $packageRoot"
