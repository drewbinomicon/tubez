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
// main_win.cpp - Pure Win32 Classic YouTube Client for Windows 95 through Windows 11
// Zero third-party libraries (no FLTK, no Qt, no Electron, no WebView2, no .NET).
// Compiles cleanly in ~1 second with Visual Studio Community 2026 (cl.exe) or MinGW-w64 (g++).
// Target: <400 MB total active RAM (GUI ~2.5 MB + mpv ~55-90 MB + yt-dlp pipe)
// Classic Win95 chrome enforced via omitted ComCtl32 v6 manifest + dynamic uxtheme/dwmapi disable.

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <wininet.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "win95_icons.h"

struct VideoItem {
  std::string id;
  std::string duration;
  std::string channel;
  std::string title;
};

static constexpr UINT WM_APP_SEARCH_DONE = WM_APP + 1;

enum ControlId {
  ID_SEARCH_EDIT   = 101,
  ID_SEARCH_BTN    = 102,
  ID_PURCHASED_BTN = 103,
  ID_ACCOUNT_BTN   = 104,
  ID_LISTVIEW      = 105,
  ID_LOG_EDIT      = 106,
  ID_QUALITY_COMBO = 107,
  ID_PLAY_BTN      = 108,
  ID_PAUSE_BTN     = 115,
  ID_REW_BTN       = 116,
  ID_FWD_BTN       = 117,
  ID_AUDIO_BTN     = 109,
  ID_STOP_BTN      = 110,
  ID_FULL_BTN      = 118,
  ID_MORE_BTN      = 111,
  // [GPU OPTION DISABLED] ID_GPU_BTN = 120,
  ID_DEBUG_BTN     = 112,
  ID_STATUS_LEFT   = 113,
  ID_STATUS_RAM    = 114,
  ID_VIDEO_HOST    = 119,

  IDM_FILE_SEARCH  = 201,
  IDM_FILE_NEXT10  = 214,
  IDM_FILE_EXIT    = 202,
  IDM_ACCT_SIGNIN  = 203,
  IDM_PURCH_LOAD   = 204,
  IDM_PURCH_WL     = 209,
  IDM_PURCH_LIKED  = 210,
  IDM_MEDIA_PLAY   = 205,
  IDM_MEDIA_PAUSE  = 211,
  IDM_MEDIA_REW    = 212,
  IDM_MEDIA_FWD    = 213,
  IDM_MEDIA_FULL   = 215,
  IDM_MEDIA_EMBED  = 216,
  IDM_MEDIA_RESULTS = 217,
  // [GPU OPTION DISABLED] IDM_MEDIA_GPU = 218,
  IDM_MEDIA_AUDIO  = 206,
  IDM_MEDIA_STOP   = 207,
  IDM_HELP_ABOUT   = 208,

  TIMER_POLL_PIPES = 301,
  TIMER_RAM_TICK   = 302,
};

typedef HRESULT(WINAPI * SetWindowThemeFn)(HWND, LPCWSTR, LPCWSTR);

static BOOL CALLBACK disable_child_theme_proc(HWND child, LPARAM lp) {
  auto fn = reinterpret_cast<SetWindowThemeFn>(lp);
  if (fn) fn(child, L"", L"");
  return TRUE;
}

// Dynamically disable Windows XP-11 visual styles & DWM bloat while staying 100% Win95-safe
static void apply_authentic_win95_chrome(HWND hwnd) {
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
    auto fn = reinterpret_cast<DwmSetWindowAttributeFn>(
      GetProcAddress(hDwm, "DwmSetWindowAttribute")
    );
    if (fn) {
      DWORD policy = 1; // DWMNCRP_DISABLED
      fn(hwnd, 2 /* DWMWA_NCRENDERING_POLICY */, &policy, sizeof(policy));
    }
    FreeLibrary(hDwm);
  }
}

// Query total working-set RAM in MB across fltk-ytx and all child/descendant helper processes
// (mpv.exe, yt-dlp.exe, deno.exe, etc.), dynamically loaded for Windows 95-11 compatibility.
struct RamSnapshot {
  double total_mb = 2.6;
  int proc_count = 1;
};

static RamSnapshot query_total_ram_mb(DWORD extra_pid1, DWORD extra_pid2, DWORD extra_pid3) {
  struct CompatPmc {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
  };
  typedef BOOL(WINAPI * GetProcessMemoryInfoFn)(HANDLE, void *, DWORD);
  HMODULE hMod = LoadLibraryA("psapi.dll");
  if (!hMod) hMod = GetModuleHandleA("kernel32.dll");
  RamSnapshot snap;
  if (!hMod) return snap;
  auto fn = reinterpret_cast<GetProcessMemoryInfoFn>(
    GetProcAddress(hMod, "GetProcessMemoryInfo")
  );
  if (!fn) fn = reinterpret_cast<GetProcessMemoryInfoFn>(
    GetProcAddress(hMod, "K32GetProcessMemoryInfo")
  );
  if (fn) {
    DWORD self_pid = GetCurrentProcessId();
    std::unordered_set<DWORD> tree;
    tree.insert(self_pid);
    if (extra_pid1 != 0) tree.insert(extra_pid1);
    if (extra_pid2 != 0) tree.insert(extra_pid2);
    if (extra_pid3 != 0) tree.insert(extra_pid3);

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap != INVALID_HANDLE_VALUE) {
      std::vector<std::pair<DWORD, DWORD>> procs;
      PROCESSENTRY32 pe = {};
      pe.dwSize = sizeof(pe);
      if (Process32First(hSnap, &pe)) {
        do {
          procs.push_back(std::make_pair(pe.th32ProcessID, pe.th32ParentProcessID));
        } while (Process32Next(hSnap, &pe));
      }
      CloseHandle(hSnap);

      bool changed = true;
      while (changed) {
        changed = false;
        for (const auto &pp : procs) {
          if (pp.first != 0 && tree.count(pp.second) && tree.insert(pp.first).second) {
            changed = true;
          }
        }
      }
    }

    double sum_bytes = 0.0;
    int counted = 0;
    for (DWORD pid : tree) {
      CompatPmc pmc = {};
      pmc.cb = sizeof(pmc);
      if (pid == self_pid) {
        if (fn(GetCurrentProcess(), &pmc, sizeof(pmc))) {
          sum_bytes += static_cast<double>(pmc.WorkingSetSize);
          ++counted;
        }
      } else {
        HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (!hProc) {
          hProc = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, FALSE, pid);
        }
        if (hProc) {
          if (fn(hProc, &pmc, sizeof(pmc))) {
            sum_bytes += static_cast<double>(pmc.WorkingSetSize);
            ++counted;
          }
          CloseHandle(hProc);
        }
      }
    }
    if (counted > 0) {
      snap.total_mb = sum_bytes / (1024.0 * 1024.0);
      snap.proc_count = counted;
    }
  }
  if (hMod && hMod != GetModuleHandleA("kernel32.dll")) FreeLibrary(hMod);
  return snap;
}

// Safe Win32 CreateProcessA argument quoting (no cmd.exe shell invocation)
static std::string quote_win_arg(const std::string &arg) {
  if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
    return arg;
  }
  std::string out = "\"";
  for (size_t i = 0; i < arg.size(); ++i) {
    size_t backslashes = 0;
    while (i < arg.size() && arg[i] == '\\') {
      ++backslashes;
      ++i;
    }
    if (i == arg.size()) {
      out.append(backslashes * 2, '\\');
      break;
    } else if (arg[i] == '"') {
      out.append(backslashes * 2 + 1, '\\');
      out.push_back('"');
    } else {
      out.append(backslashes, '\\');
      out.push_back(arg[i]);
    }
  }
  out.push_back('"');
  return out;
}

static std::string join_win_cmdline(const std::vector<std::string> &args) {
  std::string cmd;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) cmd.push_back(' ');
    cmd += quote_win_arg(args[i]);
  }
  return cmd;
}

static bool is_valid_yt_id(const std::string &s) {
  if (s.size() < 8 || s.size() > 16) return false;
  for (char ch : s) {
    if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
      return false;
    }
  }
  return true;
}

static bool parse_tsv_line(const std::string &line, VideoItem &out) {
  if (line.empty()) return false;
  std::vector<std::string> cols;
  if (line.find("|||") != std::string::npos) {
    size_t start = 0;
    while (true) {
      size_t p = line.find("|||", start);
      if (p == std::string::npos) {
        cols.push_back(line.substr(start));
        break;
      }
      cols.push_back(line.substr(start, p - start));
      start = p + 3;
    }
  } else {
    std::stringstream ss(line);
    std::string part;
    while (std::getline(ss, part, '\t')) cols.push_back(part);
  }
  if (cols.size() < 4 || !is_valid_yt_id(cols[0])) return false;
  out.id = cols[0];
  out.duration = (cols[1].empty() || cols[1] == "NA") ? "LIVE" : cols[1];
  out.channel = (cols[2].empty() || cols[2] == "NA") ? "YouTube" : cols[2];
  out.title = cols[3];
  return !out.title.empty();
}

static std::string get_exe_dir() {
  char path[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, path, MAX_PATH);
  std::string s(path);
  size_t pos = s.find_last_of("\\/");
  return (pos == std::string::npos) ? "." : s.substr(0, pos);
}

static std::string resolve_tool_exe(const char *name) {
  std::string local = get_exe_dir() + "\\" + name;
  if (GetFileAttributesA(local.c_str()) != INVALID_FILE_ATTRIBUTES) {
    return local;
  }
  return name;
}

static bool has_tool_exe(const char *name) {
  std::string local = get_exe_dir() + "\\" + name;
  if (GetFileAttributesA(local.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
  char found[MAX_PATH] = {};
  return SearchPathA(nullptr, name, nullptr, MAX_PATH, found, nullptr) > 0;
}

static std::string get_config_dir() {
  const char *appdata = std::getenv("APPDATA");
  std::string dir = (appdata && *appdata) ? (std::string(appdata) + "\\tubez") : (get_exe_dir() + "\\tubez-data");
  CreateDirectoryA(dir.c_str(), nullptr);
  return dir;
}

static std::string get_window_text(HWND h) {
  int len = GetWindowTextLengthA(h);
  if (len <= 0) return "";
  std::string buf(static_cast<size_t>(len + 1), '\0');
  GetWindowTextA(h, &buf[0], len + 1);
  buf.resize(std::strlen(buf.c_str()));
  return buf;
}

static bool dir_exists(const std::string &path) {
  DWORD attr = GetFileAttributesA(path.c_str());
  return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

static bool file_exists(const std::string &path) {
  DWORD attr = GetFileAttributesA(path.c_str());
  return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

static std::string query_reg_path_value(HKEY root, const char *subkey) {
  const REGSAM flags[2] = { KEY_READ, KEY_READ | 0x0100 /* KEY_WOW64_64KEY */ };
  for (int i = 0; i < 2; ++i) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExA(root, subkey, 0, flags[i], &hKey) == ERROR_SUCCESS) {
      char buf[MAX_PATH * 2] = {};
      DWORD sz = sizeof(buf) - 1;
      DWORD type = 0;
      std::string res;
      if (RegQueryValueExA(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS &&
          (type == REG_SZ || type == REG_EXPAND_SZ)) {
        if (type == REG_EXPAND_SZ) {
          char exp[MAX_PATH * 2] = {};
          if (ExpandEnvironmentStringsA(buf, exp, sizeof(exp)) > 0) res = exp;
          else res = buf;
        } else {
          res = buf;
        }
        if (res.size() >= 2 && res.front() == '"' && res.back() == '"') {
          res = res.substr(1, res.size() - 2);
        }
      }
      RegCloseKey(hKey);
      if (!res.empty() && file_exists(res)) return res;
    }
  }
  return "";
}

static std::string find_browser_exe(int browser_idx) {
  static const char *exe_names[4] = { "firefox.exe", "chrome.exe", "msedge.exe", "brave.exe" };
  static const char *rel_paths[4] = {
    "Mozilla Firefox\\firefox.exe",
    "Google\\Chrome\\Application\\chrome.exe",
    "Microsoft\\Edge\\Application\\msedge.exe",
    "BraveSoftware\\Brave-Browser\\Application\\brave.exe"
  };
  if (browser_idx < 0 || browser_idx >= 4) return "";

  // Check official vendor installation directories FIRST so Chromium/PATH never hijacks Chrome, Edge, or Firefox
  const char *env_roots[4] = {
    std::getenv("ProgramW6432"),
    std::getenv("ProgramFiles"),
    std::getenv("ProgramFiles(x86)"),
    std::getenv("LOCALAPPDATA")
  };
  for (const char *root : env_roots) {
    if (!root || !*root) continue;
    std::string cand = std::string(root) + "\\" + rel_paths[browser_idx];
    if (file_exists(cand)) return cand;
  }
  // Check Microsoft Store MSIX alias for Firefox
  if (browser_idx == 0) {
    const char *localapp = std::getenv("LOCALAPPDATA");
    if (localapp && *localapp) {
      std::string store_ff = std::string(localapp) + "\\Microsoft\\WindowsApps\\firefox.exe";
      if (file_exists(store_ff)) return store_ff;
    }
  }

  std::string subkey = std::string("SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + exe_names[browser_idx];
  std::string reg = query_reg_path_value(HKEY_LOCAL_MACHINE, subkey.c_str());
  if (!reg.empty()) return reg;
  reg = query_reg_path_value(HKEY_CURRENT_USER, subkey.c_str());
  if (!reg.empty()) return reg;

  char found[MAX_PATH] = {};
  if (SearchPathA(nullptr, exe_names[browser_idx], nullptr, MAX_PATH, found, nullptr) > 0) {
    return found;
  }
  return "";
}

static bool is_browser_installed(int browser_idx) {
  if (!find_browser_exe(browser_idx).empty()) return true;
  const char *appdata = std::getenv("APPDATA");
  const char *localapp = std::getenv("LOCALAPPDATA");
  if (browser_idx == 0 && appdata) return dir_exists(std::string(appdata) + "\\Mozilla\\Firefox\\Profiles");
  if (browser_idx == 1 && localapp) return dir_exists(std::string(localapp) + "\\Google\\Chrome\\User Data");
  if (browser_idx == 2 && localapp) return dir_exists(std::string(localapp) + "\\Microsoft\\Edge\\User Data");
  if (browser_idx == 3 && localapp) return dir_exists(std::string(localapp) + "\\BraveSoftware\\Brave-Browser\\User Data");
  return false;
}

static const char *browser_cli_name(int browser_idx) {
  static const char *names[] = { "firefox", "chrome", "edge", "brave" };
  if (browser_idx >= 0 && browser_idx < 4) return names[browser_idx];
  return "firefox";
}

static const char *browser_display_name(int browser_idx) {
  static const char *names[] = { "Firefox", "Google Chrome", "Microsoft Edge", "Brave" };
  if (browser_idx >= 0 && browser_idx < 4) return names[browser_idx];
  return "Firefox";
}

// ---------------------------------------------------------------------------
// Direct WinINet HTTPS YouTube Query & Netscape cookies.txt Support
// Zero external dependencies required for live YouTube search & login check!
// ---------------------------------------------------------------------------
static std::string url_encode(const std::string &src) {
  static const char hex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(src.size() * 2);
  for (unsigned char c : src) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~') {
      out.push_back(static_cast<char>(c));
    } else if (c == ' ') {
      out.push_back('+');
    } else {
      out.push_back('%');
      out.push_back(hex[(c >> 4) & 0x0F]);
      out.push_back(hex[c & 0x0F]);
    }
  }
  return out;
}

static bool http_get_youtube(const std::string &url, const std::string &extra_headers,
                             std::string &body_out, std::string &err_out) {
  HINTERNET hInt = InternetOpenA(
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
    INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0
  );
  if (!hInt) {
    err_out = "WinINet InternetOpenA failed (error " + std::to_string(GetLastError()) + ")";
    return false;
  }
  DWORD timeout_ms = 15000;
  InternetSetOptionA(hInt, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout_ms, sizeof(timeout_ms));
  InternetSetOptionA(hInt, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout_ms, sizeof(timeout_ms));

  std::string headers = "Accept-Language: en-US,en;q=0.9\r\n";
  if (!extra_headers.empty()) headers += extra_headers;

  DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                INTERNET_FLAG_SECURE | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI;
  HINTERNET hUrl = InternetOpenUrlA(
    hInt, url.c_str(), headers.c_str(), static_cast<DWORD>(headers.size()), flags, 0
  );
  if (!hUrl) {
    err_out = "Failed to connect to YouTube (WinINet error " + std::to_string(GetLastError()) + ")";
    InternetCloseHandle(hInt);
    return false;
  }

  body_out.clear();
  body_out.reserve(512 * 1024);
  char buf[16384];
  DWORD bytes_read = 0;
  while (InternetReadFile(hUrl, buf, sizeof(buf), &bytes_read) && bytes_read > 0) {
    body_out.append(buf, bytes_read);
    if (body_out.size() > 4 * 1024 * 1024) break;
  }
  InternetCloseHandle(hUrl);
  InternetCloseHandle(hInt);
  if (body_out.empty()) {
    err_out = "YouTube returned an empty response.";
    return false;
  }
  return true;
}

static std::string extract_json_string(const std::string &src, size_t start_pos, size_t max_end) {
  std::string out;
  size_t limit = (max_end < src.size()) ? max_end : src.size();
  for (size_t i = start_pos; i < limit; ++i) {
    char c = src[i];
    if (c == '"') break;
    if (c == '\\' && i + 1 < limit) {
      char n = src[++i];
      if (n == '"' || n == '\\' || n == '/') out.push_back(n);
      else if (n == 'n' || n == 'r' || n == 't') out.push_back(' ');
      else if (n == 'u' && i + 4 < limit) {
        char hex4[5] = { src[i + 1], src[i + 2], src[i + 3], src[i + 4], '\0' };
        unsigned long cp = std::strtoul(hex4, nullptr, 16);
        i += 4;
        if (cp >= 0x20 && cp <= 0x7E) out.push_back(static_cast<char>(cp));
        else if (cp == 0x2018 || cp == 0x2019) out.push_back('\'');
        else if (cp == 0x201C || cp == 0x201D) out.push_back('"');
        else if (cp == 0x2013 || cp == 0x2014) out.push_back('-');
      }
    } else if (static_cast<unsigned char>(c) >= 0x20 && static_cast<unsigned char>(c) <= 0x7E) {
      out.push_back(c);
    }
  }
  return out;
}

static std::string find_field_text(const std::string &html, size_t seg_start, size_t seg_end, const char *key_prefix) {
  size_t p = html.find(key_prefix, seg_start);
  if (p == std::string::npos || p >= seg_end) return "";
  p += std::strlen(key_prefix);
  return extract_json_string(html, p, seg_end);
}

static void parse_youtube_html_videos(const std::string &html, std::vector<VideoItem> &out) {
  std::unordered_set<std::string> seen;
  const char *markers[] = {
    "\"videoRenderer\":{\"videoId\":\"",
    "\"gridVideoRenderer\":{\"videoId\":\"",
    "\"playlistVideoRenderer\":{\"videoId\":\""
  };
  for (const char *marker : markers) {
    size_t mlen = std::strlen(marker);
    size_t pos = 0;
    while ((pos = html.find(marker, pos)) != std::string::npos) {
      size_t id_start = pos + mlen;
      std::string vid = extract_json_string(html, id_start, id_start + 24);
      size_t seg_end = html.find(marker, id_start);
      if (seg_end == std::string::npos || seg_end > id_start + 12000) {
        seg_end = (id_start + 12000 < html.size()) ? (id_start + 12000) : html.size();
      }
      pos = id_start + vid.size();
      if (!is_valid_yt_id(vid) || !seen.insert(vid).second) continue;

      std::string title = find_field_text(html, id_start, seg_end, "\"title\":{\"runs\":[{\"text\":\"");
      if (title.empty()) title = find_field_text(html, id_start, seg_end, "\"title\":{\"simpleText\":\"");
      if (title.empty()) continue;

      std::string channel = find_field_text(html, id_start, seg_end, "\"ownerText\":{\"runs\":[{\"text\":\"");
      if (channel.empty()) channel = find_field_text(html, id_start, seg_end, "\"shortBylineText\":{\"runs\":[{\"text\":\"");
      if (channel.empty()) channel = find_field_text(html, id_start, seg_end, "\"longBylineText\":{\"runs\":[{\"text\":\"");
      if (channel.empty()) channel = "YouTube";

      std::string duration = "LIVE";
      size_t lpos = html.find("\"lengthText\":{", id_start);
      if (lpos != std::string::npos && lpos < seg_end) {
        size_t llimit = (lpos + 450 < seg_end) ? (lpos + 450) : seg_end;
        std::string d = find_field_text(html, lpos, llimit, "\"simpleText\":\"");
        if (!d.empty()) duration = d;
      }

      VideoItem item;
      item.id = vid;
      item.duration = duration;
      item.channel = channel;
      item.title = title;
      out.push_back(item);
      if (out.size() >= 60) return;
    }
  }
}

static bool build_youtube_cookie_header_from_file(const std::string &path, std::string &cookie_hdr, bool &has_auth_tokens) {
  has_auth_tokens = false;
  cookie_hdr.clear();
  std::ifstream in(path);
  if (!in) return false;
  std::string line;
  std::string pairs;
  std::unordered_set<std::string> seen_names;
  int count = 0;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    if (line[0] == '#' && line.rfind("#HttpOnly_", 0) != 0) continue;
    if (line.rfind("#HttpOnly_", 0) == 0) line.erase(0, 10);

    std::vector<std::string> f;
    std::stringstream ss(line);
    std::string part;
    while (std::getline(ss, part, '\t')) f.push_back(part);
    if (f.size() < 7) continue;

    const std::string &dom = f[0];
    const std::string &name = f[5];
    const std::string &val = f[6];
    if (dom.find("youtube.com") == std::string::npos) continue;
    if (name.empty() || !seen_names.insert(name).second) continue;

    if (name == "SID" || name == "SAPISID" || name == "__Secure-3PSID" || name == "LOGIN_INFO") {
      has_auth_tokens = true;
    }
    if (!pairs.empty()) pairs += "; ";
    pairs += name + "=" + val;
    if (++count >= 120) break;
  }
  if (pairs.empty()) return false;
  cookie_hdr = "Cookie: " + pairs + "\r\n";
  return true;
}

static bool run_process_capture_sync(const std::vector<std::string> &args, std::string &output,
                                     DWORD &exit_code, DWORD timeout_ms) {
  output.clear();
  exit_code = 1;
  SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
  HANDLE rpipe = nullptr, wpipe = nullptr;
  if (!CreatePipe(&rpipe, &wpipe, &sa, 0)) return false;
  SetHandleInformation(rpipe, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOA si = {};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = wpipe;
  si.hStdError = wpipe;

  PROCESS_INFORMATION pi = {};
  std::string cmd = join_win_cmdline(args);
  std::vector<char> buf(cmd.begin(), cmd.end());
  buf.push_back('\0');

  BOOL ok = CreateProcessA(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(wpipe);
  if (!ok) {
    CloseHandle(rpipe);
    return false;
  }

  DWORD start_tick = GetTickCount();
  char chunk[1024];
  while (true) {
    DWORD avail = 0;
    while (PeekNamedPipe(rpipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
      DWORD got = 0;
      if (ReadFile(rpipe, chunk, sizeof(chunk), &got, nullptr) && got > 0) {
        output.append(chunk, got);
      } else break;
    }
    if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
      while (PeekNamedPipe(rpipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        DWORD got = 0;
        if (ReadFile(rpipe, chunk, sizeof(chunk), &got, nullptr) && got > 0) {
          output.append(chunk, got);
        } else break;
      }
      break;
    }
    if (GetTickCount() - start_tick > timeout_ms) {
      TerminateProcess(pi.hProcess, 1);
      output += "\n[timeout] Command timed out.";
      break;
    }
  }
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);
  CloseHandle(rpipe);
  return true;
}

static bool export_cdp_cookies_ps1(int port, const std::string &out_file, std::string &err_out) {
  std::string ps_path = get_config_dir() + "\\cdp_export.ps1";
  {
    std::ofstream ps(ps_path, std::ios::binary | std::ios::trunc);
    if (!ps) {
      err_out = "Could not write helper script to " + ps_path;
      return false;
    }
    ps <<
      "param([int]$Port = 19229, [string]$OutFile = \"\")\r\n"
      "$ErrorActionPreference = \"Stop\"\r\n"
      "try {\r\n"
      "  $targets = Invoke-RestMethod -Uri (\"http://127.0.0.1:\" + $Port + \"/json\") -TimeoutSec 5\r\n"
      "} catch {\r\n"
      "  Write-Output \"ERR:CDP_UNREACHABLE\"\r\n"
      "  exit 2\r\n"
      "}\r\n"
      "$wsUrl = $null\r\n"
      "foreach ($t in $targets) {\r\n"
      "  if ($t.webSocketDebuggerUrl -and ($t.type -eq \"page\")) { $wsUrl = $t.webSocketDebuggerUrl; break }\r\n"
      "}\r\n"
      "if (-not $wsUrl) {\r\n"
      "  foreach ($t in $targets) { if ($t.webSocketDebuggerUrl) { $wsUrl = $t.webSocketDebuggerUrl; break } }\r\n"
      "}\r\n"
      "if (-not $wsUrl) { Write-Output \"ERR:NO_WS_TARGET\"; exit 3 }\r\n"
      "$ws = New-Object System.Net.WebSockets.ClientWebSocket\r\n"
      "$ct = [System.Threading.CancellationToken]::None\r\n"
      "$ws.ConnectAsync([Uri]$wsUrl, $ct).GetAwaiter().GetResult() | Out-Null\r\n"
      "function Invoke-Cdp($id, $method) {\r\n"
      "  $msg = '{\"id\":' + $id + ',\"method\":\"' + $method + '\"}'\r\n"
      "  $bytes = [System.Text.Encoding]::UTF8.GetBytes($msg)\r\n"
      "  $seg = New-Object 'System.ArraySegment[byte]' -ArgumentList @(,$bytes)\r\n"
      "  $ws.SendAsync($seg, [System.Net.WebSockets.WebSocketMessageType]::Text, $true, $ct).GetAwaiter().GetResult() | Out-Null\r\n"
      "  $buf = New-Object byte[] 65536\r\n"
      "  $recvSeg = New-Object 'System.ArraySegment[byte]' -ArgumentList @(,$buf)\r\n"
      "  while ($true) {\r\n"
      "    $ms = New-Object System.IO.MemoryStream\r\n"
      "    do {\r\n"
      "      $res = $ws.ReceiveAsync($recvSeg, $ct).GetAwaiter().GetResult()\r\n"
      "      if ($res.Count -gt 0) { $ms.Write($buf, 0, $res.Count) }\r\n"
      "    } while (-not $res.EndOfMessage)\r\n"
      "    $txt = [System.Text.Encoding]::UTF8.GetString($ms.ToArray())\r\n"
      "    $ms.Dispose()\r\n"
      "    $obj = $txt | ConvertFrom-Json\r\n"
      "    if ($obj.id -eq $id) { return $obj }\r\n"
      "  }\r\n"
      "}\r\n"
      "$resp = Invoke-Cdp 1 \"Storage.getCookies\"\r\n"
      "$cookies = $null\r\n"
      "if ($resp.result -and $resp.result.cookies) { $cookies = $resp.result.cookies }\r\n"
      "if (-not $cookies) {\r\n"
      "  $resp = Invoke-Cdp 2 \"Network.getAllCookies\"\r\n"
      "  if ($resp.result -and $resp.result.cookies) { $cookies = $resp.result.cookies }\r\n"
      "}\r\n"
      "try { $ws.CloseAsync([System.Net.WebSockets.WebSocketCloseStatus]::NormalClosure, \"\", $ct).GetAwaiter().GetResult() | Out-Null } catch {}\r\n"
      "if (-not $cookies) { Write-Output \"ERR:NO_COOKIES\"; exit 4 }\r\n"
      "$tab = [char]9\r\n"
      "$lines = New-Object 'System.Collections.Generic.List[string]'\r\n"
      "$lines.Add(\"# Netscape HTTP Cookie File\")\r\n"
      "$ytCount = 0\r\n"
      "$hasAuth = 0\r\n"
      "foreach ($c in $cookies) {\r\n"
      "  $dom = [string]$c.domain\r\n"
      "  if (($dom -notlike \"*youtube.com*\") -and ($dom -notlike \"*google.com*\") -and ($dom -notlike \"*youtu.be*\")) { continue }\r\n"
      "  $incSub = \"FALSE\"\r\n"
      "  if ($dom.StartsWith(\".\")) { $incSub = \"TRUE\" }\r\n"
      "  $path = [string]$c.path\r\n"
      "  if (-not $path) { $path = \"/\" }\r\n"
      "  $sec = \"FALSE\"\r\n"
      "  if ($c.secure) { $sec = \"TRUE\" }\r\n"
      "  $exp = 0\r\n"
      "  if ($c.expires -and ([double]$c.expires -gt 0)) { $exp = [int64][math]::Floor([double]$c.expires) }\r\n"
      "  $name = [string]$c.name\r\n"
      "  $val = [string]$c.value\r\n"
      "  if ($name -eq \"SID\" -or $name -eq \"SAPISID\" -or $name -eq \"__Secure-3PSID\" -or $name -eq \"LOGIN_INFO\") { $hasAuth = 1 }\r\n"
      "  $lines.Add($dom + $tab + $incSub + $tab + $path + $tab + $sec + $tab + $exp + $tab + $name + $tab + $val)\r\n"
      "  $ytCount++\r\n"
      "}\r\n"
      "$utf8NoBom = New-Object System.Text.UTF8Encoding($false)\r\n"
      "[System.IO.File]::WriteAllLines($OutFile, $lines.ToArray(), $utf8NoBom)\r\n"
      "Write-Output (\"OK:\" + $ytCount + \":\" + $hasAuth)\r\n"
      "exit 0\r\n";
  }

  std::vector<std::string> args = {
    "powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass",
    "-File", ps_path,
    "-Port", std::to_string(port),
    "-OutFile", out_file
  };
  std::string out;
  DWORD ec = 1;
  if (!run_process_capture_sync(args, out, ec, 20000)) {
    err_out = "Could not launch powershell.exe to capture cookies.";
    return false;
  }
  if (ec != 0 || out.find("OK:") == std::string::npos) {
    if (out.find("ERR:CDP_UNREACHABLE") != std::string::npos) {
      err_out = "Sign-in browser window was closed. Click Step 1 again, sign in, and keep it open when clicking Step 2.";
    } else {
      std::string trimmed = out;
      while (!trimmed.empty() && (trimmed.back() == '\r' || trimmed.back() == '\n' || trimmed.back() == ' ')) {
        trimmed.pop_back();
      }
      if (trimmed.size() > 140) trimmed = trimmed.substr(0, 140);
      err_out = trimmed.empty() ? "Could not capture cookies from the sign-in window." : trimmed;
    }
    return false;
  }
  return true;
}

static bool verify_youtube_login(int auth_mode, int browser_idx, const std::string &cookies_path, std::string &report) {
  if (auth_mode == 0) {
    report = "Signed Out mode selected. Public YouTube search works without signing in.";
    return true;
  }
  if (auth_mode == 2) {
    if (GetFileAttributesA(cookies_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
      report = "cookies.txt not found. Click Step 1 to sign in with Chrome/Edge, or click Browse... to select cookies.txt.";
      return false;
    }
    std::string cookie_hdr;
    bool has_auth = false;
    if (!build_youtube_cookie_header_from_file(cookies_path, cookie_hdr, has_auth)) {
      report = "No YouTube cookies found inside that file (expected Netscape cookies.txt format).";
      return false;
    }
    std::string html, err;
    if (!http_get_youtube("https://www.youtube.com/", cookie_hdr, html, err)) {
      report = err;
      return false;
    }
    if (html.find("\"LOGGED_IN\":true") != std::string::npos || html.find("LOGGED_IN\":true") != std::string::npos) {
      report = "Connected to YouTube! Session verified via cookies.txt (Purchased & Library active).";
      return true;
    }
    report = has_auth
      ? "Connected to YouTube, but cookies appear expired. Click Step 1 and sign into YouTube again."
      : "Not signed into YouTube yet. Finish signing in on YouTube in the browser window, then click Step 2.";
    return false;
  }

  // auth_mode == 1: Browser Cookies via yt-dlp.exe
  const char *bname = browser_cli_name(browser_idx);
  if (!is_browser_installed(browser_idx)) {
    report = std::string(browser_display_name(browser_idx)) + " was not found on this PC. Pick an installed browser or use cookies.txt.";
    return false;
  }
  if (!has_tool_exe("yt-dlp.exe")) {
    report = "yt-dlp.exe not found beside tubez.exe. Place yt-dlp.exe in this folder or use cookies.txt.";
    return false;
  }
  std::vector<std::string> args = {
    resolve_tool_exe("yt-dlp.exe"),
    "--cookies-from-browser", bname,
    "--flat-playlist", "--no-warnings", "--playlist-end", "1",
    "--print", "%(id)s",
    ":ytwatchlater"
  };
  std::string out;
  DWORD ec = 1;
  if (!run_process_capture_sync(args, out, ec, 30000)) {
    report = "Could not execute yt-dlp.exe to verify browser cookies.";
    return false;
  }
  if (ec == 0) {
    report = std::string("Connected to YouTube via ") + browser_display_name(browser_idx) + " cookies! Purchased & Library active.";
    return true;
  }
  if (out.find("DPAPI") != std::string::npos || out.find("Could not copy") != std::string::npos ||
      out.find("PermissionError") != std::string::npos || out.find("App-Bound") != std::string::npos ||
      out.find("decrypt") != std::string::npos || out.find("WinError") != std::string::npos ||
      out.find("another process") != std::string::npos || out.find("locked") != std::string::npos ||
      out.find("cookie database") != std::string::npos) {
    report = std::string(browser_display_name(browser_idx)) + " encrypts/locks its default cookies DB on Windows 10/11.";
    return false;
  }
  if (out.find("not find") != std::string::npos) {
    report = std::string("Could not locate ") + browser_display_name(browser_idx) + " cookies database. Open the browser once or click Step 1.";
    return false;
  }
  report = std::string("YouTube login not active in ") + browser_display_name(browser_idx) +
           ". Click '1. Open YouTube in Browser', verify you are signed in, wait 5 seconds, then click Step 2.";
  return false;
}

// ---------------------------------------------------------------------------
// Classic Win95 Modal YouTube Account & Live Sign-In Dialog (Pure Win32)
// ---------------------------------------------------------------------------
struct AccountDlgState {
  HWND hwnd = nullptr;
  HWND hModeCombo = nullptr;
  HWND hBrowserCombo = nullptr;
  HWND hPathEdit = nullptr;
  HWND hTestStatus = nullptr;
  HFONT hFont = nullptr;
  HFONT hBoldFont = nullptr;
  int auth_mode = 0;
  int browser_idx = 0;
  std::string cookies_path;
  int cdp_port = 0;
  int cdp_browser_idx = -1;
  PROCESS_INFORMATION cdp_pi = {};
  bool verified = false;
  bool saved = false;
  bool load_purchased_after = false;
  bool done = false;
};

static void close_cdp_process(AccountDlgState *st, bool terminate_browser) {
  if (!st) return;
  if (st->cdp_pi.hProcess) {
    if (terminate_browser) {
      TerminateProcess(st->cdp_pi.hProcess, 0);
      WaitForSingleObject(st->cdp_pi.hProcess, 600);
    }
    CloseHandle(st->cdp_pi.hProcess);
    st->cdp_pi.hProcess = nullptr;
  }
  if (st->cdp_pi.hThread) {
    CloseHandle(st->cdp_pi.hThread);
    st->cdp_pi.hThread = nullptr;
  }
  st->cdp_port = 0;
  st->cdp_browser_idx = -1;
}

static void launch_cdp_signin_window(HWND hwnd, AccountDlgState *st, int b) {
  std::string exe = find_browser_exe(b);
  if (exe.empty()) {
    MessageBoxA(hwnd, ("Could not locate " + std::string(browser_display_name(b)) + ".").c_str(),
      "Browser Not Found", MB_OK | MB_ICONWARNING);
    return;
  }
  close_cdp_process(st, true);
  std::string profile_dir = get_config_dir() + "\\browser_login_" + browser_cli_name(b);
  CreateDirectoryA(profile_dir.c_str(), nullptr);
  int port = 19229 + static_cast<int>(GetTickCount() % 400);
  const char *login_url =
    "https://accounts.google.com/ServiceLogin?service=youtube&continue=https%3A%2F%2Fwww.youtube.com%2F";

  std::vector<std::string> args = {
    exe,
    "--user-data-dir=" + profile_dir,
    "--remote-debugging-port=" + std::to_string(port),
    "--remote-allow-origins=*",
    "--no-first-run",
    "--no-default-browser-check",
    login_url
  };
  std::string cmd = join_win_cmdline(args);
  std::vector<char> buf(cmd.begin(), cmd.end());
  buf.push_back('\0');
  STARTUPINFOA si = {};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {};
  if (!CreateProcessA(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
    MessageBoxA(hwnd, ("Could not launch " + std::string(browser_display_name(b)) + " at:\r\n" + exe).c_str(),
      "Launch Failed", MB_OK | MB_ICONERROR);
    return;
  }
  st->cdp_pi = pi;
  st->cdp_port = port;
  st->cdp_browser_idx = b;
  std::string auto_cookies = get_config_dir() + "\\cookies.txt";
  SetWindowTextA(st->hPathEdit, auto_cookies.c_str());
  SendMessageA(st->hModeCombo, CB_SETCURSEL, 2, 0);
  SetWindowTextA(st->hTestStatus,
    (" Launched auto-capture " + std::string(browser_display_name(b)) +
     " window. Sign into YouTube there, KEEP IT OPEN, then click '2. Connect to YouTube'.").c_str());
}

static LRESULT CALLBACK account_dlg_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto *st = reinterpret_cast<AccountDlgState *>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_CREATE: {
      auto *cs = reinterpret_cast<CREATESTRUCTA *>(lp);
      st = reinterpret_cast<AccountDlgState *>(cs->lpCreateParams);
      st->hwnd = hwnd;
      SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

      st->hFont = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "MS Sans Serif");
      st->hBoldFont = CreateFontA(-11, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "MS Sans Serif");

      auto make = [&](DWORD ex, const char *cls, const char *txt, DWORD style,
                      int x, int y, int w, int h, int id, HFONT f) -> HWND {
        HWND c = CreateWindowExA(ex, cls, txt, WS_CHILD | WS_VISIBLE | style,
          x, y, w, h, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), cs->hInstance, nullptr);
        SendMessageA(c, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        return c;
      };

      make(0, "STATIC",
        "Pick your browser below, click Step 1 to open YouTube in your signed-in profile, then click Step 2 to connect.",
        SS_LEFT, 12, 10, 426, 28, 401, st->hFont);

      make(0, "BUTTON", "1. Open YouTube in Browser", BS_PUSHBUTTON | WS_TABSTOP,
        12, 42, 210, 24, 410, st->hBoldFont);
      make(0, "BUTTON", "2. Connect to YouTube", BS_PUSHBUTTON | WS_TABSTOP,
        230, 42, 208, 24, 411, st->hBoldFont);

      make(0, "STATIC", "Auth Method:", SS_LEFT | SS_CENTERIMAGE, 12, 76, 96, 22, 402, st->hFont);
      st->hModeCombo = make(0, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
        112, 76, 326, 120, 403, st->hFont);
      SendMessageA(st->hModeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Signed Out (Public YouTube Search)"));
      SendMessageA(st->hModeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Browser Cookies (Existing Chrome/Edge/Firefox profile)"));
      SendMessageA(st->hModeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Netscape cookies.txt (Portable / Auto-Captured)"));
      int init_mode = st->auth_mode;
      if (init_mode == 2 && GetFileAttributesA(st->cookies_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        init_mode = 1;
      }
      SendMessageA(st->hModeCombo, CB_SETCURSEL, init_mode, 0);

      make(0, "STATIC", "Browser:", SS_LEFT | SS_CENTERIMAGE, 12, 108, 96, 22, 404, st->hFont);
      st->hBrowserCombo = make(0, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
        112, 108, 326, 120, 405, st->hFont);
      for (int i = 0; i < 4; ++i) {
        std::string lbl = std::string(browser_display_name(i)) + (is_browser_installed(i) ? " (Installed)" : " (Not detected)");
        SendMessageA(st->hBrowserCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
      }
      SendMessageA(st->hBrowserCombo, CB_SETCURSEL, st->browser_idx, 0);

      make(0, "STATIC", "cookies.txt:", SS_LEFT | SS_CENTERIMAGE, 12, 140, 96, 22, 406, st->hFont);
      st->hPathEdit = make(WS_EX_CLIENTEDGE, "EDIT", st->cookies_path.c_str(),
        ES_AUTOHSCROLL | WS_TABSTOP, 112, 140, 244, 22, 407, st->hFont);
      make(0, "BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 362, 139, 76, 24, 408, st->hFont);

      st->hTestStatus = make(WS_EX_STATICEDGE, "STATIC",
        " Step 1 opens YouTube in your existing signed-in browser profile (no blank profile). Step 2 connects your account.",
        SS_LEFT, 12, 172, 426, 44, 409, st->hFont);

      make(0, "BUTTON", "Save & Close", BS_DEFPUSHBUTTON | WS_TABSTOP, 258, 224, 92, 24, IDOK, st->hFont);
      make(0, "BUTTON", "Cancel", BS_PUSHBUTTON | WS_TABSTOP, 358, 224, 80, 24, IDCANCEL, st->hFont);

      apply_authentic_win95_chrome(hwnd);
      return 0;
    }
    case WM_COMMAND: {
      if (!st) break;
      int id = LOWORD(wp);
      if (id == 410) {
        int b = static_cast<int>(SendMessageA(st->hBrowserCombo, CB_GETCURSEL, 0, 0));
        if (b < 0 || b >= 4) b = 0;
        const char *yt_url = "https://www.youtube.com/";
        std::string exe = find_browser_exe(b);
        if (exe.empty()) {
          std::string msg = std::string(browser_display_name(b)) +
            " executable was not found on this PC.\r\n\r\n"
            "Please select an installed browser from the Browser dropdown (e.g. Google Chrome or Microsoft Edge).";
          SetWindowTextA(st->hTestStatus, (" " + std::string(browser_display_name(b)) + " not found. Select an installed browser above.").c_str());
          MessageBoxA(hwnd, msg.c_str(), "Browser Not Found", MB_OK | MB_ICONWARNING);
          return 0;
        }

        // Launch exact browser executable with NO --user-data-dir so Chrome/Edge/Firefox/Brave
        // opens a tab directly in the user's already-open, already-signed-in profile!
        close_cdp_process(st, true);
        SendMessageA(st->hModeCombo, CB_SETCURSEL, 1, 0);
        std::vector<std::string> args;
        if (b == 0) {
          args = { exe, "-new-tab", yt_url };
        } else {
          args = { exe, yt_url };
        }
        std::string cmd = join_win_cmdline(args);
        std::vector<char> buf(cmd.begin(), cmd.end());
        buf.push_back('\0');
        STARTUPINFOA si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessA(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
          MessageBoxA(hwnd, ("Could not launch " + std::string(browser_display_name(b)) + " at:\r\n" + exe).c_str(),
            "Launch Failed", MB_OK | MB_ICONERROR);
        } else {
          CloseHandle(pi.hProcess);
          CloseHandle(pi.hThread);
          SetWindowTextA(st->hTestStatus,
            (" Opened YouTube in your existing " + std::string(browser_display_name(b)) +
             " profile. Verify you are signed in, then click '2. Connect to YouTube'.").c_str());
        }
      } else if (id == 411) {
        int m = static_cast<int>(SendMessageA(st->hModeCombo, CB_GETCURSEL, 0, 0));
        int b = static_cast<int>(SendMessageA(st->hBrowserCombo, CB_GETCURSEL, 0, 0));
        if (b < 0 || b >= 4) b = 0;
        std::string p = get_window_text(st->hPathEdit);
        if (p.empty()) p = get_config_dir() + "\\cookies.txt";

        // Case 1: Optional auto-capture CDP window was explicitly opened by user
        if (st->cdp_port > 0) {
          SetWindowTextA(st->hTestStatus, " Importing YouTube session cookies from sign-in window and verifying...");
          UpdateWindow(st->hTestStatus);
          HCURSOR prev = SetCursor(LoadCursorA(nullptr, IDC_WAIT));
          std::string cdp_err, report;
          bool imported = export_cdp_cookies_ps1(st->cdp_port, p, cdp_err);
          bool ok = false;
          if (imported) {
            ok = verify_youtube_login(2, b, p, report);
          } else {
            report = cdp_err;
          }
          SetCursor(prev);
          SetWindowTextA(st->hTestStatus, (" " + report).c_str());
          if (ok) {
            close_cdp_process(st, true);
            SendMessageA(st->hModeCombo, CB_SETCURSEL, 2, 0);
            SetWindowTextA(st->hPathEdit, p.c_str());
            st->auth_mode = 2;
            st->browser_idx = b;
            st->cookies_path = p;
            st->verified = true;
            st->saved = true;
            int ans = MessageBoxA(
              hwnd,
              "Connected to YouTube!\r\nYour login session was saved to cookies.txt and the temporary window was closed.\r\n\r\nLoad your Purchased Library now?",
              "YouTube Connected",
              MB_YESNO | MB_ICONINFORMATION
            );
            st->load_purchased_after = (ans == IDYES);
            st->done = true;
            DestroyWindow(hwnd);
          } else {
            MessageBoxA(hwnd, report.c_str(), "YouTube Sign-In", MB_OK | MB_ICONWARNING);
          }
          return 0;
        }

        // Case 2: User picked Netscape cookies.txt manually AND the file exists on disk
        if (m == 2 && GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) {
          SetWindowTextA(st->hTestStatus, " Connecting to www.youtube.com with cookies.txt...");
          UpdateWindow(st->hTestStatus);
          HCURSOR prev = SetCursor(LoadCursorA(nullptr, IDC_WAIT));
          std::string report;
          bool ok = verify_youtube_login(2, b, p, report);
          SetCursor(prev);
          SetWindowTextA(st->hTestStatus, (" " + report).c_str());
          if (ok) {
            st->auth_mode = 2;
            st->browser_idx = b;
            st->cookies_path = p;
            st->verified = true;
            st->saved = true;
            int ans = MessageBoxA(
              hwnd,
              "Connected to YouTube via cookies.txt!\r\n\r\nLoad your Purchased Library now?",
              "YouTube Connected",
              MB_YESNO | MB_ICONINFORMATION
            );
            st->load_purchased_after = (ans == IDYES);
            st->done = true;
            DestroyWindow(hwnd);
          } else {
            MessageBoxA(hwnd, report.c_str(), "YouTube Sign-In", MB_OK | MB_ICONWARNING);
          }
          return 0;
        }

        // Case 3: Direct browser profile cookies (Firefox, Chrome, Edge, or Brave)
        if (m != 1) {
          m = 1;
          SendMessageA(st->hModeCombo, CB_SETCURSEL, 1, 0);
        }
        SetWindowTextA(st->hTestStatus,
          (" Connecting to www.youtube.com using your existing " + std::string(browser_display_name(b)) + " profile...").c_str());
        UpdateWindow(st->hTestStatus);
        HCURSOR prev = SetCursor(LoadCursorA(nullptr, IDC_WAIT));
        std::string report;
        bool ok = verify_youtube_login(1, b, p, report);
        SetCursor(prev);
        SetWindowTextA(st->hTestStatus, (" " + report).c_str());
        if (ok) {
          st->auth_mode = 1;
          st->browser_idx = b;
          st->cookies_path = p;
          st->verified = true;
          st->saved = true;
          int ans = MessageBoxA(
            hwnd,
            ("Connected to YouTube via " + std::string(browser_display_name(b)) +
             " cookies!\r\n\r\nLoad your Purchased Library now?").c_str(),
            "YouTube Connected",
            MB_YESNO | MB_ICONINFORMATION
          );
          st->load_purchased_after = (ans == IDYES);
          st->done = true;
          DestroyWindow(hwnd);
        } else if (b >= 1 && (report.find("encrypts/locks") != std::string::npos ||
                              report.find("DPAPI") != std::string::npos ||
                              report.find("App-Bound") != std::string::npos)) {
          std::string ask =
            std::string(browser_display_name(b)) +
            " on Windows 10/11 locks and encrypts its active profile cookies on disk (App-Bound Encryption), so yt-dlp cannot read them directly while " +
            std::string(browser_display_name(b)) + " is open.\r\n\r\n"
            "Click YES to open a one-time auto-capture " + std::string(browser_display_name(b)) +
            " sign-in window (sign in once, then click '2. Connect to YouTube' to save cookies.txt automatically).\r\n\r\n"
            "Click NO to keep your existing " + std::string(browser_display_name(b)) +
            " window and export cookies.txt via a browser extension (then click Browse...), or switch Browser to Firefox.";
          int choice = MessageBoxA(hwnd, ask.c_str(), "Windows Browser Cookie Lock", MB_YESNO | MB_ICONINFORMATION);
          if (choice == IDYES) {
            launch_cdp_signin_window(hwnd, st, b);
          }
        } else {
          MessageBoxA(hwnd, report.c_str(), "YouTube Sign-In", MB_OK | MB_ICONWARNING);
        }
      } else if (id == 408) {
        char filename[MAX_PATH] = {};
        OPENFILENAMEA ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = "Netscape Cookies (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = filename;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameA(&ofn)) {
          SetWindowTextA(st->hPathEdit, filename);
          SendMessageA(st->hModeCombo, CB_SETCURSEL, 2, 0);
          SetWindowTextA(st->hTestStatus, " Selected cookies.txt. Click '2. Connect to YouTube' to verify login.");
        }
      } else if (id == IDOK) {
        st->auth_mode = static_cast<int>(SendMessageA(st->hModeCombo, CB_GETCURSEL, 0, 0));
        st->browser_idx = static_cast<int>(SendMessageA(st->hBrowserCombo, CB_GETCURSEL, 0, 0));
        st->cookies_path = get_window_text(st->hPathEdit);
        st->saved = true;
        st->done = true;
        DestroyWindow(hwnd);
      } else if (id == IDCANCEL) {
        st->done = true;
        DestroyWindow(hwnd);
      }
      return 0;
    }
    case WM_CLOSE:
      if (st) st->done = true;
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      if (st) {
        close_cdp_process(st, false);
        if (st->hFont) { DeleteObject(st->hFont); st->hFont = nullptr; }
        if (st->hBoldFont) { DeleteObject(st->hBoldFont); st->hBoldFont = nullptr; }
      }
      return 0;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

// Background search result payload posted from WinINet worker thread
struct NetSearchPayload {
  HWND hwnd = nullptr;
  uint32_t seq = 0;
  bool is_library = false;
  std::string query;
  std::string url;
  std::string cookie_hdr;
  std::vector<VideoItem> items;
  std::string error;
};

static DWORD WINAPI net_search_thread_proc(LPVOID param) {
  auto *req = reinterpret_cast<NetSearchPayload *>(param);
  std::string html;
  std::string hdr = req->cookie_hdr.empty()
    ? "Cookie: SOCS=CAESEwgDEgk0ODE3Nzk3MjQaAmVuIAEaBgiA_LyaBg\r\n"
    : req->cookie_hdr;
  if (http_get_youtube(req->url, hdr, html, req->error)) {
    parse_youtube_html_videos(html, req->items);
  }
  if (!PostMessageA(req->hwnd, WM_APP_SEARCH_DONE, 0, reinterpret_cast<LPARAM>(req))) {
    delete req;
  }
  return 0;
}

// Keep mpv's embedded child HWND(s) locked 1:1 to hVideoHost's client rect on any resize.
// Uses SWP_ASYNCWINDOWPOS because mpv.exe owns the child HWND on a separate process/thread.
static void sync_video_host_children(HWND host) {
  if (!host || !IsWindow(host)) return;
  RECT rc = {};
  GetClientRect(host, &rc);
  int cw = rc.right - rc.left;
  int ch = rc.bottom - rc.top;
  if (cw < 1 || ch < 1) return;
  HWND child = GetWindow(host, GW_CHILD);
  while (child) {
    RECT crc = {};
    if (GetWindowRect(child, &crc)) {
      MapWindowPoints(HWND_DESKTOP, host, reinterpret_cast<LPPOINT>(&crc), 2);
      if (crc.left != 0 || crc.top != 0 || (crc.right - crc.left) != cw || (crc.bottom - crc.top) != ch) {
        SetWindowPos(
          child, nullptr, 0, 0, cw, ch,
          SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS
        );
      }
    }
    child = GetWindow(child, GW_HWNDNEXT);
  }
}

// ---------------------------------------------------------------------------
// Main Classic Windows 95 Application Class (Pure Win32 - tubez)
// ---------------------------------------------------------------------------
class Win95YtxApp {
public:
  static constexpr int PAGE_SIZE = 12;

  HINSTANCE hInst = nullptr;
  HWND hwnd = nullptr;
  HMENU hMainMenu = nullptr;
  HMENU hMediaMenu = nullptr;
  HWND hSearchEdit = nullptr;
  HWND hSearchBtn = nullptr;
  HWND hPurchasedBtn = nullptr;
  HWND hAccountBtn = nullptr;
  HWND hVideoHost = nullptr;
  HWND hListView = nullptr;
  HWND hLogEdit = nullptr;
  HWND hQualityCombo = nullptr;
  HWND hPlayBtn = nullptr;
  HWND hPauseBtn = nullptr;
  HWND hRewBtn = nullptr;
  HWND hFwdBtn = nullptr;
  HWND hAudioBtn = nullptr;
  HWND hStopBtn = nullptr;
  HWND hFullBtn = nullptr;
  HWND hMoreBtn = nullptr;
  // [GPU OPTION DISABLED] HWND hGpuBtn = nullptr;
  HWND hDebugBtn = nullptr;
  HWND hStatusLeft = nullptr;
  HWND hStatusRam = nullptr;

  HFONT hUiFont = nullptr;
  HFONT hMonoFont = nullptr;
  HBRUSH hBlackBrush = nullptr;

  // Embedded mpv.exe host & split-pane state (--wid=<HWND>, ~0 MB extra RAM)
  bool embed_video = true;
  bool video_visible = true;
  bool results_pane_visible = true;
  // [GPU OPTION DISABLED] bool gpu_hi_res = false;
  int split_pct = 64;
  bool dragging_splitter = false;
  RECT splitter_rect = { 0, 0, 0, 0 };
  bool is_fullscreen = false;
  WINDOWPLACEMENT saved_placement = {};
  DWORD saved_style = 0;

  // YouTube Account state (stored as local cookie mode/path - never plaintext passwords)
  // auth_mode: 0 = Signed Out, 1 = Browser Cookies, 2 = Netscape cookies.txt
  int auth_mode = 0;
  int browser_idx = 0;
  std::string cookies_txt_path;
  bool log_visible = false;
  std::string log_buffer;

  // Search state
  std::vector<VideoItem> results;
  std::unordered_set<std::string> seen_ids;
  std::string active_query;
  int loaded_end = 0;
  int pending_end = 0;
  size_t append_before_count = 0;
  bool last_search_was_append = false;
  bool showing_purchased = false;
  uint32_t search_seq = 0;
  bool net_search_active = false;

  // Non-blocking Win32 process handles
  PROCESS_INFORMATION search_pi = {};
  HANDLE search_read_pipe = nullptr;
  std::string search_partial;
  std::string last_search_error;

  PROCESS_INFORMATION ytdlp_pi = {};
  PROCESS_INFORMATION mpv_pi = {};
  HANDLE mpv_log_pipe = nullptr;
  std::string mpv_log_partial;
  bool saw_http_403 = false;
  bool saw_drm_error = false;
  bool saw_format_or_cookie_err = false;
  bool tried_pipe_fallback = false;
  bool tried_no_cookie_fallback = false;
  bool last_used_cookies = false;
  VideoItem last_item;
  int last_q_idx = 1;

  Win95YtxApp() {
    cookies_txt_path = get_config_dir() + "\\cookies.txt";
    // Pick first detected browser as sensible default for the Sign-In dialog
    if (!is_browser_installed(browser_idx)) {
      for (int i = 0; i < 4; ++i) {
        if (is_browser_installed(i)) {
          browser_idx = i;
          break;
        }
      }
    }
    if (!load_settings()) {
      // Auto-enable cookies.txt only if the file already exists; never default to a missing browser
      if (GetFileAttributesA(cookies_txt_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        auth_mode = 2;
      }
    }
  }

  ~Win95YtxApp() {
    stop_search();
    stop_mpv();
    if (hUiFont) DeleteObject(hUiFont);
    if (hMonoFont) DeleteObject(hMonoFont);
    if (hBlackBrush) DeleteObject(hBlackBrush);
  }

  const char *selected_browser_name() const {
    return browser_cli_name(browser_idx);
  }

  void append_auth_args(std::vector<std::string> &args, bool for_mpv_raw) const {
    if (auth_mode == 1 && is_browser_installed(browser_idx)) {
      if (for_mpv_raw) {
        args.push_back(std::string("--ytdl-raw-options-append=cookies-from-browser=") + selected_browser_name());
      } else {
        args.push_back("--cookies-from-browser");
        args.push_back(selected_browser_name());
      }
    } else if (auth_mode == 2 && GetFileAttributesA(cookies_txt_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
      if (for_mpv_raw) {
        args.push_back("--ytdl-raw-options-append=cookies=" + cookies_txt_path);
      } else {
        args.push_back("--cookies");
        args.push_back(cookies_txt_path);
      }
    }
  }

  void save_settings() {
    std::ofstream out(get_config_dir() + "\\settings.ini", std::ios::trunc);
    if (!out) return;
    out << "auth_mode=" << auth_mode << "\n";
    out << "browser_idx=" << browser_idx << "\n";
    out << "cookies_txt_path=" << cookies_txt_path << "\n";
    // [GPU OPTION DISABLED] out << "gpu_hi_res=" << (gpu_hi_res ? 1 : 0) << "\n";
  }

  bool load_settings() {
    std::ifstream in(get_config_dir() + "\\settings.ini");
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.rfind("auth_mode=", 0) == 0) auth_mode = std::atoi(line.c_str() + 10);
      else if (line.rfind("browser_idx=", 0) == 0) browser_idx = std::atoi(line.c_str() + 12);
      else if (line.rfind("cookies_txt_path=", 0) == 0) cookies_txt_path = line.substr(17);
      // [GPU OPTION DISABLED] else if (line.rfind("gpu_hi_res=", 0) == 0) gpu_hi_res = (std::atoi(line.c_str() + 11) != 0);
    }
    return true;
  }

  /* [GPU OPTION DISABLED - rolled back due to UI/playback glitches]
  int selected_quality_code() const {
    if (!hQualityCombo) return 1;
    int sel = static_cast<int>(SendMessageA(hQualityCombo, CB_GETCURSEL, 0, 0));
    if (sel < 0) return 1;
    LRESULT data = SendMessageA(hQualityCombo, CB_GETITEMDATA, static_cast<WPARAM>(sel), 0);
    if (data == CB_ERR) return 1;
    return static_cast<int>(data);
  }

  void populate_quality_combo(int target_q) {
    if (!hQualityCombo) return;
    if (!gpu_hi_res && target_q >= 4 && target_q <= 6) {
      target_q = 3; // Cap to 1080p when GPU high-res mode is OFF
    }
    SendMessageA(hQualityCombo, CB_RESETCONTENT, 0, 0);
    auto add_q = [&](const char *label, int code) {
      LRESULT idx = SendMessageA(hQualityCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
      if (idx >= 0) {
        SendMessageA(hQualityCombo, CB_SETITEMDATA, static_cast<WPARAM>(idx), static_cast<LPARAM>(code));
      }
    };
    add_q("360p H.264", 0);
    add_q("480p H.264", 1);
    add_q("720p H.264", 2);
    add_q("1080p Full HD", 3);
    if (gpu_hi_res) {
      add_q("1440p 2K (GPU)", 4);
      add_q("2160p 4K (GPU)", 5);
      add_q("Best (GPU)", 6);
    }
    add_q("Audio Only", 7);

    int count = static_cast<int>(SendMessageA(hQualityCombo, CB_GETCOUNT, 0, 0));
    int pick = 1;
    for (int i = 0; i < count; ++i) {
      if (static_cast<int>(SendMessageA(hQualityCombo, CB_GETITEMDATA, static_cast<WPARAM>(i), 0)) == target_q) {
        pick = i;
        break;
      }
    }
    SendMessageA(hQualityCombo, CB_SETCURSEL, static_cast<WPARAM>(pick), 0);
  }

  void update_gpu_ui() {
    if (hGpuBtn) {
      SetWindowTextA(hGpuBtn, gpu_hi_res ? "GPU: On" : "GPU: Off");
    }
    if (hMediaMenu) {
      CheckMenuItem(hMediaMenu, IDM_MEDIA_GPU, MF_BYCOMMAND | (gpu_hi_res ? MF_CHECKED : MF_UNCHECKED));
    }
  }

  void toggle_gpu_hi_res() {
    int prev_q = selected_quality_code();
    gpu_hi_res = !gpu_hi_res;
    populate_quality_combo(prev_q);
    update_gpu_ui();
    save_settings();
    if (gpu_hi_res) {
      set_status("GPU enabled: Hardware video decode & 1440p 2K / 2160p 4K / Best unlocked.");
    } else {
      set_status("GPU disabled: Video quality capped at 1080p Full HD (low-RAM mode).");
    }
  }
  */

  void set_status(const std::string &msg) {
    if (hStatusLeft) SetWindowTextA(hStatusLeft, (" " + msg).c_str());
  }

  void update_ram_bar() {
    if (!hStatusRam) return;
    DWORD p1 = mpv_pi.hProcess ? mpv_pi.dwProcessId : 0;
    DWORD p2 = ytdlp_pi.hProcess ? ytdlp_pi.dwProcessId : 0;
    DWORD p3 = search_pi.hProcess ? search_pi.dwProcessId : 0;
    RamSnapshot snap = query_total_ram_mb(p1, p2, p3);
    char txt[64];
    std::snprintf(txt, sizeof(txt), "RAM: %.1f MB (%dp/<400)", snap.total_mb, snap.proc_count);
    SetWindowTextA(hStatusRam, txt);
  }

  void update_account_label() {
    if (auth_mode == 1) {
      SetWindowTextA(hAccountBtn, "Account");
      set_status(std::string("YouTube auth: ") + selected_browser_name() + " cookies (Purchased enabled)");
    } else if (auth_mode == 2) {
      SetWindowTextA(hAccountBtn, "Account");
      set_status("YouTube auth: cookies.txt (Purchased enabled)");
    } else {
      SetWindowTextA(hAccountBtn, "Sign In");
      set_status("Ready. Click Sign In to access Purchased YouTube videos.");
    }
  }

  void append_log(const std::string &line) {
    log_buffer += line + "\r\n";
    if (log_buffer.size() > 32768) {
      log_buffer.erase(0, log_buffer.size() - 24576);
    }
    if (hLogEdit) {
      SetWindowTextA(hLogEdit, log_buffer.c_str());
      int endPos = static_cast<int>(log_buffer.size());
      SendMessageA(hLogEdit, EM_SETSEL, endPos, endPos);
      SendMessageA(hLogEdit, EM_SCROLLCARET, 0, 0);
    }
  }

  RECT get_current_monitor_rect() const {
    RECT rc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    HMODULE hUser = GetModuleHandleA("user32.dll");
    if (!hUser) return rc;
    typedef HANDLE(WINAPI * MonitorFromWindowFn)(HWND, DWORD);
    struct CompatMonitorInfo {
      DWORD cbSize;
      RECT rcMonitor;
      RECT rcWork;
      DWORD dwFlags;
    };
    typedef BOOL(WINAPI * GetMonitorInfoAFn)(HANDLE, CompatMonitorInfo *);
    auto fnMon = reinterpret_cast<MonitorFromWindowFn>(GetProcAddress(hUser, "MonitorFromWindow"));
    auto fnInfo = reinterpret_cast<GetMonitorInfoAFn>(GetProcAddress(hUser, "GetMonitorInfoA"));
    if (fnMon && fnInfo) {
      HANDLE hMon = fnMon(hwnd, 2 /* MONITOR_DEFAULTTONEAREST */);
      if (hMon) {
        CompatMonitorInfo mi = {};
        mi.cbSize = sizeof(mi);
        if (fnInfo(hMon, &mi)) {
          rc = mi.rcMonitor;
        }
      }
    }
    return rc;
  }

  void set_chrome_controls_visible(bool visible) {
    int cmd = visible ? SW_SHOW : SW_HIDE;
    ShowWindow(hSearchEdit, cmd);
    ShowWindow(hSearchBtn, cmd);
    ShowWindow(hPurchasedBtn, cmd);
    ShowWindow(hAccountBtn, cmd);
    ShowWindow(hListView, (visible && (results_pane_visible || !video_visible)) ? SW_SHOW : SW_HIDE);
    ShowWindow(hLogEdit, (visible && log_visible) ? SW_SHOW : SW_HIDE);
    ShowWindow(hQualityCombo, cmd);
    ShowWindow(hPlayBtn, cmd);
    ShowWindow(hPauseBtn, cmd);
    ShowWindow(hRewBtn, cmd);
    ShowWindow(hFwdBtn, cmd);
    ShowWindow(hStopBtn, cmd);
    ShowWindow(hFullBtn, cmd);
    ShowWindow(hAudioBtn, cmd);
    ShowWindow(hMoreBtn, cmd);
    // [GPU OPTION DISABLED] ShowWindow(hGpuBtn, cmd);
    ShowWindow(hDebugBtn, cmd);
    ShowWindow(hStatusLeft, cmd);
    ShowWindow(hStatusRam, cmd);
  }

  void set_fullscreen(bool enable) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (is_fullscreen == enable) return;
    if (enable && (!video_visible || !embed_video)) {
      if (mpv_pi.hProcess && !embed_video) {
        send_mpv_ipc("{\"command\":[\"cycle\",\"fullscreen\"]}");
      } else {
        set_status("Enable Embedded Video or start a video to enter fullscreen (F11 / Esc).");
      }
      return;
    }
    is_fullscreen = enable;
    if (enable) {
      saved_placement.length = sizeof(saved_placement);
      GetWindowPlacement(hwnd, &saved_placement);
      saved_style = static_cast<DWORD>(GetWindowLongA(hwnd, GWL_STYLE));
      SetMenu(hwnd, nullptr);
      set_chrome_controls_visible(false);
      SetWindowLongA(hwnd, GWL_STYLE, (saved_style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
      RECT mrc = get_current_monitor_rect();
      SetWindowPos(
        hwnd, HWND_TOP,
        mrc.left, mrc.top, mrc.right - mrc.left, mrc.bottom - mrc.top,
        SWP_FRAMECHANGED | SWP_SHOWWINDOW
      );
      SetFocus(hwnd);
    } else {
      SetWindowLongA(hwnd, GWL_STYLE, saved_style ? saved_style : (WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN));
      if (hMainMenu) SetMenu(hwnd, hMainMenu);
      set_chrome_controls_visible(true);
      SetWindowPlacement(hwnd, &saved_placement);
      SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
      RECT rc;
      GetClientRect(hwnd, &rc);
      layout(rc.right - rc.left, rc.bottom - rc.top);
    }
  }

  void layout(int W, int H) {
    if (!hSearchEdit || W < 40 || H < 40) return;

    if (is_fullscreen) {
      splitter_rect = { 0, 0, 0, 0 };
      if (hVideoHost) {
        MoveWindow(hVideoHost, 0, 0, W, H, TRUE);
        ShowWindow(hVideoHost, SW_SHOW);
        sync_video_host_children(hVideoHost);
      }
      return;
    }

    // Row 1: Search bar + Purchased + Sign In (strictly above bodyTop = 36)
    int rightButtonsW = 248;
    int searchW = W - rightButtonsW - 18;
    if (searchW < 80) searchW = 80;
    MoveWindow(hSearchEdit, 8, 8, searchW, 22, TRUE);
    MoveWindow(hSearchBtn, W - 252, 7, 74, 24, TRUE);
    MoveWindow(hPurchasedBtn, W - 172, 7, 84, 24, TRUE);
    MoveWindow(hAccountBtn, W - 82, 7, 74, 24, TRUE);

    // Row 2: Strictly disjoint split pane (Video Host LEFT, Splitter CENTER, Results RIGHT) + optional Debug Console
    int bodyTop = 36;
    int cy = H - 56;
    if (cy < bodyTop + 96) cy = bodyTop + 96;
    int bodyBottom = cy - 6;
    int availH = bodyBottom - bodyTop;
    if (availH < 80) availH = 80;

    int logH = 0;
    int logGap = 0;
    if (log_visible) {
      logGap = 6;
      logH = 104;
      int maxLogH = (availH - 120 - logGap);
      if (maxLogH < 56) maxLogH = availH / 3;
      if (logH > maxLogH) logH = maxLogH;
      if (logH < 48) logH = 48;
    }
    int paneH = availH - logH - logGap;
    if (paneH < 64) paneH = 64;

    int bodyX = 8;
    int bodyW = W - 16;
    if (bodyW < 120) bodyW = 120;
    splitter_rect = { 0, 0, 0, 0 };

    if (video_visible && hVideoHost) {
      if (results_pane_visible) {
        const int splitGap = 8;
        int usableW = bodyW - splitGap;
        if (usableW < 100) usableW = 100;
        int leftW = (usableW * split_pct) / 100;
        int minLeft = (usableW >= 420) ? 200 : (usableW / 2);
        int minRight = (usableW >= 420) ? 180 : (usableW / 3);
        if (leftW < minLeft) leftW = minLeft;
        if (usableW - leftW < minRight) leftW = usableW - minRight;
        if (leftW < 60) leftW = 60;
        int rightX = bodyX + leftW + splitGap;
        int rightW = (bodyX + bodyW) - rightX;
        if (rightW < 40) rightW = 40;

        SetWindowPos(hVideoHost, nullptr, bodyX, bodyTop, leftW, paneH, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(hVideoHost, SW_SHOW);
        sync_video_host_children(hVideoHost);

        splitter_rect.left = bodyX + leftW;
        splitter_rect.top = bodyTop;
        splitter_rect.right = rightX;
        splitter_rect.bottom = bodyTop + paneH;

        SetWindowPos(hListView, nullptr, rightX, bodyTop, rightW, paneH, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(hListView, SW_SHOW);

        int lenW = (rightW >= 240) ? 48 : 42;
        int chanW = (rightW >= 320) ? 94 : (rightW >= 240 ? 72 : 52);
        int titleW = rightW - lenW - chanW - 22;
        if (titleW < 90) titleW = 90;
        SendMessageA(hListView, LVM_SETCOLUMNWIDTH, 0, MAKELPARAM(titleW, 0));
        SendMessageA(hListView, LVM_SETCOLUMNWIDTH, 1, MAKELPARAM(lenW, 0));
        SendMessageA(hListView, LVM_SETCOLUMNWIDTH, 2, MAKELPARAM(chanW, 0));
      } else {
        // Theater mode: embedded video fills the entire body width
        SetWindowPos(hVideoHost, nullptr, bodyX, bodyTop, bodyW, paneH, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(hVideoHost, SW_SHOW);
        sync_video_host_children(hVideoHost);
        ShowWindow(hListView, SW_HIDE);
      }
    } else {
      if (hVideoHost) ShowWindow(hVideoHost, SW_HIDE);
      SetWindowPos(hListView, nullptr, bodyX, bodyTop, bodyW, paneH, SWP_NOZORDER | SWP_NOACTIVATE);
      ShowWindow(hListView, SW_SHOW);

      int lenW = 58;
      int chanW = 150;
      int titleW = bodyW - lenW - chanW - 24;
      if (titleW < 140) titleW = 140;
      SendMessageA(hListView, LVM_SETCOLUMNWIDTH, 0, MAKELPARAM(titleW, 0));
      SendMessageA(hListView, LVM_SETCOLUMNWIDTH, 1, MAKELPARAM(lenW, 0));
      SendMessageA(hListView, LVM_SETCOLUMNWIDTH, 2, MAKELPARAM(chanW, 0));
    }

    if (log_visible) {
      SetWindowPos(hLogEdit, nullptr, bodyX, bodyTop + paneH + logGap, bodyW, logH, SWP_NOZORDER | SWP_NOACTIVATE);
      ShowWindow(hLogEdit, SW_SHOW);
    } else {
      ShowWindow(hLogEdit, SW_HIDE);
    }

    // Row 3: Classic Win95 Transport Bar (dynamically avoids button collisions at any width)
    int debugW = 54;
    int debugX = W - debugW - 8;
    int leftLimit = debugX - 6;
    int gap = (W < 660) ? 2 : 4;
    int qW = (W < 660) ? 84 : 104;
    int x = 8;
    auto place_btn = [&](HWND btn, int bw, int bh) {
      if (x + bw > leftLimit && btn != hQualityCombo) {
        bw = leftLimit - x;
      }
      if (bw < 24) bw = 24;
      MoveWindow(btn, x, cy, bw, bh, TRUE);
      x += bw + gap;
    };
    place_btn(hQualityCombo, qW, 180);
    place_btn(hPlayBtn, 40, 24);
    place_btn(hPauseBtn, 46, 24);
    place_btn(hRewBtn, 44, 24);
    place_btn(hFwdBtn, 44, 24);
    place_btn(hStopBtn, 40, 24);
    place_btn(hFullBtn, 38, 24);
    place_btn(hAudioBtn, 42, 24);
    place_btn(hMoreBtn, 60, 24);
    // [GPU OPTION DISABLED] place_btn(hGpuBtn, 60, 24);
    MoveWindow(hDebugBtn, debugX, cy, debugW, 24, TRUE);

    // Row 4: Two-pane sunken Win95 status bar
    int sy = H - 26;
    int ramW = (W < 500) ? 140 : 168;
    int statusLeftW = W - ramW - 20;
    if (statusLeftW < 80) statusLeftW = 80;
    MoveWindow(hStatusLeft, 8, sy, statusLeftW, 20, TRUE);
    MoveWindow(hStatusRam, W - ramW - 8, sy, ramW, 20, TRUE);

    if (splitter_rect.right > splitter_rect.left) {
      InvalidateRect(hwnd, &splitter_rect, TRUE);
    }
  }

  void set_video_visible(bool show_vid) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (!show_vid && is_fullscreen) set_fullscreen(false);
    bool changed = (video_visible != show_vid);
    video_visible = show_vid;
    if (changed) {
      RECT rc;
      GetClientRect(hwnd, &rc);
      layout(rc.right - rc.left, rc.bottom - rc.top);
    }
    if (hVideoHost && video_visible) {
      InvalidateRect(hVideoHost, nullptr, TRUE);
      UpdateWindow(hVideoHost);
    }
  }

  void set_log_visible(bool show_log) {
    if (log_visible == show_log) return;
    log_visible = show_log;
    RECT rc;
    GetClientRect(hwnd, &rc);
    layout(rc.right - rc.left, rc.bottom - rc.top);
  }

  void toggle_results_pane() {
    results_pane_visible = !results_pane_visible;
    if (hMediaMenu) {
      CheckMenuItem(hMediaMenu, IDM_MEDIA_RESULTS, MF_BYCOMMAND | (results_pane_visible ? MF_CHECKED : MF_UNCHECKED));
    }
    RECT rc;
    GetClientRect(hwnd, &rc);
    layout(rc.right - rc.left, rc.bottom - rc.top);
    set_status(results_pane_visible ? "Search results side pane shown." : "Search results side pane hidden (Theater mode).");
  }

  void toggle_embed_video() {
    embed_video = !embed_video;
    if (hMediaMenu) {
      CheckMenuItem(hMediaMenu, IDM_MEDIA_EMBED, MF_BYCOMMAND | (embed_video ? MF_CHECKED : MF_UNCHECKED));
    }
    set_video_visible(embed_video);
    if (mpv_pi.hProcess && !last_item.id.empty() && last_q_idx != 7) {
      bool was_cookies = last_used_cookies;
      VideoItem cur = last_item;
      int cur_q = last_q_idx;
      stop_mpv(false);
      if (tried_pipe_fallback) launch_mpv_pipe(cur, cur_q, was_cookies);
      else launch_mpv_ytdl_hook(cur, cur_q, was_cookies);
    } else {
      set_status(embed_video ? "Video mode: Embedded left pane with results on the right." : "Video mode: Separate pop-out mpv window.");
    }
  }

  void open_account_dialog() {
    static bool registered = false;
    if (!registered) {
      WNDCLASSEXA wc = {};
      wc.cbSize = sizeof(wc);
      wc.lpfnWndProc = account_dlg_proc;
      wc.hInstance = hInst;
      wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
      wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1);
      wc.lpszClassName = "TubezAccountDlg";
      RegisterClassExA(&wc);
      registered = true;
    }

    AccountDlgState st;
    st.auth_mode = auth_mode;
    st.browser_idx = browser_idx;
    st.cookies_path = cookies_txt_path;

    RECT rc = { 0, 0, 450, 260 };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&rc, style, FALSE);
    int dlgW = rc.right - rc.left;
    int dlgH = rc.bottom - rc.top;

    RECT prc;
    GetWindowRect(hwnd, &prc);
    int x = prc.left + ((prc.right - prc.left) - dlgW) / 2;
    int y = prc.top + ((prc.bottom - prc.top) - dlgH) / 2;

    HWND dlg = CreateWindowExA(
      WS_EX_DLGMODALFRAME, "TubezAccountDlg", "YouTube Account & Purchased Content",
      style, x, y, dlgW, dlgH, hwnd, nullptr, hInst, &st
    );
    if (!dlg) return;

    EnableWindow(hwnd, FALSE);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);

    MSG m;
    while (!st.done && GetMessageA(&m, nullptr, 0, 0) > 0) {
      if (!IsDialogMessageA(dlg, &m)) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
      }
    }

    EnableWindow(hwnd, TRUE);
    SetForegroundWindow(hwnd);

    if (st.saved) {
      auth_mode = st.auth_mode;
      browser_idx = st.browser_idx;
      cookies_txt_path = st.cookies_path;
      save_settings();
      update_account_label();
      if (st.load_purchased_after) {
        load_purchased_library();
      }
    }
  }

  void show_about_dialog() {
    std::string msg =
      "tubez for Windows 95-11 (Pure Win32 Edition)\r\n"
      "Authentic Win95 Chrome & 16-Color Pixel Icons - Under 400 MB RAM\r\n\r\n"
      "Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini.\r\n"
      "Licensed under GNU General Public License v3.0 (GPL-3.0). See LICENSE.txt.";
    MessageBoxA(hwnd, msg.c_str(), "About tubez", MB_OK | MB_ICONINFORMATION);
  }

  void close_handle_safe(HANDLE &h) {
    if (h && h != INVALID_HANDLE_VALUE) {
      CloseHandle(h);
      h = nullptr;
    }
  }

  void stop_search() {
    ++search_seq;
    net_search_active = false;
    if (search_pi.hProcess) {
      TerminateProcess(search_pi.hProcess, 1);
      WaitForSingleObject(search_pi.hProcess, 500);
      close_handle_safe(search_pi.hProcess);
      close_handle_safe(search_pi.hThread);
    }
    close_handle_safe(search_read_pipe);
    search_partial.clear();
    last_search_error.clear();
    if (hSearchBtn) SetWindowTextA(hSearchBtn, "Search");
  }

  bool is_searching() const {
    return net_search_active || (search_pi.hProcess != nullptr);
  }

  void clear_results_list() {
    results.clear();
    seen_ids.clear();
    SendMessageA(hListView, LVM_DELETEALLITEMS, 0, 0);
    loaded_end = 0;
  }

  void start_net_fetch(const std::string &url, const std::string &query, bool is_library,
                       const std::string &cookie_hdr, const std::string &status_msg) {
    stop_search();
    clear_results_list();

    auto *req = new NetSearchPayload();
    req->hwnd = hwnd;
    req->seq = search_seq;
    req->is_library = is_library;
    req->query = query;
    req->url = url;
    req->cookie_hdr = cookie_hdr;

    net_search_active = true;
    SetWindowTextA(hSearchBtn, "Stop");
    EnableWindow(hMoreBtn, FALSE);
    set_status(status_msg);
    append_log("[net] GET " + url);

    HANDLE hThread = CreateThread(nullptr, 0, net_search_thread_proc, req, 0, nullptr);
    if (hThread) {
      CloseHandle(hThread);
    } else {
      delete req;
      net_search_active = false;
      SetWindowTextA(hSearchBtn, "Search");
      set_status("Could not start background search thread.");
    }
  }

  void on_net_search_done(NetSearchPayload *req) {
    if (!req) return;
    if (req->seq != search_seq) {
      delete req;
      return;
    }
    net_search_active = false;
    SetWindowTextA(hSearchBtn, "Search");

    if (!req->items.empty()) {
      for (const auto &item : req->items) {
        if (seen_ids.insert(item.id).second) {
          results.push_back(item);
          add_listview_row(item);
        }
      }
      loaded_end = static_cast<int>(results.size());
      if (!req->is_library && !results.empty()) EnableWindow(hMoreBtn, TRUE);
      append_log("[net] Loaded " + std::to_string(results.size()) + " videos from www.youtube.com");
      set_status(std::to_string(results.size()) + (req->is_library ? " library videos loaded." : " YouTube results loaded. Click 'Next +10' for more."));
      delete req;
      return;
    }

    if (!req->error.empty()) append_log("[net] " + req->error);
    if (!req->is_library && has_tool_exe("yt-dlp.exe")) {
      std::string q = req->query;
      delete req;
      append_log("[search] Falling back to yt-dlp.exe public search...");
      start_ytdlp_search(q, false);
      return;
    }

    set_log_visible(true);
    set_status(req->is_library
      ? "No library items returned. Click Sign In -> Test & Connect to verify YouTube login."
      : (req->error.empty() ? "No YouTube results found." : req->error));
    delete req;
  }

  void start_ytdlp_list(const std::vector<std::string> &args, bool append_mode, const std::string &status_msg) {
    stop_search();
    if (!append_mode) {
      clear_results_list();
    }

    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE rpipe = nullptr, wpipe = nullptr;
    if (!CreatePipe(&rpipe, &wpipe, &sa, 0)) {
      set_status("Failed to create Win32 search pipe.");
      return;
    }
    SetHandleInformation(rpipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wpipe;
    si.hStdError = wpipe;

    std::string cmd = join_win_cmdline(args);
    std::vector<char> mutable_cmd(cmd.begin(), cmd.end());
    mutable_cmd.push_back('\0');

    append_log("[yt-dlp] " + cmd);
    if (!CreateProcessA(nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &search_pi)) {
      CloseHandle(rpipe);
      CloseHandle(wpipe);
      set_status("yt-dlp.exe not found beside tubez.exe.");
      set_log_visible(true);
      return;
    }
    CloseHandle(wpipe);
    search_read_pipe = rpipe;
    SetWindowTextA(hSearchBtn, "Stop");
    EnableWindow(hMoreBtn, FALSE);
    set_status(status_msg);
    update_ram_bar();
  }

  void start_ytdlp_search(const std::string &q, bool append_mode, int page_count = PAGE_SIZE) {
    int start_idx = append_mode ? (loaded_end + 1) : 1;
    pending_end = append_mode ? (loaded_end + page_count) : page_count;
    append_before_count = append_mode ? results.size() : 0;
    last_search_was_append = append_mode;

    // Public YouTube search NEVER requires browser cookies (avoids Firefox/Chrome DPAPI failures)
    std::vector<std::string> args = {
      resolve_tool_exe("yt-dlp.exe"), "--flat-playlist", "--no-warnings", "--ignore-errors"
    };
    args.push_back("--force-ipv4");
    if (start_idx > 1) {
      args.push_back("--playlist-start");
      args.push_back(std::to_string(start_idx));
    }
    args.push_back("--print");
    args.push_back("%(id)s|||%(duration_string)s|||%(channel)s|||%(title)s");
    args.push_back("ytsearch" + std::to_string(pending_end) + ":" + q);

    start_ytdlp_list(
      args,
      append_mode,
      append_mode
        ? ("Loading next +" + std::to_string(page_count) + " results for: " + q)
        : ("Searching via yt-dlp: " + q)
    );
  }

  void start_search(bool append_mode) {
    std::string q = append_mode ? active_query : get_window_text(hSearchEdit);
    if (q.empty()) {
      set_status("Type a search query first.");
      return;
    }
    showing_purchased = false;
    active_query = q;

    if (append_mode) {
      if (has_tool_exe("yt-dlp.exe")) {
        start_ytdlp_search(q, true, 10);
      } else {
        set_status("Place yt-dlp.exe beside tubez.exe to load the next 10 results.");
      }
      return;
    }

    // Direct WinINet HTTPS query to www.youtube.com (instant ~0.5s, zero extra packages required)
    std::string cookie_hdr;
    bool has_auth = false;
    if (auth_mode == 2) build_youtube_cookie_header_from_file(cookies_txt_path, cookie_hdr, has_auth);
    std::string url = "https://www.youtube.com/results?search_query=" + url_encode(q);
    start_net_fetch(url, q, false, cookie_hdr, "Connecting to www.youtube.com for: " + q);
  }

  void load_library_feed(const char *label, const char *ytdlp_target, const char *web_url) {
    if (auth_mode == 0) {
      open_account_dialog();
      if (auth_mode == 0) return;
    }
    showing_purchased = true;

    // Prefer direct WinINet HTTPS if cookies.txt is selected and yt-dlp.exe is missing
    if (auth_mode == 2 && !has_tool_exe("yt-dlp.exe")) {
      std::string cookie_hdr;
      bool has_auth = false;
      if (!build_youtube_cookie_header_from_file(cookies_txt_path, cookie_hdr, has_auth)) {
        set_status("Invalid or missing cookies.txt. Open Sign In to select a valid Netscape cookies.txt.");
        return;
      }
      start_net_fetch(web_url, label, true, cookie_hdr, std::string("Connecting to YouTube ") + label + "...");
      return;
    }

    if (!has_tool_exe("yt-dlp.exe")) {
      set_log_visible(true);
      set_status("yt-dlp.exe is required for browser cookies. Run build_vs2026.bat or use cookies.txt.");
      MessageBoxA(
        hwnd,
        "yt-dlp.exe was not found next to tubez.exe.\r\n\r\n"
        "For Browser Cookies login, place yt-dlp.exe in the same folder as tubez.exe "
        "(or switch to Netscape cookies.txt in Sign In).",
        "yt-dlp.exe Needed",
        MB_OK | MB_ICONINFORMATION
      );
      return;
    }

    std::vector<std::string> args = {
      resolve_tool_exe("yt-dlp.exe"), "--flat-playlist", "--no-warnings", "--ignore-errors"
    };
    args.push_back("--force-ipv4");
    append_auth_args(args, false);
    args.push_back("--playlist-end");
    args.push_back("50");
    args.push_back("--print");
    args.push_back("%(id)s|||%(duration_string)s|||%(channel)s|||%(title)s");
    args.push_back(ytdlp_target);

    start_ytdlp_list(args, false, std::string("Loading YouTube ") + label + "...");
  }

  void load_purchased_library() {
    load_library_feed(
      "Purchased Library",
      "https://www.youtube.com/feed/storefront?bp=ogUCKAI%3D",
      "https://www.youtube.com/feed/storefront?bp=ogUCKAI%3D"
    );
  }

  void stop_mpv(bool hide_video = true) {
    if (ytdlp_pi.hProcess) {
      TerminateProcess(ytdlp_pi.hProcess, 0);
      WaitForSingleObject(ytdlp_pi.hProcess, 400);
      close_handle_safe(ytdlp_pi.hProcess);
      close_handle_safe(ytdlp_pi.hThread);
    }
    if (mpv_pi.hProcess) {
      TerminateProcess(mpv_pi.hProcess, 0);
      WaitForSingleObject(mpv_pi.hProcess, 400);
      close_handle_safe(mpv_pi.hProcess);
      close_handle_safe(mpv_pi.hThread);
    }
    close_handle_safe(mpv_log_pipe);
    mpv_log_partial.clear();
    if (hide_video && is_fullscreen) {
      set_fullscreen(false);
    }
    if (hVideoHost && video_visible) {
      InvalidateRect(hVideoHost, nullptr, TRUE);
    }
    update_ram_bar();
  }

  bool send_mpv_ipc(const std::string &json_cmd) {
    if (!mpv_pi.hProcess) return false;
    HANDLE hPipe = CreateFileA(
      "\\\\.\\pipe\\tubez_mpv",
      GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr
    );
    if (hPipe == INVALID_HANDLE_VALUE) return false;
    std::string line = json_cmd + "\n";
    DWORD written = 0;
    BOOL ok = WriteFile(hPipe, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(hPipe);
    return ok != FALSE;
  }

  void toggle_pause_mpv() {
    if (mpv_pi.hProcess) {
      if (send_mpv_ipc("{\"command\":[\"cycle\",\"pause\"]}")) {
        set_status("Toggled Play / Pause in mpv.");
      }
    } else {
      launch_mpv(false);
    }
  }

  void seek_mpv_relative(int seconds) {
    if (!mpv_pi.hProcess) {
      set_status("Start playback first to rewind or fast-forward.");
      return;
    }
    std::string cmd = "{\"command\":[\"seek\"," + std::to_string(seconds) + ",\"relative\"]}";
    if (send_mpv_ipc(cmd)) {
      set_status(seconds < 0 ? "Rewound 10 seconds." : "Fast-forwarded 10 seconds.");
    }
  }

  void launch_mpv(bool force_audio) {
    int sel = static_cast<int>(SendMessageA(hListView, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED));
    if (sel < 0 || static_cast<size_t>(sel) >= results.size()) {
      set_status("Select a video from the list first.");
      return;
    }
    const VideoItem item = results[static_cast<size_t>(sel)];
    int q_idx = force_audio ? 7 : static_cast<int>(SendMessageA(hQualityCombo, CB_GETCURSEL, 0, 0));
    if (q_idx < 0) q_idx = 1;
    /* [GPU OPTION DISABLED]
    int q_idx = force_audio ? 7 : selected_quality_code();
    if (!gpu_hi_res && q_idx >= 4 && q_idx <= 6) {
      q_idx = 3; // Enforce <=1080p unless GPU mode is enabled
    }
    */
    stop_mpv(q_idx == 7 || !embed_video);

    if (!has_tool_exe("mpv.exe") || !has_tool_exe("yt-dlp.exe")) {
      set_video_visible(false);
      std::string missing;
      if (!has_tool_exe("yt-dlp.exe")) missing += "yt-dlp.exe ";
      if (!has_tool_exe("mpv.exe")) missing += "mpv.exe";
      std::string msg =
        "Playback helper not found beside tubez.exe: " + missing + "\r\n\r\n"
        "Place portable mpv.exe and yt-dlp.exe in:\r\n" + get_exe_dir() +
        "\r\n\r\nOpen this video in your default browser right now instead?";
      if (MessageBoxA(hwnd, msg.c_str(), "Playback Helper Missing", MB_YESNO | MB_ICONQUESTION) == IDYES) {
        if (is_valid_yt_id(item.id)) {
          std::string url = "https://www.youtube.com/watch?v=" + item.id;
          ShellExecuteA(hwnd, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
      }
      set_status("Missing playback helper (" + missing + ") - place beside tubez.exe.");
      return;
    }

    last_item = item;
    last_q_idx = q_idx;
    saw_http_403 = false;
    saw_drm_error = false;
    saw_format_or_cookie_err = false;
    tried_pipe_fallback = false;
    tried_no_cookie_fallback = false;
    // Use cookies automatically for Purchased/Library OR verified cookies.txt; avoid partial unauthenticated browser cookies on public search
    bool use_cookies = showing_purchased || (auth_mode == 2 && file_exists(cookies_txt_path));
    launch_mpv_ytdl_hook(item, q_idx, use_cookies);
  }

  void launch_mpv_pipe(const VideoItem &item, int q_idx, bool use_cookies) {
    last_used_cookies = use_cookies;
    std::string url = "https://www.youtube.com/watch?v=" + item.id;
    const char *h_str = (q_idx == 0) ? "360" : (q_idx == 1) ? "480" : (q_idx == 2) ? "720" :
                        (q_idx == 3) ? "1080" : (q_idx == 4) ? "1440" : "2160";
    std::string pipe_fmt = (q_idx == 7)
      ? "bestaudio[ext=m4a]/bestaudio/best"
      : (q_idx == 6)
        ? "best/bestvideo+bestaudio/bestvideo"
        : (q_idx >= 4)
          ? (std::string("best[height<=") + h_str + "]/18/best/bestvideo[height<=" + h_str + "]/bestvideo")
          : (std::string("best[height<=") + h_str + "][vcodec^=avc1]/best[height<=" + h_str + "]/18/best/bestvideo[height<=" + h_str + "]/bestvideo");

    std::vector<std::string> ytdlp_args = {
      resolve_tool_exe("yt-dlp.exe"), "--no-part", "--no-progress", "--no-warnings",
      "--remote-components", "ejs:github"
    };
    if (has_tool_exe("deno.exe")) {
      ytdlp_args.push_back("--js-runtimes");
      ytdlp_args.push_back("deno");
    }
    ytdlp_args.push_back("--force-ipv4");
    if (use_cookies) append_auth_args(ytdlp_args, false);
    ytdlp_args.push_back("-f");
    ytdlp_args.push_back(pipe_fmt);
    ytdlp_args.push_back("-o");
    ytdlp_args.push_back("-");
    ytdlp_args.push_back(url);

    // [GPU OPTION DISABLED] int cache_mib = (gpu_hi_res && q_idx >= 4 && q_idx <= 6 && 24 < 48) ? 48 : 24;
    std::vector<std::string> mpv_args = {
      resolve_tool_exe("mpv.exe"), "--no-ytdl", "--terminal=yes",
      "--msg-level=all=status,vo=v,vd=v",
      "--force-media-title=" + item.title,
      "--input-ipc-server=\\\\.\\pipe\\tubez_mpv",
      "--osc=yes",
      "--osd-level=1",
      "--script-opts-append=osc-visibility=always,osc-layout=bottombar,osc-seekbarstyle=bar,osc-timetotal=yes",
      "--cache=yes",
      "--demuxer-max-bytes=24MiB",
      "--demuxer-max-back-bytes=8MiB"
    };
    if (q_idx == 7) {
      mpv_args.push_back("--no-video");
      mpv_args.push_back("--force-window=no");
      if (hVideoHost && video_visible) InvalidateRect(hVideoHost, nullptr, TRUE);
    } else {
      if (embed_video && hVideoHost) {
        set_video_visible(true);
        mpv_args.push_back("--wid=" + std::to_string(reinterpret_cast<uintptr_t>(hVideoHost)));
        mpv_args.push_back("--no-window-dragging");
      } else {
        set_video_visible(false);
      }
      mpv_args.push_back("--keepaspect=yes");
      mpv_args.push_back("--video-unscaled=no");
      mpv_args.push_back("--force-window=immediate");
      /* [GPU OPTION DISABLED]
      if (gpu_hi_res) {
        mpv_args.push_back("--vo=gpu,direct3d,sdl");
        mpv_args.push_back("--gpu-api=d3d11");
        mpv_args.push_back("--profile=fast");
        mpv_args.push_back("--hwdec=auto-safe");
      } else {
        mpv_args.push_back("--hwdec=no");
      }
      */
      mpv_args.push_back("--vo=gpu,direct3d,sdl");
      mpv_args.push_back("--gpu-api=d3d11");
      mpv_args.push_back("--profile=fast");
      mpv_args.push_back("--hwdec=auto-safe");
    }
    mpv_args.push_back("-");

    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE stream_r = nullptr, stream_w = nullptr;
    HANDLE log_r = nullptr, log_w = nullptr;
    if (!CreatePipe(&stream_r, &stream_w, &sa, 65536) || !CreatePipe(&log_r, &log_w, &sa, 0)) {
      set_status("Failed to create Win32 stream/log pipes.");
      return;
    }
    SetHandleInformation(log_r, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA ysi = {};
    ysi.cb = sizeof(ysi);
    ysi.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    ysi.wShowWindow = SW_HIDE;
    ysi.hStdOutput = stream_w;
    ysi.hStdError = log_w;

    std::string ycmd = join_win_cmdline(ytdlp_args);
    std::vector<char> ybuf(ycmd.begin(), ycmd.end());
    ybuf.push_back('\0');

    STARTUPINFOA msi = {};
    msi.cb = sizeof(msi);
    msi.dwFlags = STARTF_USESTDHANDLES;
    msi.hStdInput = stream_r;
    msi.hStdOutput = log_w;
    msi.hStdError = log_w;

    std::string mcmd = join_win_cmdline(mpv_args);
    std::vector<char> mbuf(mcmd.begin(), mcmd.end());
    mbuf.push_back('\0');

    append_log("[pipe] " + ycmd + " | " + mcmd);

    BOOL ok_y = CreateProcessA(nullptr, ybuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &ysi, &ytdlp_pi);
    BOOL ok_m = CreateProcessA(nullptr, mbuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &msi, &mpv_pi);
    CloseHandle(stream_r);
    CloseHandle(stream_w);
    CloseHandle(log_w);

    if (ok_y && ok_m) {
      mpv_log_pipe = log_r;
      set_status(std::string(q_idx == 7 ? "Audio (pipe): " : "Playing (pipe): ") + item.title);
      update_ram_bar();
    } else {
      CloseHandle(log_r);
      stop_mpv();
      set_status("Failed to launch yt-dlp.exe | mpv.exe (check both binaries exist).");
      set_log_visible(true);
    }
  }

  void launch_mpv_ytdl_hook(const VideoItem &item, int q_idx, bool use_cookies) {
    last_used_cookies = use_cookies;
    std::string url = "https://www.youtube.com/watch?v=" + item.id;
    const char *h_str = (q_idx == 0) ? "360" : (q_idx == 1) ? "480" : (q_idx == 2) ? "720" :
                        (q_idx == 3) ? "1080" : (q_idx == 4) ? "1440" : "2160";
    std::string fmt = (q_idx == 7)
      ? "bestaudio[ext=m4a]/bestaudio/best"
      : (q_idx == 6)
        ? "bestvideo+bestaudio/best"
        : (q_idx >= 4)
          ? (std::string("bestvideo[height<=") + h_str + "]+bestaudio/best[height<=" + h_str + "]/best")
          : (std::string("bestvideo[height<=") + h_str + "][vcodec^=avc1]+bestaudio[acodec^=mp4a]/bestvideo[height<=" + h_str + "]+bestaudio/best[height<=" + h_str + "]/best");

    // [GPU OPTION DISABLED] int cache_mib = (gpu_hi_res && q_idx >= 4 && q_idx <= 6 && 24 < 48) ? 48 : 24;
    std::vector<std::string> args = {
      resolve_tool_exe("mpv.exe"), "--terminal=yes",
      "--msg-level=all=status,ytdl_hook=v,vo=v,vd=v",
      "--force-media-title=" + item.title,
      "--input-ipc-server=\\\\.\\pipe\\tubez_mpv",
      "--osc=yes",
      "--osd-level=1",
      "--script-opts=ytdl_hook-ytdl_path=" + resolve_tool_exe("yt-dlp.exe"),
      "--script-opts-append=osc-visibility=always,osc-layout=bottombar,osc-seekbarstyle=bar,osc-timetotal=yes",
      "--ytdl-raw-options-append=remote-components=ejs:github",
      "--ytdl-format=" + fmt,
      "--cache=yes",
      "--demuxer-max-bytes=24MiB",
      "--demuxer-max-back-bytes=8MiB"
    };
    if (has_tool_exe("deno.exe")) {
      args.push_back("--ytdl-raw-options-append=js-runtimes=deno");
    }
    args.push_back("--ytdl-raw-options-append=force-ipv4=");
    if (use_cookies) append_auth_args(args, true);
    if (q_idx == 7) {
      args.push_back("--no-video");
      args.push_back("--force-window=no");
      if (hVideoHost && video_visible) InvalidateRect(hVideoHost, nullptr, TRUE);
    } else {
      if (embed_video && hVideoHost) {
        set_video_visible(true);
        args.push_back("--wid=" + std::to_string(reinterpret_cast<uintptr_t>(hVideoHost)));
        args.push_back("--no-window-dragging");
      } else {
        set_video_visible(false);
      }
      args.push_back("--keepaspect=yes");
      args.push_back("--video-unscaled=no");
      args.push_back("--force-window=immediate");
      /* [GPU OPTION DISABLED]
      if (gpu_hi_res) {
        args.push_back("--vo=gpu,direct3d,sdl");
        args.push_back("--gpu-api=d3d11");
        args.push_back("--profile=fast");
        args.push_back("--hwdec=auto-safe");
      } else {
        args.push_back("--hwdec=no");
      }
      */
      args.push_back("--vo=gpu,direct3d,sdl");
      args.push_back("--gpu-api=d3d11");
      args.push_back("--profile=fast");
      args.push_back("--hwdec=auto-safe");
    }
    args.push_back(url);

    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE log_r = nullptr, log_w = nullptr;
    if (!CreatePipe(&log_r, &log_w, &sa, 0)) return;
    SetHandleInformation(log_r, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = log_w;
    si.hStdError = log_w;

    std::string cmd = join_win_cmdline(args);
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    append_log("[exec] " + cmd);

    BOOL ok = CreateProcessA(nullptr, buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &mpv_pi);
    CloseHandle(log_w);
    if (ok) {
      mpv_log_pipe = log_r;
      set_status(std::string(q_idx == 7 ? "Audio: " : "Playing: ") + item.title);
      update_ram_bar();
    } else {
      CloseHandle(log_r);
      set_status("Failed to launch mpv.exe.");
      set_log_visible(true);
    }
  }

  void add_listview_row(const VideoItem &item) {
    int idx = static_cast<int>(results.size()) - 1;
    LVITEMA lvi = {};
    lvi.mask = LVIF_TEXT;
    lvi.iItem = idx;
    lvi.iSubItem = 0;
    lvi.pszText = const_cast<char *>(item.title.c_str());
    SendMessageA(hListView, LVM_INSERTITEMA, 0, reinterpret_cast<LPARAM>(&lvi));

    LVITEMA sub1 = {};
    sub1.iSubItem = 1;
    sub1.pszText = const_cast<char *>(item.duration.c_str());
    SendMessageA(hListView, LVM_SETITEMTEXTA, idx, reinterpret_cast<LPARAM>(&sub1));

    LVITEMA sub2 = {};
    sub2.iSubItem = 2;
    sub2.pszText = const_cast<char *>(item.channel.c_str());
    SendMessageA(hListView, LVM_SETITEMTEXTA, idx, reinterpret_cast<LPARAM>(&sub2));

    if (idx == 0) {
      LVITEMA sel = {};
      sel.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
      sel.state = LVIS_SELECTED | LVIS_FOCUSED;
      SendMessageA(hListView, LVM_SETITEMSTATE, 0, reinterpret_cast<LPARAM>(&sel));
    }
  }

  void handle_search_line(const std::string &line) {
    if (line.empty()) return;
    VideoItem item;
    if (parse_tsv_line(line, item)) {
      if (seen_ids.insert(item.id).second) {
        results.push_back(item);
        add_listview_row(item);
      }
    } else {
      append_log("[yt-dlp] " + line);
      if (line.find("ERROR:") != std::string::npos || line.find("DPAPI") != std::string::npos ||
          line.find("Could not copy") != std::string::npos) {
        last_search_error = line;
      }
    }
  }

  void drain_search_pipe() {
    if (!search_read_pipe) return;
    DWORD avail = 0;
    char buf[1024];
    while (PeekNamedPipe(search_read_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
      DWORD got = 0;
      if (ReadFile(search_read_pipe, buf, sizeof(buf), &got, nullptr) && got > 0) {
        search_partial.append(buf, got);
        size_t pos;
        while ((pos = search_partial.find('\n')) != std::string::npos) {
          std::string line = search_partial.substr(0, pos);
          search_partial.erase(0, pos + 1);
          if (!line.empty() && line.back() == '\r') line.pop_back();
          handle_search_line(line);
        }
      } else break;
    }
  }

  void poll_pipes() {
    if (search_read_pipe) {
      drain_search_pipe();
      if (search_pi.hProcess && WaitForSingleObject(search_pi.hProcess, 0) == WAIT_OBJECT_0) {
        drain_search_pipe();
        if (!search_partial.empty()) {
          if (search_partial.back() == '\r') search_partial.pop_back();
          handle_search_line(search_partial);
          search_partial.clear();
        }
        DWORD exit_code = 0;
        GetExitCodeProcess(search_pi.hProcess, &exit_code);
        close_handle_safe(search_pi.hProcess);
        close_handle_safe(search_pi.hThread);
        close_handle_safe(search_read_pipe);
        loaded_end = pending_end;
        SetWindowTextA(hSearchBtn, "Search");
        if (!showing_purchased && !results.empty()) EnableWindow(hMoreBtn, TRUE);
        update_ram_bar();
        if ((exit_code != 0 || results.empty()) && !last_search_error.empty()) {
          set_log_visible(true);
          set_status("YouTube error: " + last_search_error);
        } else if (last_search_was_append && results.size() > append_before_count) {
          size_t added = results.size() - append_before_count;
          SendMessageA(hListView, LVM_ENSUREVISIBLE, static_cast<WPARAM>(results.size() - 1), FALSE);
          SendMessageA(hListView, LVM_ENSUREVISIBLE, static_cast<WPARAM>(append_before_count), FALSE);
          set_status("Added " + std::to_string(added) + " more results (" + std::to_string(results.size()) + " total).");
        } else {
          set_status(std::to_string(results.size()) + (showing_purchased ? " purchased/library videos loaded." : " results loaded."));
        }
      }
    }

    if (mpv_pi.hProcess && video_visible && hVideoHost) {
      sync_video_host_children(hVideoHost);
    }

    if (mpv_log_pipe) {
      DWORD avail = 0;
      char buf[1024];
      while (PeekNamedPipe(mpv_log_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        DWORD got = 0;
        if (ReadFile(mpv_log_pipe, buf, sizeof(buf), &got, nullptr) && got > 0) {
          mpv_log_partial.append(buf, got);
          size_t pos;
          while ((pos = mpv_log_partial.find_first_of("\r\n")) != std::string::npos) {
            std::string line = mpv_log_partial.substr(0, pos);
            mpv_log_partial.erase(0, pos + 1);
            if (!line.empty()) {
              if (line.find("HTTP error 403") != std::string::npos || line.find("403 Forbidden") != std::string::npos) {
                saw_http_403 = true;
              }
              if (line.find("DRM protected") != std::string::npos || line.find("is DRM") != std::string::npos) {
                saw_drm_error = true;
              }
              if (line.find("Requested format is not available") != std::string::npos ||
                  line.find("DPAPI") != std::string::npos ||
                  line.find("Could not copy") != std::string::npos) {
                saw_format_or_cookie_err = true;
              }
              append_log("[mpv] " + line);
            }
          }
        } else break;
      }
      if (mpv_pi.hProcess && WaitForSingleObject(mpv_pi.hProcess, 0) == WAIT_OBJECT_0) {
        DWORD exit_code = 0;
        GetExitCodeProcess(mpv_pi.hProcess, &exit_code);
        stop_mpv();
        if (exit_code != 0) {
          if (saw_drm_error && !last_item.id.empty()) {
            set_log_visible(true);
            int choice = MessageBoxA(
              hwnd,
              "This purchased movie uses Widevine DRM encryption, which mpv cannot decrypt directly.\r\n"
              "Open this video in your default browser to play with DRM?",
              "tubez - Widevine DRM Notice",
              MB_YESNO | MB_ICONINFORMATION
            );
            if (choice == IDYES) {
              bool safe_id = !last_item.id.empty() && last_item.id.size() <= 32;
              for (char ch : last_item.id) {
                if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                      (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
                  safe_id = false;
                  break;
                }
              }
              if (safe_id) {
                std::string url = "https://www.youtube.com/watch?v=" + last_item.id;
                ShellExecuteA(hwnd, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
              }
            }
            set_status("DRM-protected title - opened fallback prompt.");
          } else if (last_used_cookies && !showing_purchased && !tried_no_cookie_fallback && !last_item.id.empty()) {
            tried_no_cookie_fallback = true;
            saw_format_or_cookie_err = false;
            append_log("[tubez] Retrying public video without browser cookies...");
            launch_mpv_ytdl_hook(last_item, last_q_idx, false);
          } else if ((saw_http_403 || saw_format_or_cookie_err) && !tried_pipe_fallback && !last_item.id.empty()) {
            tried_pipe_fallback = true;
            saw_http_403 = false;
            saw_format_or_cookie_err = false;
            append_log("[tubez] Retrying via yt-dlp Pipe fallback...");
            launch_mpv_pipe(last_item, last_q_idx, last_used_cookies);
          } else {
            set_log_visible(true);
            set_status("mpv exited with code " + std::to_string(exit_code) + " - see Debug Log.");
          }
        } else {
          set_status("Playback finished.");
        }
      }
    }
  }

  void create_controls(HWND parent) {
    hwnd = parent;
    hUiFont = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
      ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
      DEFAULT_PITCH | FF_SWISS, "MS Sans Serif");
    hMonoFont = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
      ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
      FIXED_PITCH | FF_MODERN, "Courier New");
    hBlackBrush = CreateSolidBrush(RGB(0, 0, 0));

    auto make = [&](DWORD ex, const char *cls, const char *txt, DWORD style, int id, HFONT font) -> HWND {
      HWND c = CreateWindowExA(ex, cls, txt, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style,
        0, 0, 100, 22, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
      SendMessageA(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
      return c;
    };

    // Classic Win95 menu bar
    hMainMenu = CreateMenu();
    HMENU hFile = CreatePopupMenu();
    AppendMenuA(hFile, MF_STRING, IDM_FILE_SEARCH, "&Search YouTube");
    AppendMenuA(hFile, MF_STRING, IDM_FILE_NEXT10, "Show &Next +10 Results");
    AppendMenuA(hFile, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hFile, MF_STRING, IDM_FILE_EXIT, "E&xit");
    AppendMenuA(hMainMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hFile), "&File");

    HMENU hAcct = CreatePopupMenu();
    AppendMenuA(hAcct, MF_STRING, IDM_ACCT_SIGNIN, "YouTube &Sign-In && Cookies...");
    AppendMenuA(hMainMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hAcct), "&Account");

    HMENU hPurch = CreatePopupMenu();
    AppendMenuA(hPurch, MF_STRING, IDM_PURCH_LOAD, "Load &Purchased Library");
    AppendMenuA(hPurch, MF_STRING, IDM_PURCH_WL, "&Watch Later");
    AppendMenuA(hPurch, MF_STRING, IDM_PURCH_LIKED, "&Liked Videos");
    AppendMenuA(hMainMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hPurch), "&Purchased");

    hMediaMenu = CreatePopupMenu();
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_PLAY, "&Play Selected (mpv)");
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_PAUSE, "Play / &Pause");
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_REW, "&Rewind 10s");
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_FWD, "&Fast Forward 10s");
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_FULL, "Toggle &Fullscreen (F11)");
    AppendMenuA(hMediaMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(hMediaMenu, MF_STRING | MF_CHECKED, IDM_MEDIA_EMBED, "&Embed Video in Window");
    AppendMenuA(hMediaMenu, MF_STRING | MF_CHECKED, IDM_MEDIA_RESULTS, "Show &Results Pane");
    // [GPU OPTION DISABLED] AppendMenuA(hMediaMenu, MF_STRING | (gpu_hi_res ? MF_CHECKED : MF_UNCHECKED), IDM_MEDIA_GPU, "Enable &GPU (>1080p 2K/4K)");
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_AUDIO, "&Audio Only");
    AppendMenuA(hMediaMenu, MF_STRING, IDM_MEDIA_STOP, "&Stop Playback");
    AppendMenuA(hMainMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hMediaMenu), "&Media");

    HMENU hHelp = CreatePopupMenu();
    AppendMenuA(hHelp, MF_STRING, IDM_HELP_ABOUT, "&About tubez...");
    AppendMenuA(hMainMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hHelp), "&Help");
    SetMenu(parent, hMainMenu);

    hSearchEdit = make(WS_EX_CLIENTEDGE, "EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, ID_SEARCH_EDIT, hUiFont);
    hSearchBtn = make(0, "BUTTON", "Search", BS_DEFPUSHBUTTON | WS_TABSTOP, ID_SEARCH_BTN, hUiFont);
    hPurchasedBtn = make(0, "BUTTON", "Purchased", BS_PUSHBUTTON | WS_TABSTOP, ID_PURCHASED_BTN, hUiFont);
    hAccountBtn = make(0, "BUTTON", "Sign In", BS_PUSHBUTTON | WS_TABSTOP, ID_ACCOUNT_BTN, hUiFont);

    hVideoHost = CreateWindowExA(
      WS_EX_CLIENTEDGE, "TubezVideoHost", "",
      WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
      0, 0, 100, 100, parent,
      reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_VIDEO_HOST)), hInst, nullptr
    );
    SetWindowLongPtrA(hVideoHost, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    hListView = make(WS_EX_CLIENTEDGE, WC_LISTVIEWA, "",
      LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, ID_LISTVIEW, hUiFont);
    SendMessageA(hListView, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

    auto add_col = [&](int idx, const char *name, int width) {
      LVCOLUMNA col = {};
      col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
      col.pszText = const_cast<char *>(name);
      col.cx = width;
      col.iSubItem = idx;
      SendMessageA(hListView, LVM_INSERTCOLUMNA, idx, reinterpret_cast<LPARAM>(&col));
    };
    add_col(0, "Search Results (Double-click to play)", 180);
    add_col(1, "Len", 48);
    add_col(2, "Channel", 94);

    hLogEdit = make(WS_EX_CLIENTEDGE, "EDIT", "",
      ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL, ID_LOG_EDIT, hMonoFont);
    ShowWindow(hLogEdit, SW_HIDE);

    hQualityCombo = make(0, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, ID_QUALITY_COMBO, hUiFont);
    // [GPU OPTION DISABLED] populate_quality_combo(1);
    const char *qualities[] = {
      "360p H.264", "480p H.264", "720p H.264", "1080p Full HD",
      "1440p 2K", "2160p 4K", "Best Available", "Audio Only"
    };
    for (const char *q : qualities) {
      SendMessageA(hQualityCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(q));
    }
    SendMessageA(hQualityCombo, CB_SETCURSEL, 1, 0);

    hPlayBtn = make(0, "BUTTON", "Play", BS_PUSHBUTTON | WS_TABSTOP, ID_PLAY_BTN, hUiFont);
    hPauseBtn = make(0, "BUTTON", "Pause", BS_PUSHBUTTON | WS_TABSTOP, ID_PAUSE_BTN, hUiFont);
    hRewBtn = make(0, "BUTTON", "<<10s", BS_PUSHBUTTON | WS_TABSTOP, ID_REW_BTN, hUiFont);
    hFwdBtn = make(0, "BUTTON", "10s>>", BS_PUSHBUTTON | WS_TABSTOP, ID_FWD_BTN, hUiFont);
    hStopBtn = make(0, "BUTTON", "Stop", BS_PUSHBUTTON | WS_TABSTOP, ID_STOP_BTN, hUiFont);
    hFullBtn = make(0, "BUTTON", "Full", BS_PUSHBUTTON | WS_TABSTOP, ID_FULL_BTN, hUiFont);
    hAudioBtn = make(0, "BUTTON", "Audio", BS_PUSHBUTTON | WS_TABSTOP, ID_AUDIO_BTN, hUiFont);
    hMoreBtn = make(0, "BUTTON", "Next +10", BS_PUSHBUTTON | WS_TABSTOP, ID_MORE_BTN, hUiFont);
    EnableWindow(hMoreBtn, FALSE);
    // [GPU OPTION DISABLED] hGpuBtn = make(0, "BUTTON", gpu_hi_res ? "GPU: On" : "GPU: Off", BS_PUSHBUTTON | WS_TABSTOP, ID_GPU_BTN, hUiFont);
    hDebugBtn = make(0, "BUTTON", "Debug", BS_PUSHBUTTON | WS_TABSTOP, ID_DEBUG_BTN, hUiFont);

    hStatusLeft = make(WS_EX_STATICEDGE, "STATIC", " Ready.", SS_LEFT | SS_CENTERIMAGE, ID_STATUS_LEFT, hUiFont);
    hStatusRam = make(WS_EX_STATICEDGE, "STATIC", "RAM: 2.5 MB (1p/<400)", SS_CENTER | SS_CENTERIMAGE, ID_STATUS_RAM, hUiFont);

    apply_authentic_win95_chrome(parent);
    // [GPU OPTION DISABLED] update_gpu_ui();
    update_account_label();
    update_ram_bar();
    SetTimer(parent, TIMER_POLL_PIPES, 50, nullptr);
    SetTimer(parent, TIMER_RAM_TICK, 1500, nullptr);
    SetFocus(hSearchEdit);
  }
};

static LRESULT CALLBACK video_host_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto *app = reinterpret_cast<Win95YtxApp *>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_SIZE:
    case WM_WINDOWPOSCHANGED:
      sync_video_host_children(hwnd);
      if (msg == WM_SIZE) return 0;
      break;
    case WM_LBUTTONDBLCLK: {
      HWND parent = GetParent(hwnd);
      if (parent) PostMessageA(parent, WM_COMMAND, MAKEWPARAM(ID_FULL_BTN, 0), 0);
      return 0;
    }
    case WM_ERASEBKGND: {
      HDC hdc = reinterpret_cast<HDC>(wp);
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
      return 1;
    }
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      bool mpv_video_running = (app && app->mpv_pi.hProcess != nullptr && app->last_q_idx != 7);
      if (!mpv_video_running) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetBkMode(hdc, TRANSPARENT);
        HFONT oldFont = (app && app->hUiFont) ? reinterpret_cast<HFONT>(SelectObject(hdc, app->hUiFont)) : nullptr;
        int cy = (rc.top + rc.bottom) / 2;
        RECT r1 = { rc.left + 16, cy - 22, rc.right - 16, cy - 2 };
        RECT r2 = { rc.left + 16, cy + 2, rc.right - 16, cy + 22 };
        SetTextColor(hdc, RGB(192, 192, 192));
        const char *headline = (app && app->mpv_pi.hProcess && app->last_q_idx == 7)
          ? "Audio Only Playback Active"
          : "tubez Video Screen (mpv --wid)";
        DrawTextA(hdc, headline, -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SetTextColor(hdc, RGB(128, 128, 128));
        const char *sub = (app && app->mpv_pi.hProcess && app->last_q_idx == 7)
          ? "Use Play / Pause / <<10s / 10s>> / Stop below."
          : "Double-click a result on the right to play  |  F11 for Fullscreen";
        DrawTextA(hdc, sub, -1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (oldFont) SelectObject(hdc, oldFont);
      }
      EndPaint(hwnd, &ps);
      return 0;
    }
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto *app = reinterpret_cast<Win95YtxApp *>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_CREATE: {
      auto *cs = reinterpret_cast<CREATESTRUCTA *>(lp);
      app = reinterpret_cast<Win95YtxApp *>(cs->lpCreateParams);
      app->hInst = cs->hInstance;
      SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
      app->create_controls(hwnd);
      return 0;
    }
    case WM_GETMINMAXINFO: {
      if (app && !app->is_fullscreen) {
        auto *mmi = reinterpret_cast<MINMAXINFO *>(lp);
        RECT minRc = { 0, 0, 580, 340 };
        DWORD st = static_cast<DWORD>(GetWindowLongA(hwnd, GWL_STYLE));
        if (!st) st = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        AdjustWindowRect(&minRc, st, TRUE);
        mmi->ptMinTrackSize.x = minRc.right - minRc.left;
        mmi->ptMinTrackSize.y = minRc.bottom - minRc.top;
        return 0;
      }
      break;
    }
    case WM_SIZE:
      if (app && wp != SIZE_MINIMIZED) {
        app->layout(LOWORD(lp), HIWORD(lp));
      }
      return 0;
    case WM_EXITSIZEMOVE:
      if (app) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        app->layout(rc.right - rc.left, rc.bottom - rc.top);
        if (app->hVideoHost && app->video_visible) {
          sync_video_host_children(app->hVideoHost);
        }
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
      }
      return 0;
    case WM_SETCURSOR:
      if (app && LOWORD(lp) == HTCLIENT && !app->is_fullscreen &&
          app->splitter_rect.right > app->splitter_rect.left) {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        if (pt.x >= app->splitter_rect.left - 2 && pt.x <= app->splitter_rect.right + 2 &&
            pt.y >= app->splitter_rect.top && pt.y <= app->splitter_rect.bottom) {
          SetCursor(LoadCursorA(nullptr, IDC_SIZEWE));
          return TRUE;
        }
      }
      break;
    case WM_LBUTTONDOWN:
      if (app && !app->is_fullscreen && app->splitter_rect.right > app->splitter_rect.left) {
        int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
        int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
        if (x >= app->splitter_rect.left - 2 && x <= app->splitter_rect.right + 2 &&
            y >= app->splitter_rect.top && y <= app->splitter_rect.bottom) {
          app->dragging_splitter = true;
          SetCapture(hwnd);
          SetCursor(LoadCursorA(nullptr, IDC_SIZEWE));
          return 0;
        }
      }
      break;
    case WM_MOUSEMOVE:
      if (app && app->dragging_splitter) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        int W = rc.right - rc.left;
        int bodyW = W - 24;
        if (bodyW > 200) {
          int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
          int pct = ((x - 8) * 100) / bodyW;
          if (pct < 35) pct = 35;
          if (pct > 82) pct = 82;
          if (pct != app->split_pct) {
            app->split_pct = pct;
            app->layout(W, rc.bottom - rc.top);
          }
        }
        return 0;
      }
      break;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
      if (app && app->dragging_splitter) {
        app->dragging_splitter = false;
        if (msg == WM_LBUTTONUP) ReleaseCapture();
        return 0;
      }
      break;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      if (app && !app->is_fullscreen && app->splitter_rect.right > app->splitter_rect.left) {
        RECT sr = app->splitter_rect;
        int midX = (sr.left + sr.right) / 2;
        int midY = (sr.top + sr.bottom) / 2;
        HPEN hLight = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DHILIGHT));
        HPEN hDark = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DSHADOW));
        HPEN oldPen = reinterpret_cast<HPEN>(SelectObject(hdc, hLight));
        MoveToEx(hdc, midX - 1, midY - 18, nullptr);
        LineTo(hdc, midX - 1, midY + 18);
        SelectObject(hdc, hDark);
        MoveToEx(hdc, midX, midY - 18, nullptr);
        LineTo(hdc, midX, midY + 18);
        SelectObject(hdc, oldPen);
        DeleteObject(hLight);
        DeleteObject(hDark);
      }
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_TIMER:
      if (app) {
        if (wp == TIMER_POLL_PIPES) app->poll_pipes();
        else if (wp == TIMER_RAM_TICK) app->update_ram_bar();
      }
      return 0;
    case WM_CTLCOLORSTATIC:
      if (app && reinterpret_cast<HWND>(lp) == app->hLogEdit) {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetTextColor(hdc, RGB(192, 255, 192));
        SetBkColor(hdc, RGB(0, 0, 0));
        return reinterpret_cast<LRESULT>(app->hBlackBrush);
      }
      break;
    case WM_NOTIFY: {
      if (app) {
        auto *nm = reinterpret_cast<NMHDR *>(lp);
        if (nm && nm->idFrom == ID_LISTVIEW && nm->code == NM_DBLCLK) {
          app->launch_mpv(false);
        }
      }
      break;
    }
    case WM_APP_SEARCH_DONE:
      if (app) app->on_net_search_done(reinterpret_cast<NetSearchPayload *>(lp));
      else delete reinterpret_cast<NetSearchPayload *>(lp);
      return 0;
    case WM_COMMAND: {
      if (!app) break;
      switch (LOWORD(wp)) {
        case IDOK:
        case ID_SEARCH_BTN:
        case IDM_FILE_SEARCH:
          if (app->is_searching()) app->stop_search();
          else app->start_search(false);
          break;
        case ID_PURCHASED_BTN:
        case IDM_PURCH_LOAD:
          app->load_purchased_library();
          break;
        case IDM_PURCH_WL:
          app->load_library_feed("Watch Later", ":ytwatchlater", "https://www.youtube.com/playlist?list=WL");
          break;
        case IDM_PURCH_LIKED:
          app->load_library_feed("Liked Videos", ":ytliked", "https://www.youtube.com/playlist?list=LL");
          break;
        case ID_ACCOUNT_BTN:
        case IDM_ACCT_SIGNIN:
          app->open_account_dialog();
          break;
        case ID_PLAY_BTN:
        case IDM_MEDIA_PLAY:
          app->launch_mpv(false);
          break;
        case ID_PAUSE_BTN:
        case IDM_MEDIA_PAUSE:
          app->toggle_pause_mpv();
          break;
        case ID_REW_BTN:
        case IDM_MEDIA_REW:
          app->seek_mpv_relative(-10);
          break;
        case ID_FWD_BTN:
        case IDM_MEDIA_FWD:
          app->seek_mpv_relative(10);
          break;
        case ID_AUDIO_BTN:
        case IDM_MEDIA_AUDIO:
          app->launch_mpv(true);
          break;
        case ID_STOP_BTN:
        case IDM_MEDIA_STOP:
          app->stop_mpv();
          app->set_status("Stopped mpv playback.");
          break;
        case ID_FULL_BTN:
        case IDM_MEDIA_FULL:
          app->set_fullscreen(!app->is_fullscreen);
          break;
        case IDM_MEDIA_EMBED:
          app->toggle_embed_video();
          break;
        case IDM_MEDIA_RESULTS:
          app->toggle_results_pane();
          break;
        case ID_MORE_BTN:
        case IDM_FILE_NEXT10:
          app->start_search(true);
          break;
        /* [GPU OPTION DISABLED]
        case ID_GPU_BTN:
        case IDM_MEDIA_GPU:
          app->toggle_gpu_hi_res();
          break;
        */
        case ID_DEBUG_BTN:
          app->set_log_visible(!app->log_visible);
          break;
        case IDM_HELP_ABOUT:
          app->show_about_dialog();
          break;
        case IDM_FILE_EXIT:
          DestroyWindow(hwnd);
          break;
      }
      return 0;
    }
    case WM_DESTROY:
      KillTimer(hwnd, TIMER_POLL_PIPES);
      KillTimer(hwnd, TIMER_RAM_TICK);
      if (app) {
        app->stop_search();
        app->stop_mpv();
      }
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
  InitCommonControls();

  // Prepend app folder to PATH so yt-dlp.exe automatically discovers bundled deno.exe & mpv.exe finds yt-dlp.exe
  {
    std::string dir = get_exe_dir();
    DWORD need = GetEnvironmentVariableA("PATH", nullptr, 0);
    std::string cur(need ? need : 1, '\0');
    if (need > 0) {
      GetEnvironmentVariableA("PATH", &cur[0], need);
      cur.resize(std::strlen(cur.c_str()));
    } else {
      cur.clear();
    }
    std::string next_path = cur.empty() ? dir : (dir + ";" + cur);
    SetEnvironmentVariableA("PATH", next_path.c_str());
  }

  HICON hAppIcon = LoadIconA(hInst, MAKEINTRESOURCEA(1));
  if (!hAppIcon) hAppIcon = create_win95_icon(xpm_win95_play);

  WNDCLASSEXA vwc = {};
  vwc.cbSize = sizeof(vwc);
  vwc.style = CS_DBLCLKS;
  vwc.lpfnWndProc = video_host_wnd_proc;
  vwc.hInstance = hInst;
  vwc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
  vwc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  vwc.lpszClassName = "TubezVideoHost";
  RegisterClassExA(&vwc);

  WNDCLASSEXA wc = {};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = main_wnd_proc;
  wc.hInstance = hInst;
  wc.hIcon = hAppIcon;
  wc.hIconSm = hAppIcon;
  wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1);
  wc.lpszClassName = "TubezWin95Main";
  RegisterClassExA(&wc);

  int initW = (720 < 1000) ? 1000 : 720;
  int initH = (460 < 560) ? 560 : 460;
  RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
  SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
  int maxW = (work.right - work.left) - 48;
  int maxH = (work.bottom - work.top) - 64;
  if (maxW > 400 && initW > maxW) initW = maxW;
  if (maxH > 300 && initH > maxH) initH = maxH;

  RECT rc = { 0, 0, initW, initH };
  DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
  AdjustWindowRect(&rc, style, TRUE);

  Win95YtxApp app;
  HWND hwnd = CreateWindowExA(
    0, wc.lpszClassName, "tubez",
    style, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
    nullptr, nullptr, hInst, &app
  );
  if (!hwnd) return 1;

  ShowWindow(hwnd, nCmdShow);
  UpdateWindow(hwnd);

  MSG m;
  while (GetMessageA(&m, nullptr, 0, 0) > 0) {
    if (m.message == WM_KEYDOWN) {
      if (m.wParam == VK_ESCAPE && app.is_fullscreen) {
        app.set_fullscreen(false);
        continue;
      }
      if (m.wParam == VK_F11) {
        app.set_fullscreen(!app.is_fullscreen);
        continue;
      }
    }
    if (!IsDialogMessageA(hwnd, &m)) {
      TranslateMessage(&m);
      DispatchMessageA(&m);
    }
  }
  return static_cast<int>(m.wParam);
}
