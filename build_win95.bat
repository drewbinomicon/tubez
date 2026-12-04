@echo off
REM build_win95.bat - Pure Win32 MinGW build + mpv/yt-dlp bundling into standalone installer.exe
REM Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini. (GPL-3.0)
REM Zero FLTK needed! Run inside MSYS2 MINGW32 shell.
setlocal

echo [1/4] Compiling pure Win32 tubez.exe and installer.exe [Win95-11 x86 Classic]...
make -f Makefile.win
if errorlevel 1 (
  echo Build failed. In MSYS2 run: pacman -S mingw-w64-i686-gcc make
  exit /b 1
)

echo [2/4] Installing mpv-win95.conf into portable_config\mpv.conf...
if not exist portable_config mkdir portable_config
copy /Y mpv-win95.conf portable_config\mpv.conf >nul

echo [3/4] Downloading latest yt-dlp.exe and portable mpv.exe (if missing)...
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\fetch_runtime.ps1" -Arch x86

echo [4/4] Packing tubez.exe + mpv.exe + yt-dlp.exe + LICENSE.txt into standalone installer.exe...
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\fetch_runtime.ps1" -Arch x86 -PackInstaller

echo.
echo Built pure Win32 tubez.exe AND standalone bundled installer.exe!
echo Run .\installer.exe to install everything (Start Menu, Desktop icon, Add/Remove Programs).
endlocal
