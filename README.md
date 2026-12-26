# Horton Cam Desktop

Android phones as webcams on **Windows 11 and Linux** – each paired phone appears as its own camera (“Horton Cam - <phone>”)
in Teams, Zoom, Google Meet, OBS, the Camera app, the browser and anywhere else a webcam can be chosen. Free and open source (GPL-2.0-or-later).

Needs the phone app [Horton Cam for Android](https://github.com/horton100-project/HortonCam-Android) 0.3.0-beta or newer.
For OBS Studio there is also a direct plugin with 4K / 60 FPS: [HortonCam-OBS](https://github.com/horton100-project/HortonCam-OBS).

📣 **News and updates on Facebook** (in Hungarian): [Horton 100 Gaming Tech](https://www.facebook.com/profile.php?id=61552259891042)

## Install
**Windows 11:** download `HortonCam-Desktop-<version>-setup.exe` from [Releases](https://github.com/horton100-project/HortonCam-Desktop/releases)
and run it (administrator approval is needed once, for the camera component).

**Linux (Ubuntu 26.04, 64-bit):** download `HortonCam-Desktop-<version>-amd64.deb` from Releases, then
```
sudo apt install ./HortonCam-Desktop-<version>-amd64.deb
```
This also installs `v4l2loopback-dkms` (the virtual camera kernel module) and the .NET 10 runtime. Restart once.
With Secure Boot on, the module may need its signing key enrolled (Ubuntu asks for this while installing).
The package is built for Ubuntu 26.04. Other distributions (Fedora, Arch, Flatpak…) can build from source (below);
ready-made packages for them will be made on request – please open an issue.

Then: **+ Pair a new phone**, scan the QR code in the phone app – the camera appears in every app.

**macOS:** not available. A macOS version is possible (the phone connection core is portable, with macOS code paths) and will be
made on request – if you need it and can help testing on a Mac, please open an issue.

## How it works
- `vcam/` – the camera component: a Media Foundation virtual camera source (COM DLL) that the Windows camera service
  (Frame Server) loads. Up to 8 cameras (one CLSID each). It reads 1080p NV12 frames from shared memory
  (`Global\HortonCamVCam0–7`, access: SYSTEM, LocalService and interactive users only). When the app is not running it
  shows “Start the Horton Cam Desktop app”.
- Linux: the same app with `libhortoncam-desktop.so`; the cameras are [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback)
  devices, one per phone, created by the app through `/dev/v4l2loopback` (the package's udev rule gives the logged-in
  user access to it – no root needed while running). They show up as cameras only while the app is running.
- `native/` – `hortoncam-desktop.dll` / `libhortoncam-desktop.so`: the phone connections ([HortonCam-Core](https://github.com/horton100-project/HortonCam-Core),
  git submodule in `core/`), scaling / rotation into the camera picture, standby, preview, adding / removing the Windows cameras.
- `app/` – the tray app (C#, Avalonia): phone list, QR pairing, settings, layouts, updater.
- `installer/` – Inno Setup script; `tools/ReleaseSign` – release signing (maintainer only).

## Build (Windows)
Requirements: Visual Studio 2022, CMake 3.24+, .NET 10 SDK, Inno Setup 6 (for the installer).
```
git clone --recursive https://github.com/horton100-project/HortonCam-Desktop.git
cd HortonCam-Desktop
telepito.bat
```
The first build downloads the official OBS dependency package (FFmpeg, jansson, qrcodegen; checked with SHA-256)
into `.deps` and Mbed TLS 3.6.8 (also hash-checked). Result: `..\release\HortonCam-Desktop-<version>-setup.exe`.
For development, `app_inditas.bat` builds and starts the app (the camera component must be installed once with the setup).

## Build (Linux, .deb)
On Ubuntu 26.04 (or in WSL with Ubuntu 26.04 – `deb_keszites.bat` does this from Windows):
```
git clone --recursive https://github.com/horton100-project/HortonCam-Desktop.git
cd HortonCam-Desktop
./build-deb.sh --deps          # once: compilers, FFmpeg / cairo / Avahi / jansson headers, .NET 10 SDK
./build-deb.sh 0.2.0-beta      # → publish/HortonCam-Desktop-0.2.0-beta-amd64.deb
```

## Updates and signatures
The app checks GitHub for a new release at most once a day, and only after you allowed it on the first start
(can be turned off in the View menu). It installs an update only when you click, and only if the setup file's
signature (`.sig`, ECDSA P-256 over the file name, version and SHA-256) is valid for the public key built into the app.
On Linux the verified `.deb` is installed with `pkexec apt-get install` (the system asks for your password).
The private key never leaves the maintainer's computer.

## Background blur, background replacement, green screen
Not built in, on purpose: the apps you use already do it for free, also on Horton Cam cameras –
Teams, Zoom and Google Meet (background blur / replace), OBS Studio (built-in *Chroma Key* filter, and the free
open-source [obs-backgroundremoval](https://github.com/royshil/obs-backgroundremoval) plugin), and on newer Windows 11
PCs with an NPU, Windows Studio Effects. If there is real demand, a built-in background effect for Horton Cam Desktop
can be added – please open an issue.

## Privacy
The app connects only to your paired phones on the local network, and – if allowed – to `api.github.com` for the
update check (GitHub sees your IP address and the app version). No telemetry, no accounts.
Settings and the PC's key: `%LOCALAPPDATA%\Horton Cam Desktop` on Windows (the key is protected with Windows DPAPI),
`~/.local/share/Horton Cam Desktop` on Linux (the key is wrapped with a key kept in the desktop keyring – GNOME Keyring /
KWallet via Secret Service; without a keyring the file is readable only by you).

## Uninstall
Linux: `sudo apt remove horton-cam-desktop`. Windows: Settings → Apps → Horton Cam Desktop → Uninstall. This removes the cameras and the autostart entry; your settings and
the PC's key stay in `%LOCALAPPDATA%\Horton Cam Desktop` (delete the folder to forget the pairings).

---

### Magyarul
Android telefonok webkameraként Windows 11-en és Linuxon: minden párosított telefon külön kamera a Teamsben, Zoomban, OBS-ben, bárhol.
Telepítés: a [Kiadások](https://github.com/horton100-project/HortonCam-Desktop/releases) oldalról Windowson a `setup.exe`,
Ubuntu 26.04-en a `.deb` (`sudo apt install ./HortonCam-Desktop-<verzió>-amd64.deb`, utána egy újraindítás), majd az appban
**+ Új telefon párosítása** és a QR-kód beolvasása a telefonos appal. Frissítés: engedély után naponta egyszer megnézi a GitHubot,
és csak aláírt kiadást telepít, gombnyomásra.
macOS-változat és más Linux-disztribúciókra (Fedora, Arch, Flatpak…) kész csomag nincs; igény esetén elkészül
(macOS-hez tesztelő is kell Mac géppel) – ehhez nyiss egy issue-t.
Háttérelmosás, háttércsere, zöld háttér: szándékosan nincs beépítve, mert a Teams, a Zoom, a Google Meet és az OBS (Chroma Key
szűrő, ingyenes obs-backgroundremoval plugin) ezt ingyen tudja a Horton Cam kameráival is. Külön kérésre foglalkozunk vele –
nyiss egy issue-t.
