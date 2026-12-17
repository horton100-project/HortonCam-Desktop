@echo off
rem Horton Cam Desktop - Linuxos .deb csomag keszitese a WSL-ben (Ubuntu-26.04).
rem Elso futaskor feltelepiti a forditashoz kello csomagokat (a WSL-es Ubuntu jelszavat keri).
setlocal
chcp 65001 >nul
set "HERE=%~dp0"
set "DISTRO=Ubuntu-26.04"
if "%HCD_VER%"=="" set "HCD_VER=0.2.0-beta"
if "%HCD_DEB_OUT%"=="" set "HCD_DEB_OUT=publish/deb"

where wsl >nul 2>&1 || ( echo A WSL nincs telepitve. & pause & exit /b 1 )
wsl -l -q | findstr /x /c:"%DISTRO%" >nul 2>&1
if errorlevel 1 (
  rem a wsl -l kimenete UTF-16: masodik probalkozas a nev futtatasaval
  wsl -d %DISTRO% -e true >nul 2>&1 || ( echo Nincs %DISTRO% a WSL-ben ^(wsl --install -d %DISTRO%^). & pause & exit /b 1 )
)
if exist "%HERE%core\CMakeLists.txt" goto ok_core
echo Hianyzik a mag ^(core^): git submodule update --init core
pause & exit /b 1
:ok_core

echo == Horton Cam Desktop %HCD_VER% .deb keszitese a WSL-ben (%DISTRO%)...
echo    A forditas a te gepeden fut, kozben lassulhat a gep.
wsl -d %DISTRO% --cd "%HERE%" -- bash ./build-deb.sh "%HCD_VER%" "%HCD_DEB_OUT%" --auto-deps
if errorlevel 1 (
  echo.
  echo HIBA: a .deb nem keszult el - a fenti uzenet mutatja, hol allt meg.
  if not defined HCD_NOPAUSE pause
  exit /b 1
)
echo.
echo Kesz: %HERE%%HCD_DEB_OUT:/=\%\HortonCam-Desktop-%HCD_VER%-amd64.deb
if not defined HCD_NOPAUSE pause
exit /b 0
