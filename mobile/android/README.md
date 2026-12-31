# MixPilot Remote — Android

This is a native Android application (Java + Android Views), not a WebView or browser page.

- Locks to landscape orientation.
- Shows all six channel strips in one horizontal row.
- Each strip has MIX SEND and HEADPHONES sliders visible together.
- Mute/Solo and Gate/EQ/Compressor/Limiter toggles are available per channel.
- Master MIX and HEADPHONES controls stay in the bottom bar.
- Connects directly to the Windows desktop app over the local network using a small line-delimited JSON/TCP protocol.

## Build APK

Open the `mobile/android` folder in Android Studio and let it sync Gradle. Then use **Build > Build Bundle(s) / APK(s) > Build APK(s)**. The debug APK is written under `app/build/outputs/apk/debug/`.

The project uses Android Gradle Plugin 9.1.1, Gradle 9.3.1, JDK 17+ and Android SDK Platform 36 (the application source is ordinary Java and does not use a Kotlin or Compose runtime). Install the matching Gradle version before running `build-android.bat`; Android Studio can use the same local Gradle installation. This repository does not include the Gradle wrapper JAR.

## Pairing

1. Start MixPilot on Windows.
2. Make sure both devices are on the same private Wi-Fi/LAN.
3. Enter one of the PC's displayed IPv4 addresses and the six-digit pair code in Android.
4. Press CONNECT. The app remembers the PC address. The session code remains valid until MixPilot closes; up to four phones can be connected at once.

The TCP port is 8766. Android requests the latest mixer state every five seconds with `get_state`; Windows responds with the current state. The Android client times out if no response arrives for 15 seconds and retries with bounded backoff. Manual disconnect also cancels a connection while the TCP handshake is still in progress. The server limits failed pairing attempts per IP.

Allow MixPilot through Windows Firewall for private networks only. Do not forward this port to the internet. This development connection is not encrypted, so use it only on a trusted local network.
