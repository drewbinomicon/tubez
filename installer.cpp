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
// installer.cpp - Pure Win32 Classic Windows 95-11 Setup Wizard & Built-In Uninstaller
// Zero third-party dependencies (no FLTK, no Qt, no .NET, no NSIS).
// Compiles cleanly with Visual Studio Community 2026 (cl.exe) or MinGW-w64 (g++)
// targeting 32-bit x86 (Win95-11).
// Features:
//   - Baked-in GNU GPL v3.0 Licensing Agreement attributing the work to
//     Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.
//   - Requires accepting the GNU GPL v3.0 agreement before installation
//   - Writes LICENSE.txt and installs tubez.exe, mpv-win95.conf (+ mpv.exe/yt-dlp.exe/deno.exe)
//   - Creates Start Menu entries & Desktop icon (.lnk via COM IShellLinkA)
//   - Registers in Add/Remove Programs (Uninstall registry key)
//   - Doubles as uninstall.exe when invoked with /uninstall (or /uninstall /quiet)

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shlguid.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static constexpr const char *UNINSTALL_REG_KEY =
  "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\tubez";
static constexpr const char *APP_DISPLAY_NAME = "tubez";
static constexpr const char *APP_VERSION      = "1.0.0";
static constexpr const char *APP_PUBLISHER    = "Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.";
static constexpr const char *START_MENU_DIR   = "tubez";
static constexpr const char *SHORTCUT_NAME    = "tubez.lnk";
static constexpr const char *UNINST_LNK_NAME  = "Uninstall tubez.lnk";

// Complete GNU General Public License v3.0 agreement baked directly into installer.exe
static const char *const BAKED_GPL3_LINES[] = {
  "tubez / fltk-ytx - Lightweight Classic YouTube Client (Windows 95-11 & Linux Fluxbox)",
  "Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.",
  "",
  "                    GNU GENERAL PUBLIC LICENSE",
  "                       Version 3, 29 June 2007",
  "",
  " Copyright (C) 2007 Free Software Foundation, Inc. <https://fsf.org/>",
  " Everyone is permitted to copy and distribute verbatim copies",
  " of this license document, but changing it is not allowed.",
  "",
  "                            Preamble",
  "",
  "  The GNU General Public License is a free, copyleft license for",
  "software and other kinds of works.",
  "",
  "  The licenses for most software and other practical works are designed",
  "to take away your freedom to share and change the works. By contrast,",
  "the GNU General Public License is intended to guarantee your freedom to",
  "share and change all versions of a program--to make sure it remains free",
  "software for all its users. We, the Free Software Foundation, use the",
  "GNU General Public License for most of our software; it applies also to",
  "any other work released this way by its authors. You can apply it to",
  "your programs, too.",
  "",
  "  When we speak of free software, we are referring to freedom, not",
  "price. Our General Public Licenses are designed to make sure that you",
  "have the freedom to distribute copies of free software (and charge for",
  "them if you wish), that you receive source code or can get it if you",
  "want it, that you can change the software or use pieces of it in new",
  "free programs, and that you know you can do these things.",
  "",
  "                       TERMS AND CONDITIONS",
  "",
  "  0. Definitions.",
  "  \"This License\" refers to version 3 of the GNU General Public License.",
  "  \"The Program\" refers to any copyrightable work licensed under this",
  "License, including tubez / fltk-ytx (Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.).",
  "  \"Corresponding Source\" for a work in object code form means all the",
  "source code needed to generate, install, and (for an executable work)",
  "run the object code and to modify the work.",
  "",
  "  1. Source Code.",
  "  The \"source code\" for a work means the preferred form of the work for",
  "making modifications to it. \"Object code\" means any non-source form of",
  "a work.",
  "",
  "  2. Basic Permissions.",
  "  All rights granted under this License are granted for the term of",
  "copyright on the Program, and are irrevocable provided the stated",
  "conditions are met. This License explicitly affirms your unlimited",
  "permission to run the unmodified Program.",
  "",
  "  3. Protecting Users' Legal Rights From Anti-Circumvention Law.",
  "  No covered work shall be deemed part of an effective technological",
  "measure under any applicable law fulfilling obligations under article",
  "11 of the WIPO copyright treaty adopted on 20 December 1996.",
  "",
  "  4. Conveying Verbatim Copies.",
  "  You may convey verbatim copies of the Program's source code as you",
  "receive it, in any medium, provided that you conspicuously and",
  "appropriately publish on each copy an appropriate copyright notice;",
  "keep intact all notices stating that this License and any non-permissive",
  "terms added in accord with section 7 apply to the code; keep intact all",
  "notices of the absence of any warranty; and give all recipients a copy",
  "of this License along with the Program.",
  "",
  "  5. Conveying Modified Source Versions.",
  "  You may convey a work based on the Program, or the modifications to",
  "produce it from the Program, in the form of source code under the terms",
  "of section 4, provided that you also carry prominent notices stating",
  "that you modified it, and giving a relevant date, and license the entire",
  "work, as a whole, under this License to anyone who comes into possession",
  "of a copy.",
  "",
  "  6. Conveying Non-Source Forms.",
  "  You may convey a covered work in object code form under the terms of",
  "sections 4 and 5, provided that you also convey the machine-readable",
  "Corresponding Source under the terms of this License.",
  "",
  "  7. Additional Terms.",
  "  \"Additional permissions\" are terms that supplement the terms of this",
  "License by making exceptions from one or more of its conditions.",
  "",
  "  8. Termination.",
  "  You may not propagate or modify a covered work except as expressly",
  "provided under this License.",
  "",
  "  9. Acceptance Not Required for Having Copies.",
  "  You are not required to accept this License in order to receive or",
  "run a copy of the Program.",
  "",
  "  10. Automatic Licensing of Downstream Recipients.",
  "  Each time you convey a covered work, the recipient automatically",
  "receives a license from the original licensors, to run, modify and",
  "propagate that work, subject to this License.",
  "",
  "  11. Patents.",
  "  Each contributor grants you a non-exclusive, worldwide, royalty-free",
  "patent license under the contributor's essential patent claims.",
  "",
  "  12. No Surrender of Others' Freedom.",
  "  If conditions are imposed on you that contradict the conditions of",
  "this License, they do not excuse you from the conditions of this License.",
  "",
  "  13. Use with the GNU Affero General Public License.",
  "  Notwithstanding any other provision of this License, you have",
  "permission to link or combine any covered work with a work licensed",
  "under version 3 of the GNU Affero General Public License into a single",
  "combined work.",
  "",
  "  14. Revised Versions of this License.",
  "  The Free Software Foundation may publish revised and/or new versions",
  "of the GNU General Public License from time to time.",
  "",
  "  15. Disclaimer of Warranty.",
  "  THERE IS NO WARRANTY FOR THE PROGRAM, TO THE EXTENT PERMITTED BY",
  "APPLICABLE LAW. EXCEPT WHEN OTHERWISE STATED IN WRITING THE COPYRIGHT",
  "HOLDERS AND/OR OTHER PARTIES PROVIDE THE PROGRAM \"AS IS\" WITHOUT",
  "WARRANTY OF ANY KIND, EITHER EXPRESSED OR IMPLIED, INCLUDING, BUT NOT",
  "LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A",
  "PARTICULAR PURPOSE. THE ENTIRE RISK AS TO THE QUALITY AND PERFORMANCE",
  "OF THE PROGRAM IS WITH YOU.",
  "",
  "  16. Limitation of Liability.",
  "  IN NO EVENT UNLESS REQUIRED BY APPLICABLE LAW OR AGREED TO IN WRITING",
  "WILL ANY COPYRIGHT HOLDER, OR ANY OTHER PARTY WHO MODIFIES AND/OR",
  "CONVEYS THE PROGRAM AS PERMITTED ABOVE, BE LIABLE TO YOU FOR DAMAGES,",
  "INCLUDING ANY GENERAL, SPECIAL, INCIDENTAL OR CONSEQUENTIAL DAMAGES",
  "ARISING OUT OF THE USE OR INABILITY TO USE THE PROGRAM.",
  "",
  "  17. Interpretation of Sections 15 and 16.",
  "  If the disclaimer of warranty and limitation of liability provided",
  "above cannot be given local legal effect according to their terms,",
  "reviewing courts shall apply local law that most closely approximates",
  "an absolute waiver of all civil liability in connection with the Program.",
  "",
  "Full canonical text: https://www.gnu.org/licenses/gpl-3.0.txt",
  "",
  "-----------------------------------------------------------------------",
  "Attribution Notice:",
  "  tubez / fltk-ytx",
  "  Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.",
  "  Licensed under the GNU General Public License v3.0 (GPL-3.0-or-later).",
  ""
};

static std::string build_baked_gpl3_license() {
  std::string out;
  out.reserve(8192);
  const size_t count = sizeof(BAKED_GPL3_LINES) / sizeof(BAKED_GPL3_LINES[0]);
  for (size_t i = 0; i < count; ++i) {
    out += BAKED_GPL3_LINES[i];
    if (i + 1 < count) out += "\r\n";
  }
  return out;
}

static bool write_text_file(const std::string &path, const std::string &content) {
  HANDLE hf = CreateFileA(
    path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
  );
  if (hf == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  BOOL ok = WriteFile(hf, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
  CloseHandle(hf);
  return ok != FALSE && written == content.size();
}

enum SetupControlId {
  ID_GPL_EDIT     = 101,
  ID_ACCEPT_CHK   = 102,
  ID_DIR_EDIT     = 103,
  ID_BROWSE_BTN   = 104,
  ID_START_CHK    = 105,
  ID_DESKTOP_CHK  = 106,
  ID_ADDREM_CHK   = 107,
  ID_INSTALL_BTN  = 108,
  ID_CANCEL_BTN   = 109,
  ID_STATUS_BAR   = 110,
};

typedef HRESULT(WINAPI * SetWindowThemeFn)(HWND, LPCWSTR, LPCWSTR);

static BOOL CALLBACK disable_child_theme_proc(HWND child, LPARAM lp) {
  auto fn = reinterpret_cast<SetWindowThemeFn>(lp);
  if (fn) fn(child, L"", L"");
  return TRUE;
}

// Dynamically disable UxTheme & DWM chrome so Setup renders authentic Win95 bevels on XP..11
static void apply_win95_chrome(HWND hwnd) {
  if (!hwnd) return;
  HMODULE hUx = LoadLibraryA("uxtheme.dll");
  if (hUx) {
    auto fn = reinterpret_cast<SetWindowThemeFn>(GetProcAddress(hUx, "SetWindowTheme"));
    if (fn) {
      fn(hwnd, L"", L"");
      EnumChildWindows(hwnd, disable_child_theme_proc, reinterpret_cast<LPARAM>(fn));
    }
    FreeLibrary(hUx);
  }
  HMODULE hDwm = LoadLibraryA("dwmapi.dll");
  if (hDwm) {
    typedef HRESULT(WINAPI * DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(hDwm, "DwmSetWindowAttribute"));
    if (fn) {
      DWORD policy = 1; // DWMNCRP_DISABLED
      fn(hwnd, 2, &policy, sizeof(policy));
    }
    FreeLibrary(hDwm);
  }
}

static std::string get_exe_dir() {
  char path[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, path, MAX_PATH);
  std::string s(path);
  size_t pos = s.find_last_of("\\/");
  return (pos == std::string::npos) ? "." : s.substr(0, pos);
}

static std::string get_exe_path() {
  char path[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, path, MAX_PATH);
  return std::string(path);
}

static bool get_special_folder(int csidl, std::string &out) {
  char buf[MAX_PATH] = {};
  typedef BOOL(WINAPI * SHGetSpecialFolderPathAFn)(HWND, LPSTR, int, BOOL);
  HMODULE hShell = LoadLibraryA("shell32.dll");
  if (hShell) {
    auto fn = reinterpret_cast<SHGetSpecialFolderPathAFn>(
      GetProcAddress(hShell, "SHGetSpecialFolderPathA")
    );
    if (fn && fn(nullptr, buf, csidl, TRUE)) {
      out = buf;
      FreeLibrary(hShell);
      return !out.empty();
    }
    FreeLibrary(hShell);
  }
  LPITEMIDLIST pidl = nullptr;
  if (SUCCEEDED(SHGetSpecialFolderLocation(nullptr, csidl, &pidl)) && pidl) {
    BOOL ok = SHGetPathFromIDListA(pidl, buf);
    CoTaskMemFree(pidl);
    if (ok && buf[0] != '\0') {
      out = buf;
      return true;
    }
  }
  return false;
}

static std::string default_install_dir() {
  const char *local_app = std::getenv("LOCALAPPDATA");
  if (local_app && *local_app) {
    return std::string(local_app) + "\\Programs\\tubez";
  }
  const char *prog_files = std::getenv("ProgramFiles");
  if (prog_files && *prog_files) {
    return std::string(prog_files) + "\\tubez";
  }
  return "C:\\Program Files\\tubez";
}

// Validate install path to block drive roots, traversal, or system directories
static bool is_safe_install_dir(const std::string &raw) {
  if (raw.size() < 6) return false;
  if (!((raw[0] >= 'A' && raw[0] <= 'Z') || (raw[0] >= 'a' && raw[0] <= 'z')) || raw[1] != ':' || raw[2] != '\\') {
    return false;
  }
  if (raw.find("..") != std::string::npos) return false;
  std::string lower = raw;
  for (char &c : lower) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  while (!lower.empty() && (lower.back() == '\\' || lower.back() == '/')) lower.pop_back();
  if (lower.size() <= 3) return false;
  if (lower == "c:\\windows" || lower == "c:\\program files" || lower == "c:\\program files (x86)") {
    return false;
  }
  return true;
}

static void create_dir_recursive(const std::string &dir) {
  std::string acc;
  for (size_t i = 0; i < dir.size(); ++i) {
    acc.push_back(dir[i]);
    if ((dir[i] == '\\' || dir[i] == '/') && acc.size() > 3) {
      CreateDirectoryA(acc.c_str(), nullptr);
    }
  }
  CreateDirectoryA(dir.c_str(), nullptr);
}

static bool create_shortcut_lnk(
  const std::string &lnk_path,
  const std::string &target_exe,
  const std::string &args,
  const std::string &work_dir,
  const std::string &desc,
  const std::string &icon_path
) {
  IShellLinkA *psl = nullptr;
  HRESULT hr = CoCreateInstance(
    CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkA, reinterpret_cast<void **>(&psl)
  );
  if (FAILED(hr) || !psl) return false;

  psl->SetPath(target_exe.c_str());
  if (!args.empty()) psl->SetArguments(args.c_str());
  psl->SetWorkingDirectory(work_dir.c_str());
  psl->SetDescription(desc.c_str());
  psl->SetIconLocation(icon_path.c_str(), 0);

  IPersistFile *ppf = nullptr;
  hr = psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&ppf));
  bool ok = false;
  if (SUCCEEDED(hr) && ppf) {
    WCHAR wide_lnk[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, lnk_path.c_str(), -1, wide_lnk, MAX_PATH);
    ok = SUCCEEDED(ppf->Save(wide_lnk, TRUE));
    ppf->Release();
  }
  psl->Release();
  return ok;
}

static bool write_reg_sz(HKEY hKey, const char *name, const std::string &val) {
  return RegSetValueExA(
    hKey, name, 0, REG_SZ,
    reinterpret_cast<const BYTE *>(val.c_str()),
    static_cast<DWORD>(val.size() + 1)
  ) == ERROR_SUCCESS;
}

static bool write_reg_dword(HKEY hKey, const char *name, DWORD val) {
  return RegSetValueExA(
    hKey, name, 0, REG_DWORD,
    reinterpret_cast<const BYTE *>(&val),
    sizeof(val)
  ) == ERROR_SUCCESS;
}

static bool register_add_remove_programs(const std::string &install_dir) {
  std::string exe_path = install_dir + "\\tubez.exe";
  std::string uninst_cmd = "\"" + install_dir + "\\uninstall.exe\" /uninstall";
  std::string quiet_cmd = "\"" + install_dir + "\\uninstall.exe\" /uninstall /quiet";
  std::string icon_loc = exe_path + ",0";

  HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
  bool any_ok = false;
  for (HKEY root : roots) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExA(root, UNINSTALL_REG_KEY, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
      write_reg_sz(hKey, "DisplayName", APP_DISPLAY_NAME);
      write_reg_sz(hKey, "DisplayVersion", APP_VERSION);
      write_reg_sz(hKey, "Publisher", APP_PUBLISHER);
      write_reg_sz(hKey, "DisplayIcon", icon_loc);
      write_reg_sz(hKey, "InstallLocation", install_dir);
      write_reg_sz(hKey, "UninstallString", uninst_cmd);
      write_reg_sz(hKey, "QuietUninstallString", quiet_cmd);
      write_reg_sz(hKey, "URLInfoAbout", "https://www.gnu.org/licenses/gpl-3.0.html");
      write_reg_dword(hKey, "NoModify", 1);
      write_reg_dword(hKey, "NoRepair", 1);
      write_reg_dword(hKey, "EstimatedSize", 1200);
      RegCloseKey(hKey);
      any_ok = true;
    }
  }
  return any_ok;
}

static void schedule_delete_on_reboot(const std::string &path) {
  typedef BOOL(WINAPI * MoveFileExAFn)(LPCSTR, LPCSTR, DWORD);
  HMODULE hK32 = GetModuleHandleA("kernel32.dll");
  if (!hK32) return;
  auto fn = reinterpret_cast<MoveFileExAFn>(GetProcAddress(hK32, "MoveFileExA"));
  if (fn) {
    fn(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
  }
}

// Built-in uninstaller invoked from Add/Remove Programs ("uninstall.exe /uninstall")
static int run_uninstaller(bool quiet) {
  std::string install_dir = get_exe_dir();
  if (!quiet) {
    std::string msg =
      "Are you sure you want to completely remove tubez and its Start Menu / Desktop shortcuts?\r\n\r\n"
      "Folder: " + install_dir;
    if (MessageBoxA(nullptr, msg.c_str(), "Uninstall tubez", MB_YESNO | MB_ICONQUESTION) != IDYES) {
      return 0;
    }
  }

  std::string desktop_dir;
  if (get_special_folder(CSIDL_DESKTOPDIRECTORY, desktop_dir)) {
    DeleteFileA((desktop_dir + "\\" + SHORTCUT_NAME).c_str());
  }

  std::string programs_dir;
  if (get_special_folder(CSIDL_PROGRAMS, programs_dir)) {
    std::string sm_folder = programs_dir + "\\" + START_MENU_DIR;
    DeleteFileA((sm_folder + "\\" + SHORTCUT_NAME).c_str());
    DeleteFileA((sm_folder + "\\" + UNINST_LNK_NAME).c_str());
    RemoveDirectoryA(sm_folder.c_str());
  }

  RegDeleteKeyA(HKEY_CURRENT_USER, UNINSTALL_REG_KEY);
  RegDeleteKeyA(HKEY_LOCAL_MACHINE, UNINSTALL_REG_KEY);

  // Remove ONLY known installed files (never recursively deletes arbitrary user directories)
  const char *known_files[] = {
    "tubez.exe",
    "mpv-win95.conf",
    "portable_config\\mpv.conf",
    "LICENSE.txt",
    "yt-dlp.exe",
    "mpv.exe",
    "d3dcompiler_43.dll",
    "deno.exe"
  };
  for (const char *rel : known_files) {
    DeleteFileA((install_dir + "\\" + rel).c_str());
  }
  RemoveDirectoryA((install_dir + "\\portable_config").c_str());

  schedule_delete_on_reboot(get_exe_path());
  schedule_delete_on_reboot(install_dir);

  if (!quiet) {
    MessageBoxA(
      nullptr,
      "tubez has been uninstalled.\r\nStart Menu shortcuts, Desktop icon, and Add/Remove Programs entries were removed.",
      "Uninstall Complete",
      MB_OK | MB_ICONINFORMATION
    );
  }
  return 0;
}

struct SetupState {
  HWND hwnd = nullptr;
  HWND hGplEdit = nullptr;
  HWND hAcceptChk = nullptr;
  HWND hDirEdit = nullptr;
  HWND hStartChk = nullptr;
  HWND hDesktopChk = nullptr;
  HWND hAddRemChk = nullptr;
  HWND hInstallBtn = nullptr;
  HWND hStatusBar = nullptr;
  HFONT hUiFont = nullptr;
  HFONT hBoldFont = nullptr;
  HFONT hMonoFont = nullptr;
  HBRUSH hNavyBrush = nullptr;
  HBRUSH hNoteBrush = nullptr;
};

static std::string get_window_text(HWND h) {
  int len = GetWindowTextLengthA(h);
  if (len <= 0) return "";
  std::string buf(static_cast<size_t>(len + 1), '\0');
  GetWindowTextA(h, &buf[0], len + 1);
  buf.resize(std::strlen(buf.c_str()));
  return buf;
}

static void browse_for_folder(SetupState *st) {
  BROWSEINFOA bi = {};
  bi.hwndOwner = st->hwnd;
  bi.lpszTitle = "Select destination folder for tubez:";
  bi.ulFlags = BIF_RETURNONLYFSDIRS;
  LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
  if (pidl) {
    char path[MAX_PATH] = {};
    if (SHGetPathFromIDListA(pidl, path) && path[0]) {
      std::string chosen = path;
      if (chosen.find("tubez") == std::string::npos) {
        if (!chosen.empty() && chosen.back() != '\\') chosen += "\\";
        chosen += "tubez";
      }
      SetWindowTextA(st->hDirEdit, chosen.c_str());
    }
    CoTaskMemFree(pidl);
  }
}

// ---------------------------------------------------------------------------
// Self-Extracting PE Overlay Payload ("YTXPACK1")
// Allows installer.exe to embed tubez.exe, mpv.exe, yt-dlp.exe,
// mpv-win95.conf, and LICENSE.txt into one standalone executable while
// writing only the tiny ~200 KB PE stub as uninstall.exe.
// ---------------------------------------------------------------------------
struct EmbeddedFile {
  std::string name;
  uint64_t offset = 0;
  uint64_t size = 0;
};

struct EmbeddedPayload {
  bool present = false;
  uint64_t payload_start = 0;
  std::vector<EmbeddedFile> files;
};

static bool is_allowed_payload_name(const std::string &name) {
  if (name.empty() || name.size() > 64) return false;
  if (name.find("..") != std::string::npos || name.find('\\') != std::string::npos ||
      name.find('/') != std::string::npos || name.find(':') != std::string::npos) {
    return false;
  }
  const char *allowed[] = {
    "tubez.exe", "mpv.exe", "yt-dlp.exe",
    "d3dcompiler_43.dll", "mpv-win95.conf", "LICENSE.txt", "deno.exe"
  };
  for (const char *ok : allowed) {
    if (name == ok) return true;
  }
  return false;
}

static bool read_exact(HANDLE h, void *buf, DWORD len) {
  BYTE *p = static_cast<BYTE *>(buf);
  DWORD remaining = len;
  while (remaining > 0) {
    DWORD got = 0;
    if (!ReadFile(h, p, remaining, &got, nullptr) || got == 0) return false;
    p += got;
    remaining -= got;
  }
  return true;
}

static bool seek_abs(HANDLE h, uint64_t pos) {
  LARGE_INTEGER li;
  li.QuadPart = static_cast<LONGLONG>(pos);
  return SetFilePointerEx(h, li, nullptr, FILE_BEGIN) != FALSE;
}

static bool read_embedded_payload(const std::string &exe_path, EmbeddedPayload &out) {
  out = EmbeddedPayload();
  HANDLE h = CreateFileA(exe_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;

  LARGE_INTEGER fsz = {};
  if (!GetFileSizeEx(h, &fsz) || fsz.QuadPart < 4096 + 24) {
    CloseHandle(h);
    return false;
  }
  uint64_t total_size = static_cast<uint64_t>(fsz.QuadPart);

  uint64_t payload_start = 0;
  uint64_t toc_offset = 0;
  char magic[8] = {};
  if (!seek_abs(h, total_size - 24) ||
      !read_exact(h, &payload_start, 8) ||
      !read_exact(h, &toc_offset, 8) ||
      !read_exact(h, magic, 8) ||
      std::memcmp(magic, "YTXPACK1", 8) != 0) {
    CloseHandle(h);
    return false;
  }

  if (payload_start < 4096 || payload_start >= toc_offset || toc_offset >= total_size - 24) {
    CloseHandle(h);
    return false;
  }

  if (!seek_abs(h, toc_offset)) {
    CloseHandle(h);
    return false;
  }

  uint32_t count = 0;
  if (!read_exact(h, &count, 4) || count == 0 || count > 32) {
    CloseHandle(h);
    return false;
  }

  for (uint32_t i = 0; i < count; ++i) {
    uint32_t nlen = 0;
    if (!read_exact(h, &nlen, 4) || nlen == 0 || nlen > 128) {
      CloseHandle(h);
      return false;
    }
    std::string name(nlen, '\0');
    uint64_t off = 0;
    uint64_t sz = 0;
    if (!read_exact(h, &name[0], nlen) || !read_exact(h, &off, 8) || !read_exact(h, &sz, 8)) {
      CloseHandle(h);
      return false;
    }
    if (!is_allowed_payload_name(name)) continue;
    if (off < payload_start || off > toc_offset || sz > toc_offset - off) continue;
    EmbeddedFile ef;
    ef.name = name;
    ef.offset = off;
    ef.size = sz;
    out.files.push_back(ef);
  }

  CloseHandle(h);
  out.payload_start = payload_start;
  out.present = !out.files.empty();
  return out.present;
}

static bool stream_copy_range(HANDLE hSrc, uint64_t src_offset, uint64_t byte_count, const std::string &dst_path) {
  if (!seek_abs(hSrc, src_offset)) return false;
  HANDLE hDst = CreateFileA(dst_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (hDst == INVALID_HANDLE_VALUE) return false;

  std::vector<BYTE> buf(65536);
  uint64_t left = byte_count;
  bool ok = true;
  while (left > 0) {
    DWORD chunk = (left > buf.size()) ? static_cast<DWORD>(buf.size()) : static_cast<DWORD>(left);
    DWORD got = 0;
    if (!ReadFile(hSrc, buf.data(), chunk, &got, nullptr) || got == 0) {
      ok = false;
      break;
    }
    DWORD written = 0;
    if (!WriteFile(hDst, buf.data(), got, &written, nullptr) || written != got) {
      ok = false;
      break;
    }
    left -= got;
  }
  CloseHandle(hDst);
  return ok;
}

static void set_setup_status(SetupState *st, const std::string &txt) {
  if (st && st->hStatusBar) {
    SetWindowTextA(st->hStatusBar, (" " + txt).c_str());
    UpdateWindow(st->hStatusBar);
  }
}

static void do_install(SetupState *st) {
  if (SendMessageA(st->hAcceptChk, BM_GETCHECK, 0, 0) != BST_CHECKED) {
    MessageBoxA(
      st->hwnd,
      "Please review and accept the GNU General Public License v3.0 (GPL-3.0) agreement before installing tubez.",
      "License Agreement Required",
      MB_OK | MB_ICONWARNING
    );
    return;
  }

  std::string dst = get_window_text(st->hDirEdit);
  while (!dst.empty() && (dst.back() == '\\' || dst.back() == '/')) dst.pop_back();
  if (!is_safe_install_dir(dst)) {
    MessageBoxA(
      st->hwnd,
      "Please enter a valid dedicated install subfolder (for example C:\\Program Files\\tubez).",
      "Invalid Folder",
      MB_OK | MB_ICONWARNING
    );
    return;
  }

  std::string exe_path = get_exe_path();
  std::string src_dir = get_exe_dir();
  EmbeddedPayload payload;
  bool has_bundle = read_embedded_payload(exe_path, payload);

  bool has_bundled_app = false;
  for (const auto &ef : payload.files) {
    if (ef.name == "tubez.exe") has_bundled_app = true;
  }

  std::string src_app = src_dir + "\\tubez.exe";
  if (!has_bundled_app && GetFileAttributesA(src_app.c_str()) == INVALID_FILE_ATTRIBUTES) {
    MessageBoxA(
      st->hwnd,
      "tubez.exe was not found embedded or next to installer.exe.\r\nRun build_vs2026.bat first to build and bundle the installer.",
      "Missing Binary",
      MB_OK | MB_ICONERROR
    );
    return;
  }

  EnableWindow(st->hInstallBtn, FALSE);
  HCURSOR prev_cur = SetCursor(LoadCursorA(nullptr, IDC_WAIT));

  create_dir_recursive(dst);
  create_dir_recursive(dst + "\\portable_config");

  bool installed_mpv = false;
  bool installed_ytdlp = false;
  bool app_ok = false;
  std::string dst_app = dst + "\\tubez.exe";

  if (has_bundle) {
    HANDLE hSelf = CreateFileA(exe_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hSelf != INVALID_HANDLE_VALUE) {
      for (const auto &ef : payload.files) {
        set_setup_status(st, "Extracting " + ef.name + "...");
        if (stream_copy_range(hSelf, ef.offset, ef.size, dst + "\\" + ef.name)) {
          if (ef.name == "tubez.exe") app_ok = true;
          if (ef.name == "mpv.exe") installed_mpv = true;
          if (ef.name == "yt-dlp.exe") installed_ytdlp = true;
        }
      }
      // Write only the tiny ~200 KB PE stub as uninstall.exe (not the 100 MB payload!)
      set_setup_status(st, "Creating uninstall.exe...");
      stream_copy_range(hSelf, 0, payload.payload_start, dst + "\\uninstall.exe");
      CloseHandle(hSelf);
    }
  }

  // Fallback / supplement from loose files beside installer.exe
  if (!app_ok) {
    set_setup_status(st, "Copying tubez.exe...");
    app_ok = (CopyFileA(src_app.c_str(), dst_app.c_str(), FALSE) != FALSE);
  }
  if (!app_ok) {
    SetCursor(prev_cur);
    EnableWindow(st->hInstallBtn, TRUE);
    std::string err = "Failed to install tubez.exe to:\r\n" + dst +
      "\r\n\r\nTry installing to a user folder or running installer.exe as Administrator.";
    MessageBoxA(st->hwnd, err.c_str(), "Install Error", MB_OK | MB_ICONERROR);
    return;
  }

  const char *extras[] = { "LICENSE.txt", "mpv-win95.conf", "yt-dlp.exe", "mpv.exe", "d3dcompiler_43.dll", "deno.exe" };
  for (const char *f : extras) {
    std::string d = dst + "\\" + f;
    if (GetFileAttributesA(d.c_str()) == INVALID_FILE_ATTRIBUTES) {
      std::string s = src_dir + "\\" + f;
      if (GetFileAttributesA(s.c_str()) != INVALID_FILE_ATTRIBUTES) {
        set_setup_status(st, std::string("Copying ") + f + "...");
        if (CopyFileA(s.c_str(), d.c_str(), FALSE)) {
          if (std::strcmp(f, "mpv.exe") == 0) installed_mpv = true;
          if (std::strcmp(f, "yt-dlp.exe") == 0) installed_ytdlp = true;
        }
      }
    }
  }

  // Always ensure the complete baked-in GNU GPL v3.0 LICENSE.txt is written to the install folder
  set_setup_status(st, "Writing GNU GPL v3.0 LICENSE.txt...");
  write_text_file(dst + "\\LICENSE.txt", build_baked_gpl3_license());

  std::string dst_conf = dst + "\\mpv-win95.conf";
  if (GetFileAttributesA(dst_conf.c_str()) != INVALID_FILE_ATTRIBUTES) {
    CopyFileA(dst_conf.c_str(), (dst + "\\portable_config\\mpv.conf").c_str(), FALSE);
  }

  std::string dst_uninst = dst + "\\uninstall.exe";
  if (GetFileAttributesA(dst_uninst.c_str()) == INVALID_FILE_ATTRIBUTES) {
    CopyFileA(exe_path.c_str(), dst_uninst.c_str(), FALSE);
  }

  set_setup_status(st, "Creating Start Menu and Desktop shortcuts...");
  CoInitialize(nullptr);
  if (SendMessageA(st->hStartChk, BM_GETCHECK, 0, 0) == BST_CHECKED) {
    std::string programs_dir;
    if (get_special_folder(CSIDL_PROGRAMS, programs_dir)) {
      std::string sm_folder = programs_dir + "\\" + START_MENU_DIR;
      create_dir_recursive(sm_folder);
      create_shortcut_lnk(
        sm_folder + "\\" + SHORTCUT_NAME,
        dst_app, "", dst,
        "tubez YouTube Player (<400 MB)",
        dst_app
      );
      create_shortcut_lnk(
        sm_folder + "\\" + UNINST_LNK_NAME,
        dst_uninst, "/uninstall", dst,
        "Uninstall tubez",
        dst_uninst
      );
    }
  }

  if (SendMessageA(st->hDesktopChk, BM_GETCHECK, 0, 0) == BST_CHECKED) {
    std::string desktop_dir;
    if (get_special_folder(CSIDL_DESKTOPDIRECTORY, desktop_dir)) {
      create_shortcut_lnk(
        desktop_dir + "\\" + SHORTCUT_NAME,
        dst_app, "", dst,
        "tubez YouTube Player (<400 MB)",
        dst_app
      );
    }
  }
  CoUninitialize();

  if (SendMessageA(st->hAddRemChk, BM_GETCHECK, 0, 0) == BST_CHECKED) {
    register_add_remove_programs(dst);
  }

  SetCursor(prev_cur);
  set_setup_status(st, "Installation complete!");
  std::string done_msg =
    "tubez has been installed to:\r\n" + dst +
    "\r\n\r\nIncluded components: tubez.exe" +
    (installed_mpv ? " + mpv.exe" : "") +
    (installed_ytdlp ? " + yt-dlp.exe" : "") +
    " + GPL v3.0 LICENSE.txt"
    "\r\nStart Menu entry, Desktop icon, and Add/Remove Programs uninstaller are ready."
    "\r\nLaunch tubez now?";
  if (MessageBoxA(st->hwnd, done_msg.c_str(), "Setup Complete", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
    ShellExecuteA(st->hwnd, "open", dst_app.c_str(), nullptr, dst.c_str(), SW_SHOWNORMAL);
  }
  DestroyWindow(st->hwnd);
}

static LRESULT CALLBACK setup_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto *st = reinterpret_cast<SetupState *>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_CREATE: {
      auto *cs = reinterpret_cast<CREATESTRUCTA *>(lp);
      st = reinterpret_cast<SetupState *>(cs->lpCreateParams);
      st->hwnd = hwnd;
      SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

      st->hUiFont = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "MS Sans Serif");
      st->hBoldFont = CreateFontA(-12, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "MS Sans Serif");
      st->hMonoFont = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        FIXED_PITCH | FF_MODERN, "Courier New");
      st->hNavyBrush = CreateSolidBrush(RGB(0, 0, 128));
      st->hNoteBrush = CreateSolidBrush(RGB(255, 255, 224));

      auto make = [&](DWORD ex, const char *cls, const char *txt, DWORD style,
                      int x, int y, int w, int h, int id, HFONT font) -> HWND {
        HWND c = CreateWindowExA(ex, cls, txt, WS_CHILD | WS_VISIBLE | style,
          x, y, w, h, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), cs->hInstance, nullptr);
        SendMessageA(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return c;
      };

      // Classic Win95 navy header banner (ID 201 painted navy in WM_CTLCOLORSTATIC)
      make(0, "STATIC", "  tubez Setup - Under 400 MB YouTube Player",
        SS_LEFT | SS_CENTERIMAGE, 8, 8, 476, 38, 201, st->hBoldFont);

      // Notice banner about Account login status (ID 204 painted Win95 tooltip yellow)
      make(WS_EX_STATICEDGE, "STATIC",
        " Notice: YouTube Account login is not working yet in this build.\r\n"
        " Public YouTube search and video playback work normally.",
        SS_LEFT, 10, 52, 474, 32, 204, st->hUiFont);

      make(0, "STATIC", "GNU General Public License v3.0 Licensing Agreement (scroll to read):",
        SS_LEFT, 10, 92, 474, 18, 202, st->hUiFont);

      std::string baked_gpl = build_baked_gpl3_license();
      st->hGplEdit = make(WS_EX_CLIENTEDGE, "EDIT", baked_gpl.c_str(),
        ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL | WS_TABSTOP,
        10, 112, 474, 128, ID_GPL_EDIT, st->hMonoFont);

      st->hAcceptChk = make(0, "BUTTON", "I have read and accept the GNU General Public License v3.0 (GPL-3.0)",
        BS_AUTOCHECKBOX | WS_TABSTOP, 10, 244, 474, 20, ID_ACCEPT_CHK, st->hUiFont);
      SendMessageA(st->hAcceptChk, BM_SETCHECK, BST_UNCHECKED, 0);

      make(0, "STATIC", "Install Folder:", SS_LEFT | SS_CENTERIMAGE, 10, 272, 82, 22, 203, st->hUiFont);
      st->hDirEdit = make(WS_EX_CLIENTEDGE, "EDIT", default_install_dir().c_str(),
        ES_AUTOHSCROLL | WS_TABSTOP, 94, 272, 308, 22, ID_DIR_EDIT, st->hUiFont);
      make(0, "BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 408, 271, 76, 24, ID_BROWSE_BTN, st->hUiFont);

      st->hStartChk = make(0, "BUTTON", "Create Start Menu entry (Programs -> tubez)",
        BS_AUTOCHECKBOX | WS_TABSTOP, 10, 304, 474, 20, ID_START_CHK, st->hUiFont);
      SendMessageA(st->hStartChk, BM_SETCHECK, BST_CHECKED, 0);

      st->hDesktopChk = make(0, "BUTTON", "Create Desktop shortcut icon (tubez.lnk)",
        BS_AUTOCHECKBOX | WS_TABSTOP, 10, 326, 474, 20, ID_DESKTOP_CHK, st->hUiFont);
      SendMessageA(st->hDesktopChk, BM_SETCHECK, BST_CHECKED, 0);

      st->hAddRemChk = make(0, "BUTTON", "Register in Add/Remove Programs (with built-in uninstall.exe)",
        BS_AUTOCHECKBOX | WS_TABSTOP, 10, 348, 474, 20, ID_ADDREM_CHK, st->hUiFont);
      SendMessageA(st->hAddRemChk, BM_SETCHECK, BST_CHECKED, 0);

      st->hInstallBtn = make(0, "BUTTON", "Install >", BS_DEFPUSHBUTTON | WS_TABSTOP,
        312, 380, 84, 26, ID_INSTALL_BTN, st->hBoldFont);
      EnableWindow(st->hInstallBtn, FALSE);
      make(0, "BUTTON", "Cancel", BS_PUSHBUTTON | WS_TABSTOP,
        402, 380, 82, 26, ID_CANCEL_BTN, st->hUiFont);

      EmbeddedPayload preview_payload;
      std::string init_status = " Accept the GNU GPL v3.0 License Agreement above to install tubez.";
      if (read_embedded_payload(get_exe_path(), preview_payload)) {
        init_status = " Accept GPL v3.0 above to install (" + std::to_string(preview_payload.files.size()) + " bundled files ready).";
      }
      st->hStatusBar = make(WS_EX_STATICEDGE, "STATIC", init_status.c_str(),
        SS_LEFT | SS_CENTERIMAGE, 8, 416, 476, 22, ID_STATUS_BAR, st->hUiFont);

      apply_win95_chrome(hwnd);
      return 0;
    }
    case WM_CTLCOLORSTATIC: {
      HDC hdc = reinterpret_cast<HDC>(wp);
      HWND ctrl = reinterpret_cast<HWND>(lp);
      if (st && GetDlgCtrlID(ctrl) == 201) {
        SetTextColor(hdc, RGB(255, 255, 255));
        SetBkColor(hdc, RGB(0, 0, 128));
        return reinterpret_cast<LRESULT>(st->hNavyBrush);
      }
      if (st && GetDlgCtrlID(ctrl) == 204) {
        SetTextColor(hdc, RGB(0, 0, 0));
        SetBkColor(hdc, RGB(255, 255, 224));
        return reinterpret_cast<LRESULT>(st->hNoteBrush);
      }
      if (st && GetDlgCtrlID(ctrl) == ID_GPL_EDIT) {
        SetTextColor(hdc, RGB(0, 0, 0));
        SetBkColor(hdc, RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
      }
      break;
    }
    case WM_COMMAND: {
      if (!st) break;
      int id = LOWORD(wp);
      if (id == ID_ACCEPT_CHK) {
        bool checked = (SendMessageA(st->hAcceptChk, BM_GETCHECK, 0, 0) == BST_CHECKED);
        EnableWindow(st->hInstallBtn, checked ? TRUE : FALSE);
      } else if (id == ID_BROWSE_BTN) {
        browse_for_folder(st);
      } else if (id == ID_INSTALL_BTN) {
        do_install(st);
      } else if (id == ID_CANCEL_BTN) {
        DestroyWindow(hwnd);
      }
      return 0;
    }
    case WM_DESTROY:
      if (st) {
        if (st->hUiFont) DeleteObject(st->hUiFont);
        if (st->hBoldFont) DeleteObject(st->hBoldFont);
        if (st->hMonoFont) DeleteObject(st->hMonoFont);
        if (st->hNavyBrush) DeleteObject(st->hNavyBrush);
        if (st->hNoteBrush) DeleteObject(st->hNoteBrush);
      }
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
  std::string cmd = lpCmdLine ? lpCmdLine : "";
  if (cmd.find("/uninstall") != std::string::npos || cmd.find("--uninstall") != std::string::npos) {
    bool quiet = (cmd.find("/quiet") != std::string::npos || cmd.find("/S") != std::string::npos);
    return run_uninstaller(quiet);
  }

  InitCommonControls();

  WNDCLASSEXA wc = {};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = setup_wnd_proc;
  wc.hInstance = hInst;
  wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(1));
  wc.hIconSm = LoadIconA(hInst, MAKEINTRESOURCEA(1));
  wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1);
  wc.lpszClassName = "TubezWin95Setup";
  RegisterClassExA(&wc);

  RECT rc = { 0, 0, 492, 446 };
  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  AdjustWindowRect(&rc, style, FALSE);
  int winW = rc.right - rc.left;
  int winH = rc.bottom - rc.top;
  int posX = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
  int posY = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

  SetupState state;
  HWND hwnd = CreateWindowExA(
    0, wc.lpszClassName, "tubez Setup (Windows 95-11)",
    style, posX, posY, winW, winH,
    nullptr, nullptr, hInst, &state
  );
  if (!hwnd) return 1;

  ShowWindow(hwnd, nCmdShow);
  UpdateWindow(hwnd);

  MSG m;
  while (GetMessageA(&m, nullptr, 0, 0) > 0) {
    if (!IsDialogMessageA(hwnd, &m)) {
      TranslateMessage(&m);
      DispatchMessageA(&m);
    }
  }
  return static_cast<int>(m.wParam);
}
