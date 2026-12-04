// tubez / fltk-ytx - Lightweight YouTube Client for Windows 95-11 & Linux Fluxbox
// Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.
//
// win95_icons.h - Embedded 16x16 16-color Windows 95 pixel icons (Pure Win32 GDI)
// Zero FLTK, zero PNG/SVG/WebP decoders; converts pixel tables directly to Win32 HICON.
#pragma once

#include <windows.h>
#include <cstring>

static const char *const xpm_win95_search[16] = {
  "                ",
  "    .....       ",
  "   .ccccc.      ",
  "  .cwwcccc.     ",
  "  .cwwcccc.     ",
  "  .ccccccc.     ",
  "  .ccccccc.     ",
  "   .ccccc.      ",
  "    .....o.     ",
  "         .oo.   ",
  "          .oo.  ",
  "           .oo. ",
  "            .oo.",
  "             .. ",
  "                ",
  "                "
};

static const char *const xpm_win95_play[16] = {
  "                ",
  "                ",
  "    .           ",
  "    .gg         ",
  "    .lggg       ",
  "    .lggggg     ",
  "    .lggggggg   ",
  "    .ggggggggg. ",
  "    .ggggggggg. ",
  "    .ggggggg    ",
  "    .ggggg      ",
  "    .ggg        ",
  "    .g          ",
  "    .           ",
  "                ",
  "                "
};

static const char *const xpm_win95_stop[16] = {
  "                ",
  "                ",
  "   ..........   ",
  "   .hhhhhhhh.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   .hrrrrrrr.   ",
  "   ..........   ",
  "                ",
  "                ",
  "                "
};

static const char *const xpm_win95_key[16] = {
  "                ",
  "                ",
  "                ",
  "  .....         ",
  " .yyyyy.        ",
  ".yy..yyy........",
  ".yy..yyyyyyyyyy.",
  ".yyyyyyy...yy.y.",
  " .yyyyy.  .yy.y.",
  "  .....   .oo.o.",
  "           .. . ",
  "                ",
  "                ",
  "                ",
  "                ",
  "                "
};

static const char *const xpm_win95_folder[16] = {
  "                ",
  "                ",
  " ......         ",
  ".yyyyyy.        ",
  ".yyyyyyy....... ",
  ".wwwwwwwwwwwww. ",
  ".yyyyyyyyyyyyy. ",
  ".yyyyyggggyyyy. ",
  ".yyyyygwwgyyyy. ",
  ".yyyyyggggyyyy. ",
  ".yyyyyyyyyyyyy. ",
  ".ooooooooooooo. ",
  " .............. ",
  "                ",
  "                ",
  "                "
};

static const char *const xpm_win95_console[16] = {
  "                ",
  " .............. ",
  " .bbbbbbbbbbbb. ",
  " .bbbbbbbbbbbb. ",
  " .............. ",
  " .            . ",
  " . gg         . ",
  " . g   g      . ",
  " . g          . ",
  " . gg  g www  . ",
  " .            . ",
  " .            . ",
  " .............. ",
  "                ",
  "                ",
  "                "
};

static inline COLORREF win95_palette_rgb(char ch) {
  switch (ch) {
    case '.': return RGB(0, 0, 0);
    case 'w': return RGB(255, 255, 255);
    case 'c': return RGB(0, 255, 255);
    case 'o': return RGB(128, 128, 0);
    case 'g': return RGB(0, 128, 0);
    case 'l': return RGB(0, 255, 0);
    case 'r': return RGB(192, 0, 0);
    case 'h': return RGB(255, 0, 0);
    case 'y': return RGB(255, 255, 0);
    case 'b': return RGB(0, 0, 128);
    default:  return RGB(192, 192, 192);
  }
}

// Convert a 16x16 Win95 pixel table into a native Win32 HICON (works Win95 through Win11)
static inline HICON create_win95_icon(const char *const rows[16]) {
  BITMAPINFO bi = {};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = 16;
  bi.bmiHeader.biHeight = -16; // top-down
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;

  DWORD *pixels = nullptr;
  HDC hdc = GetDC(nullptr);
  HBITMAP hColor = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, reinterpret_cast<void **>(&pixels), nullptr, 0);
  HBITMAP hMask = CreateBitmap(16, 16, 1, 1, nullptr);
  if (hColor && hMask && pixels) {
    HDC maskDc = CreateCompatibleDC(hdc);
    HGDIOBJ oldMask = SelectObject(maskDc, hMask);
    for (int y = 0; y < 16; ++y) {
      for (int x = 0; x < 16; ++x) {
        char ch = rows[y][x];
        if (ch == ' ') {
          pixels[y * 16 + x] = 0;
          SetPixel(maskDc, x, y, RGB(255, 255, 255));
        } else {
          COLORREF c = win95_palette_rgb(ch);
          pixels[y * 16 + x] = (0xFFu << 24) | (static_cast<DWORD>(GetRValue(c)) << 16) |
                               (static_cast<DWORD>(GetGValue(c)) << 8) | static_cast<DWORD>(GetBValue(c));
          SetPixel(maskDc, x, y, RGB(0, 0, 0));
        }
      }
    }
    SelectObject(maskDc, oldMask);
    DeleteDC(maskDc);
  }
  ReleaseDC(nullptr, hdc);

  ICONINFO ii = {};
  ii.fIcon = TRUE;
  ii.hbmColor = hColor;
  ii.hbmMask = hMask;
  HICON hIcon = (hColor && hMask) ? CreateIconIndirect(&ii) : nullptr;
  if (hColor) DeleteObject(hColor);
  if (hMask) DeleteObject(hMask);
  return hIcon;
}
