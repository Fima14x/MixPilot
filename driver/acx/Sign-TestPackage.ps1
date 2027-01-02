[CmdletBinding()]
param(
    [string]$PackageDirectory = $PSScriptRoot,
    [switch]$EnableTestSigning,
    [switch]$AllowDedicatedTestMachine
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Test-Common.ps1')

Assert-MixPilotAdministrator
Assert-MixPilotTestHost -AllowDedicatedTestMachine:$AllowDedicatedTestMachine

$package = (Resolve-Path -LiteralPath $PackageDirectory).Path
$infPath = Join-Path $package 'MixPilotAcx.inf'
$catPath = Join-Path $package 'MixPilotAcx.cat'
$sysPath = Join-Path $package 'MixPilotAcx.sys'
foreach ($file in @($infPath, $catPath, $sysPath)) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Driver package is incomplete. Missing: $file"
    }
}

$signTool = Find-MixPilotSignTool
$subject = 'CN=MixPilot Local Test Driver'
$certificate = Get-ChildItem 'Cert:\LocalMachine\My' |
    Where-Object { $_.Subject -eq $subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } |
    Sort-Object -Property NotAfter -Descending |
    Select-Object -First 1

if (-not $certificate) {
    $certificate = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -CertStoreLocation 'Cert:\LocalMachine\My' -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -NotAfter (Get-Date).AddYears(2)
}

$cerPath = Join-Path $package 'MixPilotTestCert.cer'
if (Test-Path -LiteralPath $cerPath) {
    Remove-Item -LiteralPath $cerPath -Force
}
Export-Certificate -Cert $certificate -FilePath $cerPath | Out-Null

foreach ($store in @('Cert:\LocalMachine\Root', 'Cert:\LocalMachine\TrustedPublisher')) {
    $existing = Get-ChildItem $store | Where-Object { $_.Thumbprint -eq $certificate.Thumbprint }
    if (-not $existing) {
        Import-Certificate -FilePath $cerPath -CertStoreLocation $store | Out-Null
    }
}

Invoke-MixPilotNative -FilePath $signTool -Arguments @('sign', '/v', '/fd', 'SHA256', '/s', 'My', '/sm', '/sha1', $certificate.Thumbprint, $catPath)
Invoke-MixPilotNative -FilePath $signTool -Arguments @('verify', '/v', '/pa', $catPath)
Invoke-MixPilotNative -FilePath $signTool -Arguments @('verify', '/v', '/pa', '/c', $catPath, $sysPath)

Set-Content -LiteralPath (Join-Path $package 'MixPilotTestCert.thumbprint') -Value $certificate.Thumbprint -Encoding ASCII -NoNewline

Write-Host ''
Write-Host 'Catalog signed and verified with the local MixPilot test certificate.'
Write-Host "Certificate thumbprint: $($certificate.Thumbprint)"
Write-Host "Certificate file: $cerPath"

if ($EnableTestSigning) {
    $bcdedit = Join-Path $env:SystemRoot 'System32\bcdedit.exe'
    & $bcdedit /set testsigning on
    if ($LASTEXITCODE -ne 0) {
        throw 'Windows refused to enable TESTSIGNING. In a disposable VM, check the VM Secure Boot setting and BitLocker state; do not change Secure Boot on your daily PC.'
    }
    Write-Host 'TESTSIGNING enabled. Reboot this test VM before running Test-Install.ps1.'
}
else {
    Write-Host 'Next: enable TESTSIGNING on this test VM with "bcdedit /set testsigning on", reboot, then run Test-Install.ps1.'
}
