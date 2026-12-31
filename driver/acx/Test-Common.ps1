$script:MixPilotRootHardwareId = 'ROOT\MixPilotAudio'
$script:MixPilotExpectedEndpoints = @(
    'MixPilot GAME',
    'MixPilot CHAT',
    'MixPilot MEDIA',
    'MixPilot AUX 1',
    'MixPilot AUX 2',
    'MixPilot MIX'
)

function Assert-MixPilotAdministrator {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Run this test helper from an elevated PowerShell window.'
    }
}

function Assert-MixPilotTestHost {
    param([switch]$AllowDedicatedTestMachine)

    $computer = Get-CimInstance -ClassName Win32_ComputerSystem
    $virtualMachine = (
        ($computer.Manufacturer -match 'Microsoft Corporation' -and $computer.Model -match 'Virtual Machine') -or
        $computer.Manufacturer -match 'VMware|Oracle|innotek|QEMU|Parallels|Xen' -or
        $computer.Model -match 'VMware|VirtualBox|KVM|QEMU|Parallels|HVM domU'
    )

    if (-not $virtualMachine -and -not $AllowDedicatedTestMachine) {
        throw 'Safety stop: this does not look like a VM. These scripts install a kernel driver. Use a disposable VM, or explicitly pass -AllowDedicatedTestMachine only on a machine reserved for driver testing. Never use your daily PC.'
    }

    if ($virtualMachine) {
        Write-Host "Test host detected: $($computer.Manufacturer) / $($computer.Model)"
    }
    else {
        Write-Warning 'Dedicated physical test machine explicitly allowed. Do not use this on your everyday PC.'
    }
}

function Find-MixPilotTool {
    param(
        [Parameter(Mandatory)][string]$Name,
        [switch]$RequireX64
    )

    $roots = @()
    $programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
    $programFiles = [Environment]::GetFolderPath('ProgramFiles')

    if ($programFilesX86) {
        $roots += Join-Path $programFilesX86 'Windows Kits\10\Tools'
        $roots += Join-Path $programFilesX86 'Windows Kits\10\bin'
    }
    if ($programFiles) {
        $roots += Join-Path $programFiles 'Windows Kits\10\Tools'
        $roots += Join-Path $programFiles 'Windows Kits\10\bin'
    }

    $found = @()
    foreach ($root in ($roots | Select-Object -Unique)) {
        if (Test-Path $root) {
            $found += Get-ChildItem -Path $root -Filter $Name -File -Recurse -ErrorAction SilentlyContinue
        }
    }

    if ($RequireX64) {
        $found = @($found | Where-Object { $_.Directory.Name -ieq 'x64' })
    }

    if ($found.Count -eq 0) {
        throw "$Name was not found in the installed Windows Kits. Install the Windows Driver Kit / Windows SDK tools; this repository does not redistribute Microsoft tooling."
    }

    return ($found | Sort-Object -Property FullName -Descending | Select-Object -First 1).FullName
}

function Find-MixPilotDevGen {
    return (Find-MixPilotTool -Name 'devgen.exe' -RequireX64)
}

function Find-MixPilotSignTool {
    return (Find-MixPilotTool -Name 'signtool.exe' -RequireX64)
}

function Invoke-MixPilotNative {
    param(
        [Parameter(Mandatory)][string]$FilePath,
        [Parameter(Mandatory)][string[]]$Arguments
    )

    & $FilePath @Arguments
    $exitCode = $LASTEXITCODE
    if ($exitCode -ne 0) {
        throw "Command failed with exit code $($exitCode): $FilePath $($Arguments -join ' ')"
    }
}

function Get-MixPilotRootDevices {
    if (-not (Get-Command Get-PnpDevice -ErrorAction SilentlyContinue)) {
        Import-Module PnpDevice -ErrorAction Stop
    }

    $matches = @()
    foreach ($device in (Get-PnpDevice -PresentOnly -ErrorAction Stop)) {
        $hardwareIds = Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName 'DEVPKEY_Device_HardwareIds' -ErrorAction SilentlyContinue
        if ($hardwareIds -and (@($hardwareIds.Data) -contains $script:MixPilotRootHardwareId)) {
            $matches += $device
        }
    }

    return $matches
}

function Test-MixPilotTestSigningEnabled {
    $bcdedit = Join-Path $env:SystemRoot 'System32\bcdedit.exe'
    $output = & $bcdedit /enum '{current}' 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not query the current Windows boot entry with BCDEdit.'
    }
    $text = $output | Out-String
    return ($text -match '(?im)^\s*testsigning\s+Yes\s*$')
}
