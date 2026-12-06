param(
    [string]$SdkDir = "",
    [string]$ModDir = "",
    [string]$MapSrcDir = "",
    [switch]$DryRun,
    [switch]$NoPrompt
)

$ErrorActionPreference = "Stop"

$PkgRoot = (Resolve-Path $PSScriptRoot).Path
$CfgSrc = Join-Path $PkgRoot "hammerplusplus_cfg"
$FgdSrc = Join-Path $PkgRoot "fgd"
if (-not (Test-Path $FgdSrc)) {
    # Fallback when running directly from repository (sdk-2025-x64/src/hl2rpm_extras/hammerpp)
    $repoFgd = Join-Path (Split-Path -Parent $PkgRoot) "fgd"
    if (Test-Path $repoFgd) { $FgdSrc = $repoFgd }
}

$HammerPPDownloadUrl = "https://ficool2.github.io/HammerPlusPlus-Website/download.html"

function Write-Ok($msg)   { Write-Host "  [OK]   $msg" -ForegroundColor Green }
function Write-Warn($msg) { Write-Host "  [WARN] $msg" -ForegroundColor Yellow }
function Write-Err($msg)  { Write-Host "  [ERR]  $msg" -ForegroundColor Red }
function Write-Info($msg) { Write-Host "  [INFO] $msg" -ForegroundColor Cyan }

function Get-SteamRoot {
    $candidates = @()
    foreach ($reg in @(
        @{ Path = "HKCU:\Software\Valve\Steam"; Name = "SteamPath" },
        @{ Path = "HKCU:\Software\Valve\Steam"; Name = "SteamExe" },
        @{ Path = "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam"; Name = "InstallPath" },
        @{ Path = "HKLM:\SOFTWARE\Valve\Steam"; Name = "InstallPath" }
    )) {
        try {
            $val = (Get-ItemProperty -Path $reg.Path -Name $reg.Name -ErrorAction Stop).($reg.Name)
            if ($val) {
                $p = $val -replace '/', '\'
                if ($p -match '\.exe$') { $p = Split-Path -Parent $p }
                $candidates += $p
            }
        } catch {}
    }
    $candidates += @("C:\Program Files (x86)\Steam", "C:\Program Files\Steam", "D:\Steam", "E:\Steam")
    foreach ($c in ($candidates | Select-Object -Unique)) {
        if ($c -and [System.IO.Directory]::Exists([System.IO.Path]::Combine($c, "steamapps"))) {
            return (Resolve-Path $c).Path
        }
    }
    return $null
}

function Get-SteamLibraries($steamRoot) {
    $libs = New-Object System.Collections.Generic.List[string]
    $addLib = {
        param($p)
        if (-not $p) { return }
        $norm = ($p -replace '\\\\', '\' -replace '/', '\').TrimEnd('\')
        $sa = [System.IO.Path]::Combine($norm, "steamapps")
        if ([System.IO.Directory]::Exists($sa) -and -not ($libs -contains $norm)) {
            $libs.Add($norm)
        }
    }
    if ($steamRoot) { & $addLib $steamRoot }
    if ($steamRoot) {
        foreach ($vdf in @(
            (Join-Path $steamRoot "steamapps\libraryfolders.vdf"),
            (Join-Path $steamRoot "config\libraryfolders.vdf")
        )) {
            if (-not (Test-Path $vdf)) { continue }
            foreach ($line in (Get-Content $vdf -ErrorAction SilentlyContinue)) {
                if ($line -match '^\s*"path"\s+"([^"]+)"') { & $addLib $Matches[1] }
                elseif ($line -match '^\s*"\d+"\s+"([A-Za-z]:[^"]+)"') { & $addLib $Matches[1] }
            }
        }
    }
    foreach ($drv in (Get-PSDrive -PSProvider FileSystem | Select-Object -ExpandProperty Name)) {
        foreach ($sub in @("Steam", "SteamLibrary", "Program Files (x86)\Steam", "Games\Steam", "Games\SteamLibrary")) {
            & $addLib "${drv}:\$sub"
        }
    }
    return $libs
}

function Backup-IfExists($path, $stamp) {
    if (Test-Path $path) {
        $bak = "${path}.bak_${stamp}"
        if (-not $DryRun) { Copy-Item $path $bak -Force }
        Write-Info "Backed up $(Split-Path -Leaf $path) -> $(Split-Path -Leaf $bak)"
    }
}

Write-Host ""
Write-Host "=================================================================" -ForegroundColor DarkYellow
Write-Host "  RELOCATION: CITY 27 - Hammer / Hammer++ x64 Config Installer" -ForegroundColor Yellow
Write-Host "=================================================================" -ForegroundColor DarkYellow
if ($DryRun) { Write-Warn "DRY RUN enabled: no files will be modified." }
Write-Host ""

$steamRoot = Get-SteamRoot
$libs = Get-SteamLibraries $steamRoot

# Locate Source SDK Base 2013 Multiplayer (x64)
if (-not $SdkDir) {
    foreach ($lib in $libs) {
        $cand = Join-Path $lib "steamapps\common\Source SDK Base 2013 Multiplayer"
        if (Test-Path (Join-Path $cand "bin\x64\vbsp.exe")) {
            $SdkDir = $cand
            break
        }
    }
}
if (-not $SdkDir -and -not $NoPrompt) {
    $SdkDir = Read-Host "Enter path to 'Source SDK Base 2013 Multiplayer' folder"
}
if (-not $SdkDir -or -not (Test-Path (Join-Path $SdkDir "bin\x64"))) {
    Write-Err "Could not find 'Source SDK Base 2013 Multiplayer\bin\x64'."
    Write-Info "Install AppID 243750 in Steam (default 64-bit branch) and re-run this script."
    exit 1
}
$SdkDir = (Resolve-Path $SdkDir).Path.TrimEnd('\')
$SdkBin64 = Join-Path $SdkDir "bin\x64"
Write-Ok "SDK (x64): $SdkDir"

# Locate sourcemods\hl2rpm
if (-not $ModDir) {
    foreach ($lib in $libs) {
        $cand = Join-Path $lib "steamapps\sourcemods\hl2rpm"
        if (Test-Path (Join-Path $cand "gameinfo.txt")) {
            $ModDir = $cand
            break
        }
    }
}
if (-not $ModDir -and -not $NoPrompt) {
    $ModDir = Read-Host "Enter path to 'sourcemods\hl2rpm' folder"
}
if (-not $ModDir -or -not (Test-Path (Join-Path $ModDir "gameinfo.txt"))) {
    Write-Err "Could not find 'hl2rpm\gameinfo.txt'."
    Write-Info "Extract hl2rpm-v0.9.zip into <Steam>\steamapps\sourcemods\ first, then re-run."
    exit 1
}
$ModDir = (Resolve-Path $ModDir).Path.TrimEnd('\')
Write-Ok "Mod dir:   $ModDir"

# Choose MapSrc directory
if (-not $MapSrcDir) {
    $candidates = @(
        (Join-Path $ModDir "mapsrc"),
        (Join-Path $PkgRoot "mapsrc"),
        (Join-Path (Split-Path -Parent $PkgRoot) "mapsrc")
    )
    foreach ($c in $candidates) {
        if (Test-Path $c) { $MapSrcDir = (Resolve-Path $c).Path.TrimEnd('\'); break }
    }
    if (-not $MapSrcDir) { $MapSrcDir = Join-Path $ModDir "mapsrc" }
}
$MapSrcDir = $MapSrcDir.TrimEnd('\')
Write-Ok "MapDir:    $MapSrcDir"

$FgdDst = Join-Path $ModDir "fgd"
$HppDst = Join-Path $SdkBin64 "hammerplusplus"
$stamp = Get-Date -Format "yyyyMMdd_HHmmss"

Write-Host ""
Write-Host "Installing FGDs and configs..." -ForegroundColor White

# 1. Copy FGDs to <ModDir>\fgd\
if (-not (Test-Path $FgdSrc)) {
    Write-Err "Bundled 'fgd' folder not found at $FgdSrc."
    exit 1
}
$fgdFiles = Get-ChildItem $FgdSrc -File | Where-Object { $_.Name -notlike '*.bak_*' }
if (-not $DryRun) {
    New-Item -ItemType Directory -Force -Path $FgdDst | Out-Null
    foreach ($f in $fgdFiles) {
        Copy-Item $f.FullName (Join-Path $FgdDst $f.Name) -Force
    }
}
Write-Ok "Installed $($fgdFiles.Count) FGD file(s) -> $FgdDst"

# 2. Ensure MapSrcDir exists
if (-not (Test-Path $MapSrcDir)) {
    if (-not $DryRun) { New-Item -ItemType Directory -Force -Path $MapSrcDir | Out-Null }
    Write-Info "Created empty mapsrc folder: $MapSrcDir (extract hl2rpm-mapsrc-v0.9.zip here if desired)."
}

# 3. Ensure hammerplusplus folder exists & copy cleaned configs
if (-not $DryRun) { New-Item -ItemType Directory -Force -Path $HppDst | Out-Null }
foreach ($cfgName in @(
    "hammerplusplus_sequences.cfg",
    "hammerplusplus_keybindings.cfg",
    "hammerplusplus_settings.ini",
    "hammerplusplus_vgui.vdf"
)) {
    $srcFile = Join-Path $CfgSrc $cfgName
    if (-not (Test-Path $srcFile)) { continue }
    $dstFile = Join-Path $HppDst $cfgName
    Backup-IfExists $dstFile $stamp
    if (-not $DryRun) { Copy-Item $srcFile $dstFile -Force }
    Write-Ok "Installed $cfgName -> $HppDst"
}

$appIdSrc = Join-Path $CfgSrc "steam_appid.txt"
$appIdDst = Join-Path $HppDst "steam_appid.txt"
if ((Test-Path $appIdSrc) -and -not (Test-Path $appIdDst)) {
    if (-not $DryRun) { Copy-Item $appIdSrc $appIdDst -Force }
    Write-Ok "Installed steam_appid.txt -> $HppDst"
}

# 4. Generate hammerplusplus_gameconfig.txt (5 FGDs incl. hammerplusplus_fgd.fgd)
#    and stock bin\x64\GameConfig.txt (4 mod FGDs)
$tplPath = Join-Path $CfgSrc "hammerplusplus_gameconfig.template.txt"
$tpl = Get-Content $tplPath -Raw -Encoding ASCII
$render = {
    param($text, [bool]$includeHppFgd)
    $out = $text
    $out = $out.Replace("__MOD_DIR__", $ModDir)
    $out = $out.Replace("__SDK_DIR__", $SdkDir)
    $out = $out.Replace("__FGD_DIR__", $FgdDst)
    $out = $out.Replace("__MAPSRC_DIR__", $MapSrcDir)
    if ($includeHppFgd) {
        $line = "`t`t`t`t`"GameData4`"`t`t`"$HppDst\hammerplusplus_fgd.fgd`""
        $out = $out.Replace("__GAMEDATA4_LINE__", $line)
    } else {
        $out = $out -replace "(`r?`n)?__GAMEDATA4_LINE__", ""
    }
    return $out
}

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$hppGameCfgDst = Join-Path $HppDst "hammerplusplus_gameconfig.txt"
$stockGameCfgDst = Join-Path $SdkBin64 "GameConfig.txt"

Backup-IfExists $hppGameCfgDst $stamp
Backup-IfExists $stockGameCfgDst $stamp
if (-not $DryRun) {
    [System.IO.File]::WriteAllText($hppGameCfgDst, (& $render $tpl $true), $utf8NoBom)
    [System.IO.File]::WriteAllText($stockGameCfgDst, (& $render $tpl $false), $utf8NoBom)
}
Write-Ok "Generated hammerplusplus_gameconfig.txt (exact 5-FGD load order)."
Write-Ok "Generated GameConfig.txt for stock x64 Hammer."

# 5. Create Launch_HammerPP.bat inside <ModDir>
$launchBatPath = Join-Path $ModDir "Launch_HammerPP.bat"
$launchBat = @"
@echo off
title Relocation: City 27 - Hammer++ x64
set "SDKBIN=$SdkBin64"
if exist "%SDKBIN%\hammerplusplus.exe" (
    start "" /D "%SDKBIN%" "%SDKBIN%\hammerplusplus.exe"
    exit /b 0
)
echo Hammer++ (hammerplusplus.exe) is not installed in:
echo   %SDKBIN%
echo.
echo Download the "Source SDK Base 2013 Multiplayer" (x64) build from:
echo   $HammerPPDownloadUrl
echo Extract its files into "%SDKBIN%", then re-run Install_HammerPP.bat
echo (or decline overwriting hammerplusplus_gameconfig.txt / sequences.cfg).
echo.
if exist "%SDKBIN%\hammer.exe" (
    set /p RUNSTOCK="Launch stock Valve hammer.exe instead? [y/N]: "
    if /I "%RUNSTOCK%"=="y" (
        start "" /D "%SDKBIN%" "%SDKBIN%\hammer.exe"
        exit /b 0
    )
)
pause
"@
if (-not $DryRun) {
    [System.IO.File]::WriteAllText($launchBatPath, $launchBat, $utf8NoBom)
}
Write-Ok "Created launcher: $launchBatPath"

# 6. Check whether Hammer++ binaries are already installed
Write-Host ""
$hppExe = Join-Path $SdkBin64 "hammerplusplus.exe"
if (Test-Path $hppExe) {
    Write-Ok "Hammer++ binary detected: $hppExe"
    Write-Ok "Setup complete! Launch via: $launchBatPath"
} else {
    Write-Warn "Hammer++ binary (hammerplusplus.exe) is NOT installed yet in:"
    Write-Info "  $SdkBin64"
    Write-Info "Per Hammer++ author terms (ficool2), its binaries are not redistributed here."
    Write-Info "1. Download 'Source SDK Base 2013 Multiplayer' (x64) build from:"
    Write-Info "     $HammerPPDownloadUrl"
    Write-Info "2. Extract it into: $SdkBin64"
    Write-Info "   (Keep the configs we just generated, or re-run Install_HammerPP.bat afterward.)"
    Write-Info "3. Launch via: $launchBatPath"
    if (-not $DryRun -and -not $NoPrompt) {
        $ans = Read-Host "  Open the official Hammer++ download page in your browser now? [y/N]"
        if ($ans -match '^[Yy]') { Start-Process $HammerPPDownloadUrl }
    }
}

Write-Host ""
Write-Info "Tip: In Hammer++ Run Map (F9 -> Expert), use the preset 'Deferred (VBSP only)'"
Write-Info "     for fast deferred PBR lighting iteration, or 'Fast' / 'LDR + HDR Full Compile'."
exit 0
