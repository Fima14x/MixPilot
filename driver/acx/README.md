MixPilot ACX virtual render driver
===================================

This directory contains a source-level derivative of Microsoft's ACX 1.1 AudioCodec sample. It has not yet been compiled or validated with the WDK,
pinned to microsoft/Windows-driver-samples commit
bc620750290b6bd463a8168ade5e54255ab9cac7.

Microsoft source files are retained with their copyright notices. The full
Microsoft Public License (MS-PL) is included in LICENSE-MICROSOFT-MS-PL.txt.

Implemented in this first driver layer:
- One ACX/KMDF device with five distinct render circuits.
- Distinct component GUIDs and circuit names for GAME, CHAT, MEDIA, AUX 1, AUX 2.
- Five INF render interfaces with independent Windows friendly names.
- Render packets are accepted as a software sink; the sample's diagnostic WAV
  persistence is removed from the render packet callback.
- No synthetic capture endpoint is installed.

Not implemented yet:
- The MixPilot MIX virtual microphone/capture endpoint.
- Kernel/user-mode packet transport for MIX BUS.
- Production signing, catalog generation, installer and device-loss recovery.
- Verified Windows WDK/ACX build or hardware validation.

The capture endpoint in Microsoft's unmodified sample generates a tone when
wave-file capture is disabled. It is intentionally not registered here; do not
expose it as the MixPilot MIX bus.

Build requirements:
- Visual Studio 2022 with the Desktop C++ and Windows Driver development tools.
- Windows Driver Kit with KMDF 1.31 and ACX 1.1 headers/libraries.
- Build x64 using MixPilotAcx.sln or run Build-Driver.ps1.

Build:
  powershell -ExecutionPolicy Bypass -File .\Build-Driver.ps1 -Configuration Release

This only builds the driver package. It does not sign it or install it. Test
kernel drivers in a disposable Windows VM with an appropriate test-signing
certificate. Do not disable Secure Boot or install an unsigned/test driver on
a daily-use machine. Production deployment requires an appropriate Microsoft
driver-signing workflow.

Friendly names are expected to match the WPF endpoint discovery logic:
  MixPilot GAME
  MixPilot CHAT
  MixPilot MEDIA
  MixPilot AUX 1
  MixPilot AUX 2
