[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [switch]$SkipRestore
)

$ErrorActionPreference = "Stop"
$solution = Join-Path $PSScriptRoot "MixPilotAcx.sln"
$packagesConfig = Join-Path $PSScriptRoot "packages.config"
$packagesDirectory = Join-Path $PSScriptRoot "packages"

if (-not (Test-Path $solution)) {
    throw "ACX solution not found: $solution"
}
if (-not (Test-Path $packagesConfig)) {
    throw "WDK package manifest not found: $packagesConfig"
}

if (-not $SkipRestore) {
    $nuget = Get-Command nuget.exe -ErrorAction SilentlyContinue
    if (-not $nuget) {
        $nuget = Get-Command nuget -ErrorAction SilentlyContinue
    }
    if (-not $nuget) {
        throw "NuGet CLI was not found. Install NuGet or run 'nuget restore packages.config -PackagesDirectory packages' first."
    }

    & $nuget.Source restore $packagesConfig -PackagesDirectory $packagesDirectory
    if ($LASTEXITCODE -ne 0) {
        throw "WDK NuGet restore failed with exit code $LASTEXITCODE."
    }
}

$requiredWdkProps = Join-Path $packagesDirectory "Microsoft.Windows.WDK.x64.10.0.28000.3231\build\native\Microsoft.Windows.WDK.x64.props"
if (-not (Test-Path $requiredWdkProps)) {
    throw "WDK NuGet props are missing: $requiredWdkProps. Restore packages.config before building."
}

$msbuild = Get-Command msbuild.exe -ErrorAction SilentlyContinue
if (-not $msbuild) {
    $msbuild = Get-Command msbuild -ErrorAction SilentlyContinue
}
if (-not $msbuild) {
    throw "MSBuild was not found. Install Visual Studio 2026 with Desktop C++ and Windows Driver development tools."
}

Push-Location $PSScriptRoot
try {
    & $msbuild.Source $solution /m /t:Build "/p:Configuration=$Configuration" "/p:Platform=x64" /p:SignMode=Off /verbosity:minimal
    if ($LASTEXITCODE -ne 0) {
        throw "ACX driver build failed with exit code $LASTEXITCODE."
    }
}
finally {
    Pop-Location
}

Write-Host "MixPilot ACX driver build completed. The package is unsigned and has not been installed."
