MixPilot ACX virtual audio driver
===================================

This directory contains a source-level derivative of Microsoft's ACX 1.1
AudioCodec sample, pinned to microsoft/Windows-driver-samples commit
bc620750290b6bd463a8168ade5e54255ab9cac7. Microsoft source files retain their
copyright notices. The full Microsoft Public License (MS-PL) is included in
LICENSE-MICROSOFT-MS-PL.txt.

Current source implementation
------------------------------

- One ACX/KMDF device creates five distinct render circuits:
  MixPilot GAME, CHAT, MEDIA, AUX 1 and AUX 2.
- A sixth ACX capture circuit exposes the live program bus as MixPilot MIX.
- The MIX capture packet callback reads from a nonpaged, bounded SPSC ring.
  Missing frames are zero-filled. The callback performs no allocation,
  file/network I/O, logging or blocking.
- A sequential WDF device-control queue accepts versioned PCM16 stereo packets
  through IOCTL_MIXPILOT_WRITE_MIX. It validates packet version, frame count
  and input/output buffer sizes, then returns the accepted frame count.
- A device-interface GUID lets the desktop find the transport through SetupAPI.
  Device access is granted to SYSTEM/admins and the interactive user by INF
  security settings.
- The desktop MixBusTransport worker transfers MIX BUS frames from the native
  FIFO to the driver. This happens off the WASAPI callback thread.

The transport ring holds up to 48,000 stereo frames (one second at 48 kHz).
The ring deliberately allows one active ACX capture stream because it is a
single-producer/single-consumer queue. If the consumer falls behind, newest
frames are rejected instead of overwriting unread samples.

Build and validation status
---------------------------

An independent GitHub Actions workflow restores the pinned WDK/SDK NuGet
packages and builds the x64 ACX solution using Visual Studio 2026.
The project uses WDK 10.0.28000.3231 with ACX 1.1 / KMDF 1.31.
The latest successful workflow on code head `622a6b4` is
[run 52943524757](https://github.com/Fima14x/MixPilot/actions/runs/52943524757).
Its artifact `18320592671` contains `MixPilotAcx.sys`, INF, CAT, PDB and
the VM-only helpers. The SYS is AMD64/x64, 54,272 bytes, SHA256
`630BEDB0EEE5E75C27E23473902220118E4E4C63837F65E513ADEA61CF5706BA`.
All SYS/INF/CAT/PDB hashes match the artifact `Manifest.json`; the
WDK Signability test and PowerShell helper AST validation succeeded.
The package is unsigned and has not been installed.
All SYS/INF/CAT/PDB hashes match the artifact `Manifest.json`; the
WDK Signability test and PowerShell helper AST validation succeeded.
The package is unsigned and has not been installed.


Test-only VM installation helpers
--------------------------------

The ACX CI artifact includes `Sign-TestPackage.ps1`, `Test-Install.ps1`,
`Test-Remove.ps1`, `Test-Common.ps1` and `Manifest.json` with SHA256 hashes for
SYS/INF/CAT/PDB. They are intentionally for a
disposable Windows 11 22H2+ test VM or a dedicated driver test machine only.

1. Extract the `MixPilot-ACX-x64` artifact into a folder.
2. In an elevated PowerShell window, run:
   `.\Sign-TestPackage.ps1 -EnableTestSigning`
3. Reboot the VM after the script enables TESTSIGNING. If Windows blocks the
   BCD change because Secure Boot is enabled, change Secure Boot only in the
   disposable VM's settings; do not alter Secure Boot on your daily PC.
4. After reboot, run:
   `.\Test-Install.ps1`
   The script stages the signed INF, creates `ROOT\MixPilotAudio` using the
   locally installed WDK `DevGen.exe`, and checks all six AudioEndpoint
   friendly names plus the root device problem code. It writes
   `MixPilot-TestInstall.json` and, on error, a SetupAPI log tail.
5. To remove the test device and restore the VM:
   `.\Test-Remove.ps1 -RemoveDriverStorePackage -RemoveTestCertificate -DisableTestSigning`
   Reboot again after TESTSIGNING is disabled.

These scripts deliberately refuse to run on an unrecognized physical machine
unless `-AllowDedicatedTestMachine` is explicitly supplied. They do not
redistribute DevGen or SignTool. Microsoft documents DevGen as a testing-only
tool that must not be redistributed or used for production:
https://learn.microsoft.com/en-us/Windows-hardware/drivers/devtest/devgen-command-syntax

Still required:
- Install the unsigned test package in a disposable Windows VM or dedicated test machine using an appropriate test-signing setup.
- Validate the INF and all five render plus MIX capture endpoints on Windows.
- Confirm Windows shared-mode loopback delivers data from each render endpoint.
- Verify MixPilot MIX recording in OBS/Discord and check packet underruns,
  latency, back-pressure and multi-hour clock drift.
- Test unplug/restart, endpoint removal, installation, repair and rollback.
- Establish production driver signing and release packaging.

Build requirements:
- Visual Studio 2022 with Desktop C++ and Windows Driver development tools.
- Windows Driver Kit with KMDF 1.31 and ACX 1.1 headers/libraries.
- Build x64 using MixPilotAcx.sln or run Build-Driver.ps1.

Build:
  powershell -ExecutionPolicy Bypass -File .\Build-Driver.ps1 -Configuration Release

This builds the driver package only. It does not sign or install it. Test
kernel drivers in a disposable Windows VM with an appropriate test-signing
certificate. Do not disable Secure Boot or install an unsigned/test driver on
a daily-use machine. Production deployment requires an appropriate Microsoft
driver-signing workflow.
