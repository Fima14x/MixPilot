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

# The NuGet WDK layout includes the driver tools under its Windows Kits-style c\\bin tree,
# but fresh GitHub runners do not necessarily expose those executables through PATH.
$stampInfCandidates = @(Get-ChildItem -Path $packagesDirectory -Recurse -File -Filter stampinf.exe -ErrorAction SilentlyContinue)
$stampInf = $stampInfCandidates |
    Where-Object { $_.Directory.Name -ieq "x64" } |
    Select-Object -First 1
if (-not $stampInf) {
    $stampInf = $stampInfCandidates | Select-Object -First 1
}
if (-not $stampInf) {
    throw "stampinf.exe was not found inside the restored WDK/SDK NuGet packages under $packagesDirectory."
}
$stampInfDirectory = Split-Path -Parent $stampInf.FullName
$env:PATH = "$stampInfDirectory;$env:PATH"
Write-Host "Using StampInf: $($stampInf.FullName)"

# The WDK NuGet x64 package ships x64 InfVerif.dll, not its x86 counterpart.
# Use 64-bit MSBuild so the WDK tasks resolve the matching x64 verification tools.
$msbuildPath = $null
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $resolved = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\amd64\MSBuild.exe' |
        Select-Object -First 1
    if ($resolved -and (Test-Path $resolved)) {
        $msbuildPath = $resolved
    }
}

# If MSBuild is already on PATH, accept it only when the executable is the
# 64-bit host or when its sibling amd64 executable can be located.
if (-not $msbuildPath) {
    $candidate = (Get-Command msbuild.exe -ErrorAction SilentlyContinue).Source
    if (-not $candidate) {
        $candidate = (Get-Command msbuild -ErrorAction SilentlyContinue).Source
    }
    if ($candidate -and $candidate -match '\\amd64\\MSBuild\.exe$') {
        $msbuildPath = $candidate
    } elseif ($candidate) {
        $amd64Candidate = Join-Path (Split-Path -Parent $candidate) "amd64\MSBuild.exe"
        if (Test-Path $amd64Candidate) {
            $msbuildPath = $amd64Candidate
        }
    }
}

if (-not $msbuildPath) {
    throw "64-bit MSBuild was not found. Install Visual Studio with Desktop C++ and Windows Driver development tools."
}

Write-Host "Using MSBuild: $msbuildPath"

Push-Location $PSScriptRoot
try {
    & $msbuildPath $solution /m /t:Build "/p:Configuration=$Configuration" "/p:Platform=x64" /p:SignMode=Off /verbosity:minimal
    if ($LASTEXITCODE -ne 0) {
        throw "ACX driver build failed with exit code $LASTEXITCODE."
    }
}
finally {
    Pop-Location
}

Write-Host "MixPilot ACX driver build completed. The package is unsigned and has not been installed."
