@echo off
chcp 65001 >nul
setlocal
rem Horton Cam Desktop - fejlesztoi forditas es inditas (sima felhasznalokent).
rem A kamera-DLL telepitese/regisztralasa tovabbra is a proba.bat (rendszergazda) dolga.
set "HERE=%~dp0"
title Horton Cam Desktop - forditas es inditas
set "LOG=%HERE%app_log.txt"
echo === %date% %time% === > "%LOG%"
where dotnet >nul 2>&1 || ( echo Nincs telepitve a .NET SDK ^(dotnet^). Telepitsd a .NET 10 SDK-t, majd futtasd ujra. & pause & exit /b 1 )
dotnet --list-sdks 2>nul | findstr /b /c:"10." >nul || ( echo A .NET 10 SDK kell ^(https://dotnet.microsoft.com/download/dotnet/10.0^). Telepitsd, majd futtasd ujra. & pause & exit /b 1 )

echo Ha fut a Horton Cam Desktop, most bezarom...
taskkill /im HortonCamDesktop.exe /f >nul 2>&1

echo 1/2 Nativ reteg forditasa (CMake)...
cmake -S "%HERE%." -B "%HERE%build" -G "Visual Studio 17 2022" -A x64 >> "%LOG%" 2>&1 || goto hiba
cmake --build "%HERE%build" --config Release --target hortoncam-desktop >> "%LOG%" 2>&1 || goto hiba

echo 2/2 Alkalmazas forditasa (.NET)...
dotnet build "%HERE%app\HortonCamDesktop.csproj" -c Release >> "%LOG%" 2>&1 || goto hiba

echo Inditas...
start "" "%HERE%app\bin\Release\net10.0\win-x64\HortonCamDesktop.exe"
echo KESZ - a Horton Cam Desktop elindult ^(tálcán is megtalálod^).
pause
exit /b 0

:hiba
echo.
echo HIBA tortent - kuldd el az app_log.txt-t Claude-nak.
pause
exit /b 1
