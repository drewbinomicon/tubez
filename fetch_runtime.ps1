# fetch_runtime.ps1 - Downloads verified yt-dlp.exe + mpv.exe + deno.exe and bundles them into standalone installer.exe
# Copyright (C) 2026 Andrew D. Harris <andrew2325@gmail.com> with the help of Gemini. (GPL-3.0)
param(
  [string]$Arch = "x86",
  [switch]$PackInstaller
)

$ErrorActionPreference = "Stop"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$WorkDir = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $WorkDir) { $WorkDir = (Get-Location).Path }

# Always prefer native 64-bit mpv.exe, yt-dlp.exe & deno.exe on 64-bit Windows (32-bit tubez.exe
# launches 64-bit child processes cleanly and avoids 32-bit i686 MinGW OpenSSL lock crashes).
$RuntimeArch = if ([Environment]::Is64BitOperatingSystem) { "x64" } else { "x86" }

function Get-PeArch([string]$Path) {
  if (-not (Test-Path $Path)) { return "" }
  try {
    $fs = [System.IO.File]::OpenRead($Path)
    try {
      if ($fs.Length -lt 128) { return "" }
      $hdr = New-Object byte[] 64
      $fs.Read($hdr, 0, 64) | Out-Null
      if ($hdr[0] -ne 0x4D -or $hdr[1] -ne 0x5A) { return "" }
      $peOff = [System.BitConverter]::ToInt32($hdr, 60)
      if ($peOff -lt 64 -or ($peOff + 6) -gt $fs.Length) { return "" }
      $fs.Seek($peOff, [System.IO.SeekOrigin]::Begin) | Out-Null
      $pe = New-Object byte[] 6
      $fs.Read($pe, 0, 6) | Out-Null
      $machine = [System.BitConverter]::ToUInt16($pe, 4)
      if ($machine -eq 0x8664) { return "x64" }
      if ($machine -eq 0x014C) { return "x86" }
      return "other"
    } finally {
      $fs.Close()
    }
  } catch {
    return ""
  }
}

function Test-ExeRunsClean([string]$ExePath, [string[]]$TestArgs) {
  if (-not (Test-Path $ExePath)) { return $false }
  $pe = Get-PeArch $ExePath
  if ($RuntimeArch -eq "x64" -and $pe -eq "x86") { return $false }
  try {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $ExePath
    $psi.Arguments = ($TestArgs -join " ")
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $errTask = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit(15000)) {
      try { $p.Kill() } catch {}
      return $false
    }
    $out = $outTask.GetAwaiter().GetResult()
    $err = $errTask.GetAwaiter().GetResult()
    if ($p.ExitCode -ne 0) { return $false }
    if (($out + $err) -match "OpenSSL internal error|assertion failed") { return $false }
    return $true
  } catch {
    return $false
  }
}

function Download-FileSafe([string]$Url, [string]$Dest) {
  $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
  if ($curl) {
    & curl.exe -fL --retry 2 -o $Dest $Url
    if ($LASTEXITCODE -eq 0 -and (Test-Path $Dest) -and ((Get-Item $Dest).Length -gt 0)) {
      return $true
    }
  }
  try {
    Invoke-WebRequest -Uri $Url -OutFile $Dest -UseBasicParsing -Headers @{ "User-Agent" = "tubez-builder" }
    return (Test-Path $Dest) -and ((Get-Item $Dest).Length -gt 0)
  } catch {
    return $false
  }
}

function Extract-MpvArchive([string]$ArchivePath, [string]$OutDir) {
  if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
  New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

  # Try built-in Windows 11 tar.exe (.7z supported via libarchive)
  $tarExe = Get-Command tar.exe -ErrorAction SilentlyContinue
  if ($tarExe) {
    & tar.exe -xf $ArchivePath -C $OutDir 2>$null
    if (Get-ChildItem -Path $OutDir -Filter "mpv.exe" -Recurse -ErrorAction SilentlyContinue) {
      return $true
    }
  }

  # Fallback: installed 7-Zip or official standalone 7zr.exe (~600 KB)
  $sevenZip = $null
  foreach ($cand in @(
    (Join-Path $env:ProgramFiles "7-Zip\7z.exe"),
    (Join-Path ${env:ProgramFiles(x86)} "7-Zip\7z.exe"),
    (Join-Path $env:TEMP "tubez_7zr.exe")
  )) {
    if ($cand -and (Test-Path $cand)) { $sevenZip = $cand; break }
  }
  if (-not $sevenZip) {
    $cmd7z = Get-Command 7z.exe -ErrorAction SilentlyContinue
    if ($cmd7z) { $sevenZip = $cmd7z.Source }
  }
  if (-not $sevenZip) {
    $dl7zr = Join-Path $env:TEMP "tubez_7zr.exe"
    Write-Host "[runtime] Downloading official standalone 7zr.exe to extract mpv .7z archive..."
    if (Download-FileSafe "https://www.7-zip.org/a/7zr.exe" $dl7zr) {
      $sevenZip = $dl7zr
    }
  }
  if ($sevenZip) {
    & $sevenZip x $ArchivePath ("-o" + $OutDir) -y | Out-Null
    if (Get-ChildItem -Path $OutDir -Filter "mpv.exe" -Recurse -ErrorAction SilentlyContinue) {
      return $true
    }
  }
  return $false
}

function Try-FetchMpvFromRepo([string]$Repo, [string]$DestMpv) {
  Write-Host ("[runtime] Querying Windows mpv (" + $RuntimeArch + ") from " + $Repo + "...")
  try {
    $release = Invoke-RestMethod -Uri ("https://api.github.com/repos/" + $Repo + "/releases/latest") -Headers @{ "User-Agent" = "tubez-builder" }
    $assets = @($release.assets)
    $chosen = $null
    if ($RuntimeArch -eq "x64") {
      $chosen = $assets | Where-Object { $_.name -match '^mpv-x86_64-(?!v3).*.7z$' -and $_.name -notmatch 'dev|debug' } | Select-Object -First 1
      if (-not $chosen) {
        $chosen = $assets | Where-Object { $_.name -match '^mpv-x86_64.*.7z$' -and $_.name -notmatch 'dev|debug' } | Select-Object -First 1
      }
    } else {
      $chosen = $assets | Where-Object { $_.name -match '^mpv-i686-.*.7z$' -and $_.name -notmatch 'dev|debug' } | Select-Object -First 1
    }
    if (-not $chosen) { return $false }

    $tmpArchive = Join-Path $env:TEMP ("tubez_" + $chosen.name)
    $tmpExtract = Join-Path $env:TEMP "tubez_mpv_extract"
    Write-Host ("[runtime] Downloading " + $chosen.name + "...")
    if (-not (Download-FileSafe $chosen.browser_download_url $tmpArchive)) { return $false }

    $ok = $false
    if (Extract-MpvArchive $tmpArchive $tmpExtract) {
      $foundMpv = Get-ChildItem -Path $tmpExtract -Filter "mpv.exe" -Recurse | Select-Object -First 1
      if ($foundMpv) {
        Copy-Item -Force $foundMpv.FullName $DestMpv
        $foundD3d = Get-ChildItem -Path $tmpExtract -Filter "d3dcompiler_43.dll" -Recurse | Select-Object -First 1
        if ($foundD3d) {
          Copy-Item -Force $foundD3d.FullName (Join-Path $WorkDir "d3dcompiler_43.dll")
        }
        if (Test-ExeRunsClean $DestMpv @("--no-config", "--version")) {
          Write-Host ("[runtime] Verified working mpv.exe (" + $RuntimeArch + "): " + $DestMpv) -ForegroundColor Green
          $ok = $true
        } else {
          Write-Host ("[WARN] mpv.exe from " + $Repo + " failed OpenSSL/startup smoke test - trying fallback...") -ForegroundColor Yellow
          Remove-Item -Force $DestMpv -ErrorAction SilentlyContinue
        }
      }
    }
    if (Test-Path $tmpArchive) { Remove-Item -Force $tmpArchive -ErrorAction SilentlyContinue }
    if (Test-Path $tmpExtract) { Remove-Item -Recurse -Force $tmpExtract -ErrorAction SilentlyContinue }
    return $ok
  } catch {
    Write-Host ("[WARN] Could not fetch mpv.exe from " + $Repo + ": " + $_.Exception.Message) -ForegroundColor Yellow
    return $false
  }
}

# 1. Fetch & verify official standalone yt-dlp.exe (auto-replaces broken or 32-bit copy on 64-bit Windows)
$ytdlpPath = Join-Path $WorkDir "yt-dlp.exe"
if (-not (Test-ExeRunsClean $ytdlpPath @("--version"))) {
  if (Test-Path $ytdlpPath) {
    Write-Host "[runtime] Replacing existing yt-dlp.exe with verified $RuntimeArch build..." -ForegroundColor Yellow
    Remove-Item -Force $ytdlpPath -ErrorAction SilentlyContinue
  }
  $ytdlpAsset = if ($RuntimeArch -eq "x86") { "yt-dlp_x86.exe" } else { "yt-dlp.exe" }
  $ytdlpUrl = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/$ytdlpAsset"
  Write-Host "[runtime] Downloading $ytdlpAsset from GitHub..."
  if (-not (Download-FileSafe $ytdlpUrl $ytdlpPath)) {
    Write-Host "[WARN] Could not download yt-dlp.exe automatically." -ForegroundColor Yellow
  }
}

# 2. Fetch & smoke-test portable mpv.exe (auto-replaces 32-bit/broken OpenSSL build, falls back across providers)
$mpvPath = Join-Path $WorkDir "mpv.exe"
if (-not (Test-ExeRunsClean $mpvPath @("--no-config", "--version"))) {
  if (Test-Path $mpvPath) {
    Write-Host "[runtime] Replacing existing mpv.exe with verified $RuntimeArch build..." -ForegroundColor Yellow
    Remove-Item -Force $mpvPath -ErrorAction SilentlyContinue
  }
  $gotMpv = Try-FetchMpvFromRepo "zhongfly/mpv-winbuild" $mpvPath
  if (-not $gotMpv) {
    $gotMpv = Try-FetchMpvFromRepo "shinchiro/mpv-winbuild-cmake" $mpvPath
  }
  if (-not $gotMpv) {
    Write-Host "[WARN] Could not obtain a working mpv.exe automatically. Download mpv-x86_64 from mpv.io." -ForegroundColor Yellow
  }
}

# 3. Fetch official Deno JS runtime (deno.exe) so yt-dlp solves 2026 YouTube EJS challenges cleanly
$denoPath = Join-Path $WorkDir "deno.exe"
if ($RuntimeArch -eq "x64" -and (-not (Test-ExeRunsClean $denoPath @("--version")))) {
  Write-Host "[runtime] Downloading official Deno JS runtime (deno.exe) for YouTube playback..."
  $denoZip = Join-Path $env:TEMP "tubez_deno.zip"
  $denoDir = Join-Path $env:TEMP "tubez_deno_extract"
  if (Download-FileSafe "https://github.com/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip" $denoZip) {
    try {
      if (Test-Path $denoDir) { Remove-Item -Recurse -Force $denoDir }
      Expand-Archive -Path $denoZip -DestinationPath $denoDir -Force
      $foundDeno = Get-ChildItem -Path $denoDir -Filter "deno.exe" -Recurse | Select-Object -First 1
      if ($foundDeno) {
        Copy-Item -Force $foundDeno.FullName $denoPath
        if (Test-ExeRunsClean $denoPath @("--version")) {
          Write-Host ("[runtime] Verified working deno.exe: " + $denoPath) -ForegroundColor Green
        }
      }
    } catch {
      Write-Host ("[WARN] Could not extract deno.exe: " + $_.Exception.Message) -ForegroundColor Yellow
    }
    if (Test-Path $denoZip) { Remove-Item -Force $denoZip -ErrorAction SilentlyContinue }
    if (Test-Path $denoDir) { Remove-Item -Recurse -Force $denoDir -ErrorAction SilentlyContinue }
  }
}

# 4. Bundle tubez.exe + mpv.exe + yt-dlp.exe + deno.exe + config + GPL license into standalone installer.exe (YTXPACK1 overlay)
if ($PackInstaller) {
  $instPath = Join-Path $WorkDir "installer.exe"
  if (-not (Test-Path $instPath)) {
    Write-Host "[ERROR] installer.exe not found - compile installer.exe before packing." -ForegroundColor Red
    exit 1
  }

  $toBundle = @("tubez.exe", "mpv.exe", "yt-dlp.exe", "deno.exe", "d3dcompiler_43.dll", "mpv-win95.conf", "LICENSE.txt")
  $existing = @()
  foreach ($fname in $toBundle) {
    $fp = Join-Path $WorkDir $fname
    if (Test-Path $fp) { $existing += @{ Name = $fname; Path = $fp } }
  }

  if ($existing.Count -eq 0) {
    Write-Host "[WARN] No payload files found to bundle into installer.exe." -ForegroundColor Yellow
    exit 0
  }

  $fs = [System.IO.File]::Open($instPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)
  try {
    # If installer.exe was previously packed, strip back to original PE stub size first
    if ($fs.Length -gt 4120) {
      $fs.Seek($fs.Length - 24, [System.IO.SeekOrigin]::Begin) | Out-Null
      $ftr = New-Object byte[] 24
      $fs.Read($ftr, 0, 24) | Out-Null
      $magic = [System.Text.Encoding]::ASCII.GetString($ftr, 16, 8)
      if ($magic -eq "YTXPACK1") {
        $origStart = [System.BitConverter]::ToUInt64($ftr, 0)
        if ($origStart -gt 4096 -and $origStart -lt [uint64]$fs.Length) {
          $fs.SetLength([int64]$origStart)
        }
      }
    }

    $fs.Seek(0, [System.IO.SeekOrigin]::End) | Out-Null
    [uint64]$payloadStart = [uint64]$fs.Position
    $entries = @()

    foreach ($item in $existing) {
      [uint64]$offset = [uint64]$fs.Position
      $src = [System.IO.File]::OpenRead($item.Path)
      try {
        [uint64]$size = [uint64]$src.Length
        $src.CopyTo($fs)
        $entries += @{ Name = $item.Name; Offset = $offset; Size = $size }
      } finally {
        $src.Close()
      }
    }

    [uint64]$tocOffset = [uint64]$fs.Position
    $countBytes = [System.BitConverter]::GetBytes([uint32]$entries.Count)
    $fs.Write($countBytes, 0, 4)

    foreach ($e in $entries) {
      $nameBytes = [System.Text.Encoding]::ASCII.GetBytes($e.Name)
      $nlenBytes = [System.BitConverter]::GetBytes([uint32]$nameBytes.Length)
      $offBytes = [System.BitConverter]::GetBytes([uint64]$e.Offset)
      $szBytes = [System.BitConverter]::GetBytes([uint64]$e.Size)
      $fs.Write($nlenBytes, 0, 4)
      $fs.Write($nameBytes, 0, $nameBytes.Length)
      $fs.Write($offBytes, 0, 8)
      $fs.Write($szBytes, 0, 8)
    }

    $startBytes = [System.BitConverter]::GetBytes([uint64]$payloadStart)
    $tocBytes = [System.BitConverter]::GetBytes([uint64]$tocOffset)
    $magicBytes = [System.Text.Encoding]::ASCII.GetBytes("YTXPACK1")
    $fs.Write($startBytes, 0, 8)
    $fs.Write($tocBytes, 0, 8)
    $fs.Write($magicBytes, 0, 8)
    $fs.Flush()

    $mb = [Math]::Round($fs.Length / 1MB, 1)
    $names = ($entries | ForEach-Object { $_.Name }) -join ", "
    Write-Host ("[pack] Bundled standalone installer.exe (" + $mb + " MB): " + $names) -ForegroundColor Green
  } finally {
    $fs.Close()
  }
}
