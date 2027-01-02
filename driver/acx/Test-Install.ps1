[CmdletBinding()]
param(
    [string]$PackageDirectory = $PSScriptRoot,
    [switch]$AllowDedicatedTestMachine
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Test-Common.ps1')

Assert-MixPilotAdministrator
Assert-MixPilotTestHost -AllowDedicatedTestMachine:$AllowDedicatedTestMachine

$os = Get-CimInstance -ClassName Win32_OperatingSystem
if ([int]$os.BuildNumber -lt 22621) {
    throw "The DevGen-based test helper requires Windows 11 22H2 or later (build 22621+). Detected build $($os.BuildNumber)."
}

if (-not (Test-MixPilotTestSigningEnabled)) {
    throw 'TESTSIGNING is not enabled. Run Sign-TestPackage.ps1 -EnableTestSigning in this test VM, reboot, then retry.'
}

$package = (Resolve-Path -LiteralPath $PackageDirectory).Path
$infPath = Join-Path $package 'MixPilotAcx.inf'
$catPath = Join-Path $package 'MixPilotAcx.cat'
foreach ($file in @($infPath, $catPath, (Join-Path $package 'MixPilotAcx.sys'))) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Driver package is incomplete. Missing: $file"
    }
}

$signTool = Find-MixPilotSignTool
Invoke-MixPilotNative -FilePath $signTool -Arguments @('verify', '/v', '/pa', $catPath)
Invoke-MixPilotNative -FilePath $signTool -Arguments @('verify', '/v', '/pa', '/c', $catPath, (Join-Path $package 'MixPilotAcx.sys'))

$devgen = Find-MixPilotDevGen
$pnputil = Join-Path $env:SystemRoot 'System32\pnputil.exe'
$reportPath = Join-Path $package 'MixPilot-TestInstall.json'
$setupLogPath = Join-Path $package 'MixPilot-SetupAPI-tail.log'

try {
    Invoke-MixPilotNative -FilePath $pnputil -Arguments @('/add-driver', $infPath)

    $rootDevices = @(Get-MixPilotRootDevices)
    if ($rootDevices.Count -eq 0) {
        Write-Host 'Creating ROOT\MixPilotAudio through the WDK DevGen test utility...'
        Invoke-MixPilotNative -FilePath $devgen -Arguments @('/add', '/bus', 'ROOT', '/instanceid', 'MixPilotAudio0', '/hardwareid', $script:MixPilotRootHardwareId)
    }
    else {
        Write-Host "Found existing MixPilot root device: $($rootDevices[0].InstanceId)"
    }

    Invoke-MixPilotNative -FilePath $pnputil -Arguments @('/scan-devices')
    Invoke-MixPilotNative -FilePath $pnputil -Arguments @('/add-driver', $infPath, '/install')

    $rootDevice = $null
    for ($attempt = 0; $attempt -lt 60; $attempt++) {
        $rootDevice = @(Get-MixPilotRootDevices) | Select-Object -First 1
        if ($rootDevice) { break }
        Start-Sleep -Seconds 1
    }
    if (-not $rootDevice) {
        throw 'The ROOT\MixPilotAudio device node did not appear after installation.'
    }

    $problemProperty = Get-PnpDeviceProperty -InstanceId $rootDevice.InstanceId -KeyName 'DEVPKEY_Device_ProblemCode' -ErrorAction SilentlyContinue
    $problemCode = if ($problemProperty) { [int]$problemProperty.Data } else { -1 }

    $audioEndpoints = @()
    $missingEndpoints = @($script:MixPilotExpectedEndpoints)
    for ($attempt = 0; $attempt -lt 90; $attempt++) {
        $audioEndpoints = @(Get-PnpDevice -Class AudioEndpoint -PresentOnly -ErrorAction SilentlyContinue)
        $missingEndpoints = @()
        foreach ($expectedName in $script:MixPilotExpectedEndpoints) {
            $found = $false
            foreach ($endpoint in $audioEndpoints) {
                if ($endpoint.FriendlyName -like "*$expectedName*") {
                    $found = $true
                    break
                }
            }
            if (-not $found) {
                $missingEndpoints += $expectedName
            }
        }
        if ($missingEndpoints.Count -eq 0) { break }
        Start-Sleep -Seconds 1
    }

    $driverService = Get-CimInstance -ClassName Win32_SystemDriver -Filter "Name='MixPilotAcx'" -ErrorAction SilentlyContinue
    $report = [pscustomobject]@{
        Timestamp = (Get-Date).ToString('o')
        Computer = (Get-CimInstance Win32_ComputerSystem).Model
        WindowsBuild = $os.BuildNumber
        RootDeviceInstanceId = $rootDevice.InstanceId
        RootDeviceStatus = $rootDevice.Status
        ProblemCode = $problemCode
        DriverServiceState = if ($driverService) { $driverService.State } else { 'Not reported' }
        AudioEndpoints = @($audioEndpoints | ForEach-Object { $_.FriendlyName })
        MissingEndpoints = $missingEndpoints
    }
    $report | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $reportPath -Encoding UTF8

    Write-Host ''
    Write-Host "Root device: $($rootDevice.InstanceId)"
    Write-Host "PnP status: $($rootDevice.Status), problem code: $problemCode"
    Write-Host 'Audio endpoints:'
    $audioEndpoints | ForEach-Object { Write-Host "  $($_.FriendlyName)" }

    if ($problemCode -ne 0 -or $missingEndpoints.Count -gt 0) {
        throw "Runtime enumeration failed. Missing endpoints: $($missingEndpoints -join ', '). Report: $reportPath"
    }

    Write-Host ''
    Write-Host 'PASS: all six MixPilot audio endpoints are present in Windows.'
    Write-Host "Report: $reportPath"
}
catch {
    $setupLog = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'
    if (Test-Path $setupLog) {
        Get-Content -LiteralPath $setupLog -Tail 500 | Set-Content -LiteralPath $setupLogPath -Encoding UTF8
        Write-Warning "SetupAPI diagnostics copied to: $setupLogPath"
    }
    throw
}
