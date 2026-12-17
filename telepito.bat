@echo off
chcp 65001 >nul
setlocal
rem Horton Cam Desktop - telepito keszitese: nativ reteg + kamera-DLL (CMake), app (.NET, onallo),
rem C++ futtatokonyvtar az app mellé, majd Inno Setup. Eredmeny: ..\release\HortonCam-Desktop-VERZIO-setup.exe
rem Sima felhasznalokent futtathato (a telepites maga kér rendszergazdai jogot).
set "HERE=%~dp0"
if not defined HCD_VER set "HCD_VER=0.2.0-beta"
if not defined HCD_FILEVER set "HCD_FILEVER=0.2.0.0"
title Horton Cam Desktop - telepito %HCD_VER%
set "LOG=%HERE%telepito_log.txt"
echo === %date% %time% %HCD_VER% === > "%LOG%"

where dotnet >nul 2>&1 || ( echo Nincs telepitve a .NET SDK ^(dotnet^). & call :szunet & exit /b 1 )
dotnet --list-sdks 2>nul | findstr /b /c:"10." >nul || ( echo A .NET 10 SDK kell ^(https://dotnet.microsoft.com/download/dotnet/10.0^). Telepitsd, majd futtasd ujra. & call :szunet & exit /b 1 )
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%LocalAppData%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" ( echo Nincs telepitve az Inno Setup 6. & call :szunet & exit /b 1 )

taskkill /im HortonCamDesktop.exe /f >nul 2>&1

echo 1/4 Nativ reteg es kamera-DLL (CMake, Release)...
cmake -S "%HERE%." -B "%HERE%build" -G "Visual Studio 17 2022" -A x64 -DHCD_VERSION_STR=%HCD_VER% >> "%LOG%" 2>&1 || goto hiba
cmake --build "%HERE%build" --config Release --target hortoncam-desktop HortonCamVCam >> "%LOG%" 2>&1 || goto hiba

echo 2/4 Alkalmazas (.NET, onallo csomag)...
if exist "%HERE%publish\app" rmdir /s /q "%HERE%publish\app"
dotnet publish "%HERE%app\HortonCamDesktop.csproj" -c Release -r win-x64 --self-contained true -p:Version=%HCD_VER% -o "%HERE%publish\app" >> "%LOG%" 2>&1 || goto hiba

echo 3/4 C++ futtatokonyvtar az app melle...
set "VSDIR="
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VSDIR=%%i"
set "CRT="
for /d %%d in ("%VSDIR%\VC\Redist\MSVC\*") do if exist "%%d\x64\Microsoft.VC143.CRT\vcruntime140.dll" set "CRT=%%d\x64\Microsoft.VC143.CRT"
if not defined CRT ( echo Nem talalom a Visual C++ futtatokonyvtarat a Visual Studioban. >> "%LOG%" & goto hiba )
for %%f in (vcruntime140.dll vcruntime140_1.dll msvcp140.dll) do copy /y "%CRT%\%%f" "%HERE%publish\app\" >> "%LOG%" 2>&1 || goto hiba

echo 4/4 Telepito (Inno Setup)...
"%ISCC%" /Q /DAppVersion=%HCD_VER% /DFileVersion=%HCD_FILEVER% "%HERE%installer\HortonCam-Desktop.iss" >> "%LOG%" 2>&1 || goto hiba

echo.
echo KESZ: release\HortonCam-Desktop-%HCD_VER%-setup.exe
call :szunet
exit /b 0

:hiba
echo.
echo HIBA tortent - kuldd el a telepito_log.txt-t Claude-nak.
call :szunet
exit /b 1

:szunet
if not defined HC_NOPAUSE pause
exit /b 0
