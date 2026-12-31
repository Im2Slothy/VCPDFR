@echo off
rem Builds a plugin with Microsoft's C++ compiler (the free Visual Studio Build Tools, "Desktop development with C++").
rem   build.bat boat-seller       examples\boat-seller\*.cpp  ->  build\BoatSeller.dll
rem   build.bat D:\my\plugin      the same for a folder of yours
rem The name of the DLL is the folder's, without the dashes. Put it in mods\vcpdfr\plugins and press Insert in the game.
setlocal enabledelayedexpansion
set "SDK=%~dp0"
set "FROM=%SDK%examples\%~1"
if exist "%~1\*.cpp" set "FROM=%~f1"
if "%~1"=="" goto how
if not exist "%FROM%\*.cpp" goto how
for %%F in ("%FROM%") do set "NAME=%%~nxF"
if "%~1"=="boat-seller" set "NAME=BoatSeller"
if "%~1"=="notebook" set "NAME=Notebook"
set "NAME=%NAME:-=%"
where cl >nul 2>&1 || for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
where cl >nul 2>&1 || (echo No C++ compiler found: install the Visual Studio Build Tools with "Desktop development with C++". & exit /b 1)
set "OUT=%SDK%build"
set "OBJ=%OUT%\%NAME%"
if not exist "%OBJ%" mkdir "%OBJ%"
lib /nologo /machine:x64 /def:"%SDK%..\vicehook\ViceHook.def" /out:"%OBJ%\ViceHook.lib" >nul || exit /b 1
cl /nologo /LD /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /I"%SDK%." /I"%SDK%..\vicehook\inc" /Fo"%OBJ%\\" "%FROM%\*.cpp" /link "%OBJ%\ViceHook.lib" user32.lib /IMPLIB:"%OBJ%\%NAME%.lib" /OUT:"%OUT%\%NAME%.dll" || exit /b 1
echo Built %OUT%\%NAME%.dll
exit /b 0
:how
echo Which plugin? build.bat boat-seller, build.bat notebook, or build.bat and the folder your .cpp files are in.
exit /b 1
