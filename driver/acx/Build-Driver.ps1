[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$solution = Join-Path $PSScriptRoot "MixPilotAcx.sln"
if (-not (Test-Path $solution)) {
    throw "ACX solution not found: $solution"
}

$msbuild = Get-Command msbuild.exe -ErrorAction SilentlyContinue
if (-not $msbuild) {
    $msbuild = Get-Command msbuild -ErrorAction SilentlyContinue
}
if (-not $msbuild) {
    throw "MSBuild was not found. Install Visual Studio 2022 with the Windows Driver Kit integration."
}

& $msbuild.Source $solution /m /t:Build "/p:Configuration=$Configuration" "/p:Platform=x64" /verbosity:minimal
if ($LASTEXITCODE -ne 0) {
    throw "ACX driver build failed with exit code $LASTEXITCODE."
}

Write-Host "MixPilot ACX driver build completed. The package is not signed or installed."
