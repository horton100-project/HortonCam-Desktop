#!/usr/bin/env bash
# Horton Cam Desktop – .deb csomag készítése (Ubuntu; a kiadas.bat WSL-ben hívja, de natív Ubuntun is fut).
#
#   ./build-deb.sh <verzió> [kimeneti mappa]        pl. ./build-deb.sh 0.2.0-beta ../release/desktop-0.2.0-beta
#   ./build-deb.sh --deps                           a fordításhoz kellő Ubuntu-csomagok telepítése (sudo)
#   Windowsról: deb_keszites.bat (WSL, Ubuntu-26.04)
#
# A csomag annak az Ubuntunak a könyvtáraira épül, amelyen készül (az FFmpeg-verzió kiadásonként más):
# a célrendszerrel azonos kiadáson (Ubuntu 26.04) kell készíteni.
# A forrást egy Linuxos ideiglenes mappába másolja (a /mnt/c alatti fordítás WSL-ben nagyon lassú).
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

SRC="$(cd "$(dirname "$0")" && pwd)"
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1
DEPS=(build-essential cmake pkg-config dpkg-dev libavcodec-dev libavutil-dev libswscale-dev libjansson-dev
      libcairo2-dev libavahi-client-dev dotnet-sdk-10.0)

if [[ "${1:-}" == "--deps" ]]; then
	sudo apt-get update
	sudo apt-get install -y --no-install-recommends "${DEPS[@]}"
	exit 0
fi

VER="${1:-}"
OUT="${2:-$SRC/publish}"
if ! [[ "$VER" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$ ]]; then
	echo "Használat: $0 <verzió, pl. 0.2.0-beta> [kimeneti mappa]   vagy   $0 --deps" >&2
	exit 2
fi
# Debian-verzió: a "-beta" előverzió "~beta" (így a 0.2.0~beta < 0.2.0 sorrend helyes)
DEBVER="${VER/-/\~}"
ARCH=amd64
PKG=horton-cam-desktop
DEB="HortonCam-Desktop-$VER-$ARCH.deb"

# --auto-deps (a deb_keszites.bat adja): ha valami hiányzik, egyszer feltelepíti (sudo jelszót kér)
if [[ "${3:-}" == "--auto-deps" ]]; then
	ok=1
	for t in cmake pkg-config gcc dotnet dpkg-deb dpkg-shlibdeps; do command -v "$t" >/dev/null 2>&1 || ok=0; done
	if ((ok)); then
		pkg-config --exists libavcodec libswscale libavutil jansson cairo avahi-client || ok=0
		dotnet --list-sdks 2>/dev/null | grep -q '^10\.' || ok=0
	fi
	if ((!ok)); then
		echo "== Hiányzó fordítóeszközök telepítése (egyszeri; a WSL-es Ubuntu jelszavát kéri)"
		sudo apt-get update && sudo apt-get install -y --no-install-recommends "${DEPS[@]}"
	fi
fi
need() { command -v "$1" >/dev/null 2>&1 || { echo "Hiányzik: $1 – futtasd: $0 --deps" >&2; exit 1; }; }
for t in cmake pkg-config gcc dotnet dpkg-deb dpkg-shlibdeps; do need "$t"; done
pkg-config --exists libavcodec libswscale libavutil jansson cairo avahi-client ||
	{ echo "Hiányzó fejlesztői csomagok – futtasd: $0 --deps" >&2; exit 1; }
dotnet --list-sdks | grep -q '^10\.' || { echo "A .NET 10 SDK kell – futtasd: $0 --deps" >&2; exit 1; }
[[ -f "$SRC/core/CMakeLists.txt" ]] || { echo "Hiányzik a mag (core): git submodule update --init core" >&2; exit 1; }

# (az os-release-t alhéjban olvassuk: a NAME, VERSION stb. változói különben felülírnák a mieinket)
echo "== Horton Cam Desktop $VER .deb – $(. /etc/os-release && echo "$PRETTY_NAME")"

# ---- forrás egy tiszta munkamappába
W="${XDG_CACHE_HOME:-$HOME/.cache}/hortoncam-deb"
rm -rf "$W"
mkdir -p "$W/src"
tar -C "$SRC" --exclude=./build --exclude=./build-linux --exclude=./publish --exclude=./.deps \
	--exclude='./app/bin' --exclude='./app/obj' --exclude='./tools/*/bin' --exclude='./tools/*/obj' \
	--exclude=.git --exclude='*_log.txt' -cf - . | tar -C "$W/src" -xf -

# ---- natív réteg
cmake -S "$W/src" -B "$W/src/build-linux" -DCMAKE_BUILD_TYPE=Release -DHCD_VERSION_STR="$VER" >"$W/cmake.log" 2>&1 ||
	{ tail -30 "$W/cmake.log"; exit 1; }
cmake --build "$W/src/build-linux" --target hortoncam-desktop -j"$(nproc)" >"$W/build.log" 2>&1 ||
	{ tail -40 "$W/build.log"; exit 1; }
SO="$W/src/build-linux/bin/libhortoncam-desktop.so"
# csak a hcd_* API látszódhat kifelé
if nm -D --defined-only "$SO" | awk '{print $3}' | grep -qv '^hcd_'; then
	echo "HIBA: a natív réteg nem csak a hcd_* függvényeket exportálja" >&2
	exit 1
fi

# ---- felület (keretrendszer-függő: a .NET 10 futtatót az Ubuntu csomagja adja és frissíti)
dotnet publish "$W/src/app/HortonCamDesktop.csproj" -c Release -r linux-x64 --self-contained false \
	-p:Version="$VER" -o "$W/app" >"$W/publish.log" 2>&1 || { tail -40 "$W/publish.log"; exit 1; }
[[ -f "$W/app/libhortoncam-desktop.so" ]] || cp "$SO" "$W/app/"
rm -f "$W/app/"*.pdb

# ---- csomag fája
R="$W/root"
mkdir -p "$R/DEBIAN" "$R/opt/$PKG" "$R/usr/bin" "$R/usr/share/applications" \
	"$R/usr/share/icons/hicolor/256x256/apps" "$R/usr/lib/udev/rules.d" "$R/usr/lib/modules-load.d" \
	"$R/usr/lib/modprobe.d" "$R/usr/share/doc/$PKG"
cp -a "$W/app/." "$R/opt/$PKG/"
strip --strip-unneeded "$R/opt/$PKG/libhortoncam-desktop.so"
P="$W/src/packaging/linux"
install -m 0755 "$P/horton-cam-desktop.sh" "$R/usr/bin/$PKG"
install -m 0644 "$P/horton-cam-desktop.desktop" "$R/usr/share/applications/$PKG.desktop"
install -m 0644 "$P/horton-cam-desktop.png" "$R/usr/share/icons/hicolor/256x256/apps/$PKG.png"
install -m 0644 "$P/60-horton-cam-desktop.rules" "$R/usr/lib/udev/rules.d/60-$PKG.rules"
install -m 0644 "$P/modules-load.conf" "$R/usr/lib/modules-load.d/$PKG.conf"
install -m 0644 "$P/modprobe.conf" "$R/usr/lib/modprobe.d/$PKG.conf"
install -m 0755 "$P/postinst" "$R/DEBIAN/postinst"
install -m 0644 "$W/src/LICENSE" "$R/usr/share/doc/$PKG/copyright"
# jogok: minden root tulajdonú, senki más nem írhatja
find "$R/opt" "$R/usr" -type d -exec chmod 0755 {} +
find "$R/opt/$PKG" -type f -exec chmod 0644 {} +
chmod 0755 "$R/opt/$PKG/HortonCamDesktop"

# ---- függőségek: a natív könyvtárak alapján (dpkg-shlibdeps) + futtató, kamera-modul
mkdir -p "$W/shl/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: %s\n' "$PKG" "$PKG" "$ARCH" >"$W/shl/debian/control"
mapfile -t LIBS < <(find "$R/opt/$PKG" -maxdepth 1 -name '*.so' -type f)
SHLIBS="$(cd "$W/shl" && dpkg-shlibdeps -O --ignore-missing-info "${LIBS[@]}" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')"
[[ -n "$SHLIBS" ]] || { echo "HIBA: a függőségek nem állapíthatók meg (dpkg-shlibdeps)" >&2; exit 1; }
SIZE="$(du -sk --exclude=DEBIAN "$R" | cut -f1)"
cat >"$R/DEBIAN/control" <<EOF
Package: $PKG
Version: $DEBVER
Architecture: $ARCH
Maintainer: horton100-project <horton100-project@users.noreply.github.com>
Installed-Size: $SIZE
Depends: $SHLIBS, dotnet-runtime-10.0, v4l2loopback-dkms (>= 0.12.5), libx11-6, libice6, libsm6
Recommends: avahi-daemon, libsecret-1-0, pkexec | policykit-1
Section: video
Priority: optional
Homepage: https://github.com/horton100-project/HortonCam-Desktop
Description: Android phones as webcams (Horton Cam)
 Horton Cam Desktop receives the video of paired Android phones running the
 Horton Cam app (encrypted, mutually authenticated connection) and offers each
 phone as a named virtual camera (v4l2loopback) for any video app.
EOF

mkdir -p "$OUT"
dpkg-deb --root-owner-group -Zxz --build "$R" "$OUT/$DEB" >/dev/null
# ellenőrzés: név, verzió, és hogy minden fájl a várt helyen van
[[ "$(dpkg-deb -f "$OUT/$DEB" Package)" == "$PKG" && "$(dpkg-deb -f "$OUT/$DEB" Version)" == "$DEBVER" ]] ||
	{ echo "HIBA: a csomag neve vagy verziója hibás" >&2; rm -f "$OUT/$DEB"; exit 1; }
ALLOW='\./|\./opt/|\./usr/|\./usr/lib/|\./usr/share/|\./(opt/'"$PKG"'|usr/bin|usr/lib/udev|usr/lib/udev/rules\.d|usr/lib/modules-load\.d|usr/lib/modprobe\.d|usr/share/(applications|icons|doc))(/.*)?'
if dpkg-deb -c "$OUT/$DEB" | awk '{print $6}' | grep -vxqE "$ALLOW"; then
	echo "HIBA: a csomagban váratlan helyen lévő fájl van" >&2
	rm -f "$OUT/$DEB"
	exit 1
fi
echo "== Kész: $OUT/$DEB"
echo "   Függőségek: $SHLIBS"
sha256sum "$OUT/$DEB"
