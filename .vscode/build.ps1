param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",

    [ValidateSet("x64")]
    [string]$Platform = "x64"
)

$ErrorActionPreference = "Stop"
$vswhereCandidates = @(
    (Join-Path ${Env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"),
    (Join-Path $Env:ProgramFiles "Microsoft Visual Studio\Installer\vswhere.exe")
) | Where-Object { $_ -and (Test-Path $_) }

$vswhere = $vswhereCandidates | Select-Object -First 1
if (-not $vswhere) {
    throw "vswhere.exe not found. Install Visual Studio with Desktop development with C++."
}

$installationPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installationPath) {
    throw "No Visual Studio installation with MSVC x64 tools found."
}

$msbuild = Join-Path $installationPath "MSBuild\Current\Bin\MSBuild.exe"
if (-not (Test-Path $msbuild)) {
    throw "MSBuild not found: $msbuild"
}

$workspace = Split-Path -Parent $PSScriptRoot
$solution = Join-Path $workspace "mzj\Museum.sln"
& $msbuild $solution "/t:Build" "/m" "/v:minimal" "/p:Configuration=$Configuration" "/p:Platform=$Platform"
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
