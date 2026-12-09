@echo off
rem Builds CookieAddons.asi (double-click, or run it from a prompt). Then copy CookieAddons.asi into the mods folder, next
rem to Kerosene.asi (or any menu that loads Kerosene addons). It uses the ViceHook SDK in ..\..\sdk\vicehook; to use another, set VICEHOOK_SDK to the folder
rem with inc\natives.h.
setlocal
cd /d "%~dp0"
echo %CMDCMDLINE% | findstr /I /C:"/c " >nul && set "PAUSE_AT_END=1"
rem The compiler: from an x64 Native Tools prompt, or found with vswhere like Cookie Trainer's own build.bat.
where cl >nul 2>&1 && goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
rem Delayed expansion (!VSWHERE!) keeps the "Program Files (x86)" path from breaking the command line.
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS (echo Visual Studio's C++ compiler was not found: install "Desktop development with C++", or run this from an x64 Native Tools prompt. & goto fail)
call "%VCVARS%" >nul
where cl >nul 2>&1 || (echo cl.exe is still not available. & goto fail)
:have_cl

if "%VICEHOOK_SDK%"=="" set "VICEHOOK_SDK=%~dp0..\..\sdk\vicehook"
if not exist "%VICEHOOK_SDK%\inc\natives.h" (echo Can't find %VICEHOOK_SDK%\inc\natives.h & goto fail)
rem ViceHook.lib: the SDK's own if it has one, otherwise made here from its export list. (No trailing backslash in
rem VHLIBDIR: "...\" would escape the closing quote of /LIBPATH.)
set "VHLIBDIR="
if exist "%VICEHOOK_SDK%\ViceHook.lib" set "VHLIBDIR=%VICEHOOK_SDK%"
if exist "%VICEHOOK_SDK%\lib\ViceHook.lib" set "VHLIBDIR=%VICEHOOK_SDK%\lib"
if defined VHLIBDIR goto have_lib
lib /nologo /machine:x64 /def:"%VICEHOOK_SDK%\ViceHook.def" /out:ViceHook.lib >nul || goto fail
set "VHLIBDIR=%CD%"
:have_lib
rem The data tables (shops, vehicle categories) are made from ..\..\data by tools\gen_cookie_addons_data.py and kept in
rem the repository, so Python isn't needed here. version.h is Cookie Trainer's: Cookie Addons has the same version.
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /D_CRT_SECURE_NO_WARNINGS /I..\..\include /I..\..\src /I"%VICEHOOK_SDK%\inc" cookie_addons.cpp /Fe:CookieAddons.asi /link /NOLOGO /LIBPATH:"%VHLIBDIR%" ViceHook.lib user32.lib winhttp.lib
if errorlevel 1 goto fail
del cookie_addons.obj CookieAddons.exp CookieAddons.lib ViceHook.lib 2>nul
echo Built CookieAddons.asi
goto done
:fail
echo Build stopped.
set "FAILED=1"
:done
if defined PAUSE_AT_END pause
if defined FAILED exit /b 1
exit /b 0
