@echo off
setlocal DisableDelayedExpansion
set "CM_CANTAI_MANUAL=1"
set "bin=%~dp0bin"
if not exist "%bin%\MuseScoreStudio5.exe" goto missing
if "%~1"=="" (
    start "" /D "%bin%" "%bin%\MuseScoreStudio5.exe" || goto missing
) else (
    if not exist "%~f1" goto missing
    start "" /D "%bin%" "%bin%\MuseScoreStudio5.exe" "%~f1" || goto missing
)
exit /b 0

:missing
echo No s'ha pogut obrir MuseScore Studio 5 o la partitura.
echo Extreu tot el ZIP abans d'obrir aquest fitxer. Si treballes amb el codi,
echo fes servir el llancador de la carpeta que genera Compila-Cantai.cmd.
pause
exit /b 1
