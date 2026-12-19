@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0.." || exit /b 1
if not defined QTDIR set "QTDIR=C:\Qt\6.10.2\msvc2022_64"
if not exist "%QTDIR%\bin\windeployqt.exe" goto prereq
set "PATH=%QTDIR%\bin;C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;%PATH%"
where cl >nul 2>nul || call :msvc
where cl >nul 2>nul || goto prereq
where ninja >nul 2>nul || goto prereq
where cmake >nul 2>nul || goto prereq
python --version || goto prereq
if not exist build-cantai mkdir build-cantai
cl /nologo /std:c++17 /EHsc /permissive- /Zc:__cplusplus /MD /utf-8 /I"%QTDIR%\include" /I"%QTDIR%\include\QtCore" /Fo"build-cantai\checkfragments.obj" /Fe"build-cantai\checkfragments.exe" cantai\checkfragments.cpp "%QTDIR%\lib\Qt6Core.lib" || goto fail
build-cantai\checkfragments.exe || goto fail
python cantai\framework.py apply || goto fail
set "dest=%CD%\build-cantai\install"
cmake -S . -B build-cantai -G Ninja -DCMAKE_BUILD_TYPE=Release -DMUE_RUN_LRELEASE=ON -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_POLICY_DEFAULT_CMP0141=NEW -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded -DMUE_BUILD_IMPEXP_MNX_MODULE=OFF -DMUSE_MODULE_DOCKWINDOW_KDDOCKWIDGETS_V2=OFF -DMUSE_MODULE_DIAGNOSTICS_CRASHPAD_CLIENT=OFF -DMUSE_ENABLE_UNIT_TESTS=OFF -DCMAKE_INSTALL_PREFIX="%dest%" || goto fail
cmake --build build-cantai --parallel 4 || goto fail
cmake --install build-cantai || goto fail
"%QTDIR%\bin\windeployqt.exe" --release --qmldir "%CD%\src" --qmldir "%CD%\muse\framework" --no-translations "%dest%\bin\MuseScoreStudio5.exe" || goto fail
python cantai\package.py "%dest%" || goto fail
exit /b 0

:msvc
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
exit /b 1

:prereq
echo Comprova les eines a cantai\README.md i el valor de QTDIR.
:fail
echo No s'ha completat el paquet. Revisa el missatge anterior.
if not defined CI pause
exit /b 1
