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

An independent GitHub Actions workflow now restores the pinned WDK/SDK
NuGet packages and successfully builds the x64 ACX solution using Visual Studio 2026.
The project uses the current WDK 10.0.28000.3231 package set and ACX 1.1 /
KMDF 1.31. The successful run on commit `68eb945` produced `MixPilotAcx.sys`,
INF, CAT and PDB. The SYS is AMD64/x64, 54,272 bytes, SHA256
`aa1bdf4a4f699e8c0b72d7e03edaf3887051bd30be8495d431e61787e1eb6453`.
The WDK Signability test completed. The CI package is unsigned and is not
installed by the workflow.

Build artifact: https://github.com/Fima14x/MixPilot/actions/runs/52931538759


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
