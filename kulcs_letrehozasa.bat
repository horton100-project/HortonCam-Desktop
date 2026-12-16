@echo off
chcp 65001 >nul
setlocal
rem Horton Cam - EGYSZER: a kiadas-alairo kulcs letrehozasa (kulon kulcs, nem a Horton SSH-e).
rem A titkos kulcs: %USERPROFILE%\.horton-release\hortoncam-release-key.pem (jelszoval titkositva).
rem A nyilvanos fele az app\Core\ReleaseKey.cs-be kerul (ez bekerul a programba es a GitHubra).
set "HERE=%~dp0"
dotnet run --project "%HERE%tools\ReleaseSign" -- keygen
echo.
echo Fontos: mentsd el a kulcsfajlt (pl. a Drive-on levo jelszavas 7-Zipbe), es jegyezd meg a jelszot.
echo Nelkuluk nem adhato ki frissites.
pause
