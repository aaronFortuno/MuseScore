@echo off
setlocal DisableDelayedExpansion
set "STUDIO_DIR=%~dp0bin"
powershell.exe -NoProfile -NonInteractive -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$exe=Join-Path $env:STUDIO_DIR 'MuseScoreStudio5.exe';" ^
  "if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Extreu el ZIP complet abans de crear la drecera.' };" ^
  "$desk=[Environment]::GetFolderPath('DesktopDirectory');" ^
  "$path=Join-Path $desk 'MuseScore Studio - Cantai.lnk';" ^
  "$shell=New-Object -ComObject WScript.Shell;" ^
  "$link=$shell.CreateShortcut($path);" ^
  "if ((Test-Path -LiteralPath $path) -and ($link.TargetPath -ne $exe -or $link.Arguments)) { throw 'Ja existeix una altra drecera amb aquest nom. Canvia-li el nom abans de continuar.' };" ^
  "$link.TargetPath=$exe; $link.WorkingDirectory=$env:STUDIO_DIR; $link.IconLocation=$exe+',0';" ^
  "$link.Description='MuseScore Studio amb Cantai i estils de connexio entre pentagrames'; $link.Save();" ^
  "if ($shell.CreateShortcut($path).TargetPath -ne $exe) { throw 'No s''ha pogut verificar la drecera.' }; Write-Output $path"
if errorlevel 1 (
    pause
    exit /b 1
)
exit /b 0
