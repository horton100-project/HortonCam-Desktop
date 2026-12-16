# Horton Cam Desktop

Android phones as webcams on Windows 11 – each paired phone appears as its own camera (“Horton Cam - <phone>”)
in Teams, Zoom, Google Meet, OBS, the Camera app and anywhere else a webcam can be chosen. Free and open source (GPL-2.0-or-later).

Needs the phone app [Horton Cam for Android](https://github.com/horton100-project/HortonCam-Android) 0.3.0-beta or newer.
For OBS Studio there is also a direct plugin with 4K / 60 FPS: [HortonCam-OBS](https://github.com/horton100-project/HortonCam-OBS).

## Install
Download `HortonCam-Desktop-<version>-setup.exe` from [Releases](https://github.com/horton100-project/HortonCam-Desktop/releases)
and run it (administrator approval is needed once, for the camera component). Then: **+ Pair a new phone**, scan the QR code
in the phone app – the camera appears in every app.

## How it works
- `vcam/` – the camera component: a Media Foundation virtual camera source (COM DLL) that the Windows camera service
  (Frame Server) loads. Up to 8 cameras (one CLSID each). It reads 1080p NV12 frames from shared memory
  (`Global\HortonCamVCam0–7`, access: SYSTEM, LocalService and interactive users only). When the app is not running it
  shows “Start the Horton Cam Desktop app”.
- `native/` – `hortoncam-desktop.dll`: the phone connections ([HortonCam-Core](https://github.com/horton100-project/HortonCam-Core),
  git submodule in `core/`), scaling / rotation into the camera picture, standby, preview, adding / removing the Windows cameras.
- `app/` – the tray app (C#, Avalonia): phone list, QR pairing, settings, layouts, updater.
- `installer/` – Inno Setup script; `tools/ReleaseSign` – release signing (maintainer only).

## Build (Windows)
Requirements: Visual Studio 2022, CMake 3.24+, .NET 8 SDK, Inno Setup 6 (for the installer).
```
git clone --recursive https://github.com/horton100-project/HortonCam-Desktop.git
cd HortonCam-Desktop
telepito.bat
```
The first build downloads the official OBS dependency package (FFmpeg, jansson, qrcodegen; checked with SHA-256)
into `.deps` and Mbed TLS 3.6.8 (also hash-checked). Result: `..\release\HortonCam-Desktop-<version>-setup.exe`.
For development, `app_inditas.bat` builds and starts the app (the camera component must be installed once with the setup).

## Updates and signatures
The app checks GitHub for a new release at most once a day, and only after you allowed it on the first start
(can be turned off in the View menu). It installs an update only when you click, and only if the setup file's
signature (`.sig`, ECDSA P-256 over the file name, version and SHA-256) is valid for the public key built into the app.
The private key never leaves the maintainer's computer.

## Privacy
The app connects only to your paired phones on the local network, and – if allowed – to `api.github.com` for the
update check (GitHub sees your IP address and the app version). No telemetry, no accounts.
Settings and the PC's key: `%LOCALAPPDATA%\Horton Cam Desktop` (the key is protected with Windows DPAPI).

## Uninstall
Settings → Apps → Horton Cam Desktop → Uninstall. This removes the cameras and the autostart entry; your settings and
the PC's key stay in `%LOCALAPPDATA%\Horton Cam Desktop` (delete the folder to forget the pairings).

---

### Magyarul
Android telefonok webkameraként Windows 11-en: minden párosított telefon külön kamera a Teamsben, Zoomban, OBS-ben, bárhol.
Telepítés: a [Kiadások](https://github.com/horton100-project/HortonCam-Desktop/releases) oldalról a `setup.exe`, majd az appban
**+ Új telefon párosítása** és a QR-kód beolvasása a telefonos appal. Frissítés: engedély után naponta egyszer megnézi a GitHubot,
és csak aláírt kiadást telepít, gombnyomásra.
