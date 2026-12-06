param(
    [switch]$CheckOnly,
    [switch]$Forward,
    [switch]$AutoFixPaths,
    [switch]$NoPause,
    [string]$Map = "",
    [string]$ExtraArgs = ""
)

$ErrorActionPreference = "Stop"

$ModDir = (Resolve-Path $PSScriptRoot).Path
$ReleaseUrl = "https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/releases"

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
    $parent = Split-Path -Parent $ModDir
    if ((Split-Path -Leaf $parent) -ieq "sourcemods") {
        $steamapps = Split-Path -Parent $parent
        if ((Split-Path -Leaf $steamapps) -ieq "steamapps") {
            $candidates += (Split-Path -Parent $steamapps)
        }
    }
    $candidates += @(
        "C:\Program Files (x86)\Steam",
        "C:\Program Files\Steam",
        "D:\Steam",
        "E:\Steam"
    )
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

    $vdfCandidates = @()
    if ($steamRoot) {
        $vdfCandidates += (Join-Path $steamRoot "steamapps\libraryfolders.vdf")
        $vdfCandidates += (Join-Path $steamRoot "config\libraryfolders.vdf")
    }
    foreach ($vdf in $vdfCandidates) {
        if (-not (Test-Path $vdf)) { continue }
        $lines = Get-Content $vdf -ErrorAction SilentlyContinue
        foreach ($line in $lines) {
            if ($line -match '^\s*"path"\s+"([^"]+)"') {
                & $addLib $Matches[1]
            } elseif ($line -match '^\s*"\d+"\s+"([A-Za-z]:[^"]+)"') {
                & $addLib $Matches[1]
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

Write-Host ""
Write-Host "============================================================" -ForegroundColor DarkYellow
Write-Host "  RELOCATION: CITY 27 (HL2RPM x64) - Pre-flight & Launcher" -ForegroundColor Yellow
Write-Host "============================================================" -ForegroundColor DarkYellow
Write-Host "  Mod folder: $ModDir"
Write-Host ""

$fatal = 0
$warnings = 0

# 1. Check folder structure
$nested = Join-Path $ModDir "hl2rpm\gameinfo.txt"
$gameInfoPath = Join-Path $ModDir "gameinfo.txt"
if (-not (Test-Path $gameInfoPath)) {
    if (Test-Path $nested) {
        Write-Err "Double-nested folder detected: $ModDir\hl2rpm\gameinfo.txt"
        Write-Info "Move the inner 'hl2rpm' folder directly into steamapps\sourcemods\hl2rpm."
    } else {
        Write-Err "gameinfo.txt not found in $ModDir."
    }
    exit 1
}

$sourceModsDir = Split-Path -Parent $ModDir
if ((Split-Path -Leaf $sourceModsDir) -ine "sourcemods") {
    Write-Warn "Mod is not inside a 'steamapps\sourcemods\' folder (Steam library won't list it automatically)."
    Write-Info "Recommended path: <Steam>\steamapps\sourcemods\hl2rpm"
    $warnings++
} else {
    Write-Ok "Installed in sourcemods: $sourceModsDir"
}

# 2. Core x64 binaries & compiled shaders
$missingBins = @()
foreach ($rel in @("bin\x64\client.dll", "bin\x64\server.dll", "bin\x64\game_shader_dx9.dll")) {
    if (-not (Test-Path (Join-Path $ModDir $rel))) { $missingBins += $rel }
}
if ($missingBins.Count -gt 0) {
    Write-Err ("Missing core x64 binaries: " + ($missingBins -join ", "))
    $fatal++
} else {
    Write-Ok "Core x64 DLLs present (client, server, game_shader_dx9)."
}

$vcsCount = (Get-ChildItem (Join-Path $ModDir "shaders\fxc") -Filter "*.vcs" -ErrorAction SilentlyContinue | Measure-Object).Count
if ($vcsCount -lt 50) {
    Write-Err "Compiled shaders missing or incomplete in shaders\fxc ($vcsCount .vcs files found)."
    $fatal++
} else {
    Write-Ok "Compiled shaders present ($vcsCount .vcs files)."
}

# 3. Discover Steam & libraries
$steamRoot = Get-SteamRoot
$libraries = Get-SteamLibraries $steamRoot
if ($libraries.Count -eq 0) {
    Write-Err "Could not locate any Steam library folder."
    $fatal++
} else {
    Write-Ok ("Steam libraries found: " + ($libraries -join "; "))
}

# 4. Source SDK Base 2013 Multiplayer (AppID 243750, x64 TF2 branch)
$sdkDir = $null
$sdkExe = $null
foreach ($lib in $libraries) {
    $cand = Join-Path $lib "steamapps\common\Source SDK Base 2013 Multiplayer"
    if (Test-Path $cand) {
        $sdkDir = $cand
        $exe64 = Join-Path $cand "hl2_win64.exe"
        if (Test-Path $exe64) {
            $sdkExe = $exe64
            break
        }
    }
}

if ($sdkExe) {
    Write-Ok "Source SDK Base 2013 Multiplayer (x64): $sdkExe"
} elseif ($sdkDir) {
    Write-Err "Found '$sdkDir', but hl2_win64.exe is MISSING (looks like an old 32-bit beta)."
    Write-Info "In Steam -> Library -> Tools -> Source SDK Base 2013 Multiplayer -> Properties -> Betas:"
    Write-Info "select 'None' (default 64-bit 2025 branch) and let Steam update it."
    $fatal++
} else {
    Write-Err "Source SDK Base 2013 Multiplayer (AppID 243750) is NOT installed."
    Write-Info "Install it free in Steam (Tools -> Source SDK Base 2013 Multiplayer) or open: steam://install/243750"
    if (-not $NoPause) {
        $ans = Read-Host "  Open Steam install prompt for AppID 243750 now? [y/N]"
        if ($ans -match '^[Yy]') { Start-Process "steam://install/243750" }
    }
    $fatal++
}

# 5. Mapbase content folders
$missingMapbase = @()
if (-not (Test-Path (Join-Path $sourceModsDir "mapbase_shared\shared_content_v7_0_dir.vpk"))) { $missingMapbase += "mapbase_shared" }
if (-not (Test-Path (Join-Path $sourceModsDir "mapbase_hl2\content"))) { $missingMapbase += "mapbase_hl2" }
if (-not (Test-Path (Join-Path $sourceModsDir "mapbase_episodic\content"))) { $missingMapbase += "mapbase_episodic" }

if ($missingMapbase.Count -gt 0) {
    Write-Err ("Missing Mapbase folders next to hl2rpm: " + ($missingMapbase -join ", "))
    Write-Info "Download 'hl2rpm-mapbase-content-v7.2.zip' from Releases and extract into:"
    Write-Info "  $sourceModsDir"
    Write-Info "Releases: $ReleaseUrl"
    $fatal++
} else {
    Write-Ok "Mapbase content present (mapbase_shared, mapbase_hl2, mapbase_episodic)."
}

# 6. Half-Life 2 (+ EP1/EP2) content check & multi-drive gameinfo.txt auto-fix
$relHl2 = [System.IO.Path]::GetFullPath((Join-Path $ModDir "..\..\common\Half-Life 2"))
$gameInfoRaw = Get-Content $gameInfoPath -Raw -Encoding ASCII

$mountedHl2Ok = $false
if (Test-Path (Join-Path $relHl2 "hl2\hl2_pak_dir.vpk")) {
    if ($gameInfoRaw -match '\|\s*gameinfo_path\s*\|\.\./\.\./common/Half-Life 2/' -or $gameInfoRaw -like '*Half-Life 2/hl2/hl2_pak.vpk*') {
        $mountedHl2Ok = $true
        $activeHl2Dir = $relHl2
    }
}
if (-not $mountedHl2Ok) {
    # Check if gameinfo.txt already contains an explicit working Half-Life 2 path
    if ($gameInfoRaw -match '"([A-Za-z]:[^"]+)/hl2/hl2_pak\.vpk"') {
        $explicit = $Matches[1] -replace '/', '\'
        if (Test-Path (Join-Path $explicit "hl2\hl2_pak_dir.vpk")) {
            $mountedHl2Ok = $true
            $activeHl2Dir = $explicit
        }
    }
}

if ($mountedHl2Ok) {
    $hasEp1 = Test-Path (Join-Path $activeHl2Dir "episodic\ep1_pak_dir.vpk")
    $hasEp2 = Test-Path (Join-Path $activeHl2Dir "ep2\ep2_pak_dir.vpk")
    Write-Ok "Half-Life 2 content mounted: $activeHl2Dir (EP1=$hasEp1, EP2=$hasEp2)"
    if (-not $hasEp1 -or -not $hasEp2) {
        Write-Warn "EP1 or EP2 VPKs not found inside Half-Life 2; update Half-Life 2 in Steam (20th Anniversary build includes EP1/EP2)."
        $warnings++
    }
} else {
    $foundHl2 = $null
    foreach ($lib in $libraries) {
        $cand = Join-Path $lib "steamapps\common\Half-Life 2"
        if (Test-Path (Join-Path $cand "hl2\hl2_pak_dir.vpk")) {
            $foundHl2 = $cand
            break
        }
    }
    if ($foundHl2) {
        Write-Warn "Half-Life 2 is in a different Steam library than sourcemods:"
        Write-Info "  Found at: $foundHl2"
        Write-Info "  Without updating gameinfo.txt you will see missing purple-black textures / ERROR models."
        $doPatch = $AutoFixPaths.IsPresent
        if (-not $doPatch -and -not $NoPause) {
            $ans = Read-Host "  Auto-update gameinfo.txt to mount this Half-Life 2 folder? (backup saved) [Y/n]"
            if ($ans -eq "" -or $ans -match '^[Yy]') { $doPatch = $true }
        }
        if ($doPatch) {
            $bak = Join-Path $ModDir "gameinfo.txt.orig"
            if (-not (Test-Path $bak)) { Copy-Item $gameInfoPath $bak -Force }
            $hl2Fwd = ($foundHl2 -replace '\\', '/').TrimEnd('/')
            $patched = $gameInfoRaw.Replace("|gameinfo_path|../../common/Half-Life 2", $hl2Fwd)
            $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
            [System.IO.File]::WriteAllText($gameInfoPath, $patched, $utf8NoBom)
            Write-Ok "Updated gameinfo.txt -> $hl2Fwd (original saved as gameinfo.txt.orig)."
        } else {
            $warnings++
        }
    } else {
        Write-Warn "Half-Life 2 (hl2_pak_dir.vpk) was not found in detected Steam libraries."
        Write-Info "Install Half-Life 2 (includes EP1 & EP2) in Steam for full stock assets."
        $warnings++
    }
}

# 7. Optional PBR Texture Pack (materials/pbr)
$pbrDir = Join-Path $ModDir "materials\pbr"
$pbrCount = 0
if (Test-Path $pbrDir) {
    $pbrCount = (Get-ChildItem $pbrDir -Recurse -Filter "*.vtf" -ErrorAction SilentlyContinue | Measure-Object).Count
}
if ($pbrCount -gt 0) {
    Write-Ok "PBR texture pack installed ($pbrCount VTF files in materials\pbr)."
} else {
    Write-Warn "PBR texture pack not installed (materials\pbr is empty/missing)."
    Write-Info "Recommended: extract 'hl2rpm-pbr-pack-v0.7.zip' into '$sourceModsDir' for full 2,324-asset PBR."
    $warnings++
}

# 8. Maps & chapter1.cfg check
$maps = @(Get-ChildItem (Join-Path $ModDir "maps") -Filter "*.bsp" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty BaseName)
if ($maps.Count -gt 0) {
    Write-Ok ("Maps available (" + $maps.Count + "): " + ($maps -join ", "))
} else {
    Write-Warn "No .bsp maps found in maps\."
    $warnings++
}

Write-Host ""
if ($fatal -gt 0) {
    Write-Err "Found $fatal blocking issue(s). Please resolve the [ERR] item(s) above before launching."
    exit 1
}

if ($CheckOnly) {
    if ($warnings -eq 0) {
        Write-Ok "All checks passed! You are ready to play via Play_Relocation_City27.bat or Steam."
    } else {
        Write-Warn "No blocking errors, $warnings warning(s). The mod can launch, see notes above."
    }
    exit 0
}

# Build launch args
$argList = New-Object System.Collections.Generic.List[string]
$argList.Add("-game")
$argList.Add("`"$ModDir`"")
$argList.Add("-console")
if ($Forward) {
    $argList.Add("-nodeferred")
    Write-Info "Starting in Forward renderer mode (-nodeferred)..."
} else {
    Write-Info "Starting in Deferred PBR x64 mode..."
}
if ($Map) {
    $argList.Add("+map")
    $argList.Add($Map)
}
if ($ExtraArgs) {
    $argList.Add($ExtraArgs)
}

Write-Host "  Launching: `"$sdkExe`" $($argList -join ' ')" -ForegroundColor Gray
Start-Process -FilePath $sdkExe -ArgumentList ($argList -join ' ') -WorkingDirectory $sdkDir
exit 0
