@echo off
REM build_vs2026.bat - Pure Win32 Build with Visual Studio Community 2026 + Auto-Bundle mpv.exe & yt-dlp.exe
REM Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini. (GPL-3.0)
REM Usage:
REM   build_vs2026.bat        (builds x86 pure Win32 app + fetches mpv.exe/yt-dlp.exe + bundles installer.exe)
REM   build_vs2026.bat x64    (force 64-bit x64 build)
REM   build_vs2026.bat x86    (force 32-bit x86 build)
setlocal
pushd "%~dp0"

set "ARCH=x86"
for %%A in (%*) do (
  if /I "%%~A"=="x86" set "ARCH=x86"
  if /I "%%~A"=="x64" set "ARCH=x64"
)

echo ============================================================================
echo  tubez (Pure Win32) - Visual Studio Community 2026 Build [%ARCH%]
echo  Copyright (C) 2026 Andrew D. Harris ^<andrew2325@gmail.com^> with the help of Gemini.
echo ============================================================================

REM ---------------------------------------------------------------------------
REM 1. Locate Visual Studio Community 2026 (v18.x) without nested parentheses
REM ---------------------------------------------------------------------------
set "VS_INSTALL="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :vs_fallback

"%VSWHERE%" -version "[18.0,19.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "%TEMP%\fltk_vs_path.txt" 2>nul
set /p VS_INSTALL=<"%TEMP%\fltk_vs_path.txt"
if defined VS_INSTALL goto :vs_cleanup

"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "%TEMP%\fltk_vs_path.txt" 2>nul
set /p VS_INSTALL=<"%TEMP%\fltk_vs_path.txt"

:vs_cleanup
del /Q "%TEMP%\fltk_vs_path.txt" 2>nul

:vs_fallback
if not defined VS_INSTALL if exist "C:\Program Files\Microsoft Visual Studio\2026\Community\VC\Auxiliary\Build\vcvarsall.bat" set "VS_INSTALL=C:\Program Files\Microsoft Visual Studio\2026\Community"
if not defined VS_INSTALL if exist "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" set "VS_INSTALL=C:\Program Files\Microsoft Visual Studio\18\Community"

if not defined VS_INSTALL goto :err_no_vs
set "VCVARS=%VS_INSTALL%\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARS%" goto :err_no_vs

echo [1/5] Initializing Visual Studio 2026 C++ environment [%ARCH%]...
echo       %VS_INSTALL%
call "%VCVARS%" %ARCH% >nul
if not errorlevel 1 goto :vc_ok

if /I not "%ARCH%"=="x86" goto :err_vcvars
echo [WARN] x86 C++ toolset not available - retrying with x64...
set "ARCH=x64"
call "%VCVARS%" x64 >nul
if errorlevel 1 goto :err_vcvars

:vc_ok

REM ---------------------------------------------------------------------------
REM 2. Compile Win32 resources (win95_app.ico + GPL 3.0 VERSIONINFO)
REM ---------------------------------------------------------------------------
echo [2/5] Compiling win95_icons.rc with rc.exe...
rc.exe /nologo /fo win95_icons.res win95_icons.rc
if errorlevel 1 goto :err_rc

REM ---------------------------------------------------------------------------
REM 3. Compile pure Win32 tubez.exe and installer.exe with cl.exe
REM ---------------------------------------------------------------------------
set "WIN_LIBS=user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib ole32.lib uuid.lib advapi32.lib wininet.lib"

echo [3/5] Compiling pure Win32 tubez.exe and installer.exe with cl.exe...
cl.exe /nologo /std:c++17 /O2 /MT /EHsc /GR- /W3 ^
  /DWIN32 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX ^
  main_win.cpp win95_icons.res ^
  /Fe:tubez.exe ^
  /link /SUBSYSTEM:WINDOWS %WIN_LIBS%
if errorlevel 1 goto :err_cl_app

cl.exe /nologo /std:c++17 /O2 /MT /EHsc /GR- /W3 ^
  /DWIN32 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX ^
  installer.cpp win95_icons.res ^
  /Fe:installer.exe ^
  /link /SUBSYSTEM:WINDOWS %WIN_LIBS%
if errorlevel 1 goto :err_cl_inst

del /Q main_win.obj installer.obj win95_icons.res 2>nul

REM ---------------------------------------------------------------------------
REM 4. Stage mpv-win95.conf and auto-fetch official yt-dlp.exe + mpv.exe
REM ---------------------------------------------------------------------------
echo [4/5] Staging mpv.conf and downloading yt-dlp.exe + official mpv.exe (if missing)...
if not exist portable_config mkdir portable_config
copy /Y mpv-win95.conf portable_config\mpv.conf >nul
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\fetch_runtime.ps1" -Arch %ARCH%

REM ---------------------------------------------------------------------------
REM 5. Bundle tubez.exe + mpv.exe + yt-dlp.exe + LICENSE.txt inside installer.exe
REM ---------------------------------------------------------------------------
echo [5/5] Bundling tubez.exe, mpv.exe, yt-dlp.exe, and GPL 3.0 LICENSE.txt into standalone installer.exe...
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\fetch_runtime.ps1" -Arch %ARCH% -PackInstaller

echo.
echo ============================================================================
echo  SUCCESS! Built standalone bundled installer.exe and tubez.exe!
echo  - installer.exe now embeds tubez.exe + mpv.exe + yt-dlp.exe + LICENSE.txt.
echo  - Run .\installer.exe anywhere to install Start Menu entry, Desktop icon,
echo    and Add/Remove Programs uninstaller (~200 KB uninstall.exe).
echo ============================================================================
popd
endlocal
exit /b 0

:err_no_vs
echo [ERROR] Visual Studio Community 2026 with "Desktop development with C++" was not found.
echo         Open Visual Studio Installer and ensure "Desktop development with C++" is checked.
goto :fail

:err_vcvars
echo [ERROR] Failed to initialize vcvarsall.bat %ARCH%.
goto :fail

:err_rc
echo [ERROR] rc.exe failed compiling win95_icons.rc.
goto :fail

:err_cl_app
echo [ERROR] Failed to compile tubez.exe.
goto :fail

:err_cl_inst
echo [ERROR] Failed to compile installer.exe.
goto :fail

:fail
popd
endlocal
exit /b 1
