@echo off
rem Builds Vice City Lights & Sirens with Microsoft's C++ compiler.
rem   build.bat         build\VCLS.dll, the VCPDFR plugin
rem   build.bat tests   the tests of the rules, the settings and the sound
rem   build.bat world   the whole plugin against a made-up game
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSD=%%I"
call "%VSD%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set "F=/nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /D_USE_MATH_DEFINES /DNOMINMAX /Isdk\vicehook\inc /Isrc"
if not exist build\frames mkdir build\frames
if "%1"=="tests" goto tests
if "%1"=="world" goto world
if not exist build\p mkdir build\p
rc /nologo /fo build\p\vcls.res res\vcls.rc || exit /b 1
lib /nologo /machine:x64 /def:sdk\vicehook\ViceHook.def /out:build\p\ViceHook.lib >nul || exit /b 1
cl %F% /MP4 /LD /DVCLS_PLUGIN /Fobuild\p\ src\*.cpp /link build\p\vcls.res build\p\ViceHook.lib user32.lib winmm.lib /IMPLIB:build\p\VCLS.lib /OUT:build\VCLS.dll
exit /b %errorlevel%
:tests
if not exist build\t mkdir build\t
cl %F% /MP4 /Fobuild\t\ tests\tests.cpp src\synth.cpp src\mixer.cpp src\control.cpp src\extras.cpp src\config.cpp src\decode.cpp src\decoders.cpp /link /OUT:build\tests.exe || exit /b 1
build\tests.exe
exit /b %errorlevel%
:world
if not exist build\w mkdir build\w
rc /nologo /fo build\w\vcls.res res\vcls.rc || exit /b 1
cl %F% /MP4 /DVCLS_TEST /DVICEHOOK_BUILDING /Fobuild\w\ src\*.cpp tests\world.cpp /link build\w\vcls.res user32.lib winmm.lib /OUT:build\world.exe || exit /b 1
build\world.exe build/frames && build\world.exe meddled
exit /b %errorlevel%
