# SPDX-License-Identifier: GPL-3.0-only
# Run once from a checkout. Only the shortcut should move to the desktop.
param([string]$Destination = (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent))
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $Destination).Path
$exe = Join-Path $root 'MuseScore-Studio-Launcher.exe'
$link = Join-Path $root 'MuseScore Studio Personal.lnk'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$icon = Join-Path $PSScriptRoot '..\share\icons\AppIcon\MS4_AppIcon.ico'
$source = Join-Path $PSScriptRoot 'StudioLauncher.cs'
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($link)
if ((Test-Path -LiteralPath $link) -and ($shortcut.TargetPath -ne $exe -or $shortcut.Arguments)) {
    throw 'Ja existeix una altra drecera amb aquest nom.'
}
& $compiler /nologo /target:winexe /optimize+ /codepage:65001 "/win32icon:$icon" "/out:$exe" $source
if ($LASTEXITCODE) { throw 'Ha fallat la compilacio del programa.' }
$shortcut.TargetPath = $exe
$shortcut.WorkingDirectory = $root
$shortcut.IconLocation = "$exe,0"
$shortcut.Description = 'MuseScore Studio Personal - Cantai'
$shortcut.Save()
if ($shell.CreateShortcut($link).TargetPath -ne $exe) { throw 'Drecera incorrecta.' }
Write-Output $link
