# tubez (Windows 95-11 Pure Win32 YouTube Player)

Lightweight, standalone Windows YouTube desktop client written in 100% pure Win32 C++17 (zero FLTK, zero Electron, zero Qt, zero external GUI DLLs), with an embedded `mpv.exe` video pane, draggable side-by-side search results, and a single-file `installer.exe`.

> **Note:** YouTube Account login is not working yet in this build. Public YouTube search and video playback work normally.

## Features
- Pure Win32 classic Windows 95-11 interface (< 400 MB total working-set RAM budget across `tubez.exe`, `mpv.exe`, and `yt-dlp.exe`)
- Embedded `mpv.exe` playback pane (`--wid=<HWND>`) on the left + Search Results list on the right with a draggable vertical splitter and automatic resize protection
- Native WinINet YouTube search + `Next +10` pagination via `yt-dlp.exe`
- Selectable quality presets (360p, 480p, 720p, 1080p Full HD, 1440p 2K, 2160p 4K, Best Available, Audio Only)
- Standalone `installer.exe` embedding `tubez.exe`, `mpv.exe`, `yt-dlp.exe`, `deno.exe`, `mpv-win95.conf`, and the GNU GPL v3.0 license agreement

## Build with Visual Studio Community 2026 (Recommended)
1. Install **Visual Studio Community 2026** with the **Desktop development with C++** workload.
2. Open PowerShell or Command Prompt inside this folder and run:
   ```cmd
   .\build_vs2026.bat
   ```
   (Defaults to `x86`; optionally pass `x64` or `x86`.)
3. Run the bundled installer:
   ```cmd
   .\installer.exe
   ```

## Alternative Build (MSYS2 MinGW-w64 / Genuine Windows 95-ME x86)
```cmd
.\build_win95.bat
.\installer.exe
```

## License
Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. See `LICENSE.txt` for full details.
