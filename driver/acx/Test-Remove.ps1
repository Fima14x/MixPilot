[CmdletBinding()]
param(
    [string]$PackageDirectory = $PSScriptRoot,
    [switch]$RemoveDriverStorePackage,
    [switch]$RemoveTestCertificate,
    [switch]$DisableTestSigning,
    [switch]$AllowDedicatedTestMachine
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Test-Common.ps1')

Assert-MixPilotAdministrator
Assert-MixPilotTestHost -AllowDedicatedTestMachine:$AllowDedicatedTestMachine

if ($DisableTestSigning -and -not $RemoveDriverStorePackage) {
    throw 'Use -RemoveDriverStorePackage together with -DisableTestSigning so the driver package is removed before test mode is turned off.'
}

$devgen = Find-MixPilotDevGen
$pnputil = Join-Path $env:SystemRoot 'System32\pnputil.exe'
$rootDevices = @(Get-MixPilotRootDevices)

foreach ($device in $rootDevices) {
    Write-Host "Removing MixPilot root device: $($device.InstanceId)"
    Invoke-MixPilotNative -FilePath $devgen -Arguments @('/remove', $device.InstanceId, '/subtree')
}

Invoke-MixPilotNative -FilePath $pnputil -Arguments @('/scan-devices')

if ($RemoveDriverStorePackage) {
    $packages = @(Get-WindowsDriver -Online -All |
        Where-Object {
            $_.ProviderName -eq 'MixPilot' -and
            $_.OriginalFileName -match '(?i)MixPilotAcx\.inf$'
        })

    foreach ($package in $packages) {
        Write-Host "Removing Driver Store package $($package.Driver)..."
        Invoke-MixPilotNative -FilePath $pnputil -Arguments @('/delete-driver', $package.Driver, '/uninstall')
    }
    if ($packages.Count -eq 0) {
        Write-Host 'No MixPilotAcx package was found in the Driver Store.'
    }
}

if ($RemoveTestCertificate) {
    $packageDirectoryResolved = (Resolve-Path -LiteralPath $PackageDirectory).Path
    $thumbprintFile = Join-Path $packageDirectoryResolved 'MixPilotTestCert.thumbprint'
    if (Test-Path $thumbprintFile) {
        $thumbprint = (Get-Content -LiteralPath $thumbprintFile -Raw).Trim()
        foreach ($store in @('Cert:\LocalMachine\My', 'Cert:\LocalMachine\Root', 'Cert:\LocalMachine\TrustedPublisher')) {
            $certificatePath = Join-Path $store $thumbprint
            if (Test-Path $certificatePath) {
                Remove-Item -LiteralPath $certificatePath -Force
            }
        }
        Remove-Item -LiteralPath $thumbprintFile -Force
        $cerFile = Join-Path $packageDirectoryResolved 'MixPilotTestCert.cer'
        if (Test-Path -LiteralPath $cerFile) {
            Remove-Item -LiteralPath $cerFile -Force
        }
        Write-Host 'Removed the local MixPilot test certificate from machine certificate stores and the package folder.'
    }
    else {
        Write-Host 'No MixPilot test certificate thumbprint file was found.'
    }
}

if ($DisableTestSigning) {
    $bcdedit = Join-Path $env:SystemRoot 'System32\bcdedit.exe'
    & $bcdedit /set testsigning off
    if ($LASTEXITCODE -ne 0) {
        throw 'Failed to turn TESTSIGNING off. Review the elevated BCDEdit error.'
    }
    Write-Host 'TESTSIGNING disabled. Reboot the test VM to restore normal boot policy.'
}

Write-Host 'MixPilot test device removal step completed.'
