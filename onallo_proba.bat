@echo off
chcp 65001 >nul
setlocal
rem Horton Cam Desktop - ONALLO FORDITAS PROBAJA: a forrast egy ures ideiglenes mappaba masolja (az OBS-plugin
rem mappaja nelkul, fuggosegek nelkul), es ott forditja le - igy latszik, hogy a repo egymagaban is fordithato.
set "HERE=%~dp0"
set "T=%TEMP%\hcd-onallo"
set "LOG=%HERE%onallo_proba_log.txt"
title Horton Cam Desktop - onallo forditas probaja
echo === %date% %time% === > "%LOG%"
if exist "%T%" rmdir /s /q "%T%"
echo 1/3 Forras masolasa ide: %T%
robocopy "%HERE%." "%T%\HortonCam-Desktop" /E /XD build publish .deps bin obj .vs /XF *_log.txt /NFL /NDL /NJH /NJS >> "%LOG%" 2>&1
if errorlevel 8 goto hiba
echo 2/3 Nativ reszek ^(letolti az obs-deps-et es az Mbed TLS-t, nehany perc^)...
cmake -S "%T%\HortonCam-Desktop" -B "%T%\HortonCam-Desktop\build" -G "Visual Studio 17 2022" -A x64 >> "%LOG%" 2>&1 || goto hiba
cmake --build "%T%\HortonCam-Desktop\build" --config Release --target hortoncam-desktop HortonCamVCam >> "%LOG%" 2>&1 || goto hiba
echo 3/3 Alkalmazas ^(.NET^)...
dotnet --list-sdks 2>nul | findstr /b /c:"10." >nul || ( echo A .NET 10 SDK kell ^(https://dotnet.microsoft.com/download/dotnet/10.0^). & goto hiba )
dotnet build "%T%\HortonCam-Desktop\app\HortonCamDesktop.csproj" -c Release >> "%LOG%" 2>&1 || goto hiba
echo.
echo SIKERES: a Desktop az OBS-plugin mappaja nelkul is lefordul.
rmdir /s /q "%T%" 2>nul
if not defined HC_NOPAUSE pause
exit /b 0
:hiba
echo.
echo HIBA - kuldd el az onallo_proba_log.txt-t Claude-nak.
if not defined HC_NOPAUSE pause
exit /b 1
