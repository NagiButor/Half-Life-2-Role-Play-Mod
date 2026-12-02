<#
Runs HL2RPM for an automated test and cleans up after itself.

  # photo tour over a map with scripted steps (see SKILL.md for the step format)
  .\run_game.ps1 -Map test_deferred -Steps "shot|sv_timecycle_set_time 15; sv_weather clear 0", "shot,sun|sv_weather misty 0"
  .\run_game.ps1 -Map demo_map -StepsFile my_steps.txt
  # built-in weather tour
  .\run_game.ps1 -Map test_deferred -BuiltinTour
  # just load a map, run commands, take a window capture after 40 s, then close
  .\run_game.ps1 -Map map_v11 -Extra "+sv_cheats 1" -CaptureAfter 40 -CaptureOut C:\tmp\v11.png
  # explicit x64 / x86 override (otherwise auto-detected from steamappid 243750 in gameinfo.txt)
  .\run_game.ps1 -X64 -Map test_deferred -BuiltinTour

What it guarantees:
  - cfg\config.cfg is backed up before and restored after the run (convars
    set on the command line or by the test would otherwise stay archived);
  - old screenshots\*.jpg are moved to %TEMP%\hl2rpm_shots_archive first, so
    screenshots\ holds only this run's shots afterwards;
  - the temporary steps file in cfg\ is deleted;
  - prints the exit code, any newly written crash reports/dumps (strictly by
    timestamp, never deleting/moving E:\Steam\dumps\*), the new screenshots and
    the interesting new lines of console.log ([tour] FPS lines, errors, warnings).
Exit code 0xC0000005 on quit is the known deferred exit crash (see AI_instructions/topics/debugging.md).
#>
param(
    [string]$Map = "test_deferred",
    [string[]]$Steps = @(),
    [string]$StepsFile = "",
    [switch]$BuiltinTour,
    [switch]$NoMap,
    [string]$Extra = "",
    [int]$TimeoutSec = 420,
    [int]$Width = 1600,
    [int]$Height = 900,
    [int]$CaptureAfter = 0,
    [string]$CaptureOut = "",
    [switch]$KeepConfig,
    [switch]$X64,
    [switch]$X86,
    [string]$LogFilter = "(?i)error|warning|unknown command|fail|crash|assert|exception|\[tour\]|\[test\]"
)

if ($X64 -and $X86) { throw "Specify at most one of -X64 or -X86" }

$mod = "E:\Steam\steamapps\sourcemods\hl2rpm"
$shots = "$mod\screenshots"
$cfg = "$mod\cfg\config.cfg"

$useX64 = $false
if ($X64) {
    $useX64 = $true
} elseif ($X86) {
    $useX64 = $false
} elseif (Test-Path "$mod\gameinfo.txt") {
    $gi = Get-Content "$mod\gameinfo.txt" -Raw
    if ($gi -match '(?im)^\s*steamappid\s+"?243750"?\b') { $useX64 = $true }
}

$running = Get-Process hl2, hl2_win64 -ErrorAction SilentlyContinue
if ($running) {
    $names = ($running | Select-Object -ExpandProperty ProcessName -Unique) -join ", "
    throw "Game is already running ($names)"
}

if ($useX64) {
    $game = "E:\Steam\steamapps\common\Source SDK Base 2013 Multiplayer\hl2_win64.exe"
    $exeName = "hl2_win64.exe"
    $procName = "hl2_win64"
    if (-not (Test-Path "$mod\cfg\valve.rc")) {
        throw "Missing $mod\cfg\valve.rc (required in x64 MP-base mode so stuffcmds and +commands execute)"
    }
    $modeArgs = "-nojoy +m_rawinput 1 +cl_cloud_settings 0 +cl_localnetworkbackdoor 0"
} else {
    $game = "E:\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\hl2.exe"
    $exeName = "hl2.exe"
    $procName = "hl2"
    $modeArgs = ""
}
if (-not (Test-Path $game)) { throw "Game executable not found: $game" }

# --- config backup
$cfgBackup = "$env:TEMP\hl2rpm_config_backup_" + (Get-Date -Format "yyyyMMdd_HHmmss") + ".cfg"
if (Test-Path $cfg) { Copy-Item $cfg $cfgBackup -Force }

# --- screenshots: archive old ones
New-Item -ItemType Directory -Force $shots | Out-Null
$old = Get-ChildItem $shots -Filter *.jpg
if ($old) {
    $archive = "$env:TEMP\hl2rpm_shots_archive\" + (Get-Date -Format "yyyyMMdd_HHmmss")
    New-Item -ItemType Directory -Force $archive | Out-Null
    $old | Move-Item -Destination $archive
}

# --- steps
$tourArgs = ""
$stepsName = ""
if ($StepsFile -ne "" -or $Steps.Count -gt 0) {
    $stepsName = "_ai_steps.txt"
    $lines = @()
    if ($StepsFile -ne "") { $lines += Get-Content $StepsFile }
    $lines += $Steps
    Set-Content -Path "$mod\cfg\$stepsName" -Value $lines -Encoding ASCII
    $tourArgs = "+cl_weather_tour_map $Map +cl_weather_tour_script $stepsName"
} elseif ($BuiltinTour) {
    $tourArgs = "+cl_weather_tour_map $Map"
} elseif ($NoMap) {
    $tourArgs = ""
} else {
    $tourArgs = "+map $Map"
}

$logLen = 0
if (Test-Path "$mod\console.log") { $logLen = (Get-Item "$mod\console.log").Length }

$argsLine = (@("-game `"$mod`" -window -w $Width -h $Height -novid -condebug", $modeArgs, $tourArgs, $Extra) | Where-Object { $_ -ne "" }) -join " "
Write-Host "$exeName $argsLine" -ForegroundColor Cyan
$startTime = Get-Date
$p = Start-Process $game -ArgumentList $argsLine -PassThru

if ($CaptureAfter -gt 0) {
    . "$PSScriptRoot\capture_lib.ps1"
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $CaptureAfter -and -not $p.HasExited) { Start-Sleep -Milliseconds 500 }
    if (-not $p.HasExited) {
        $p.Refresh()
        $hwnd = Get-ProcessGameWindow -ProcessId $p.Id -ProcessNames @($procName)
        if ($CaptureOut -eq "") { $CaptureOut = "$env:TEMP\hl2rpm_capture.png" }
        if ($hwnd -ne [IntPtr]::Zero) {
            Save-WindowCapture $hwnd $CaptureOut
        } else {
            Write-Warning "Window handle is 0 for $exeName - could not capture window"
        }
        if ($tourArgs -eq "" -or $tourArgs -like "+map *") { Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }
    }
}

if (-not $p.HasExited) {
    if ($p.WaitForExit($TimeoutSec * 1000)) { } else { Write-Warning "TIMEOUT - killing $exeName"; $p.Kill(); Start-Sleep -Seconds 2 }
}
# --- cleanup. BEFORE anything is written to the pipeline: a caller that pipes this script into
# "Select-Object -First N" stops it at its N-th output line, and the user's config.cfg must be
# back by then (it once stayed with the test's r_hl2rpm_lens 0 / r_weather_motes 0).
if ($stepsName -ne "") { Remove-Item "$mod\cfg\$stepsName" -ErrorAction SilentlyContinue }
$cfgRestored = $false
if (-not $KeepConfig -and (Test-Path $cfgBackup)) {
    Copy-Item $cfgBackup $cfg -Force
    Remove-Item $cfgBackup
    $cfgRestored = $true
}

"exit code: 0x{0:X8} ({1})" -f $p.ExitCode, $exeName
if ($cfgRestored) { "config.cfg restored" }

# --- report newly written crash logs/dumps strictly by timestamp (read-only; NEVER delete/move E:\Steam\dumps\*)
$newCrashes = @()
if (Test-Path "$mod\crashes") {
    $newCrashes += Get-ChildItem "$mod\crashes" -Filter "crash_*" -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $startTime }
}
if (Test-Path "$env:LOCALAPPDATA\CrashDumps") {
    $newCrashes += Get-ChildItem "$env:LOCALAPPDATA\CrashDumps" -Filter "$exeName.*.dmp" -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $startTime }
}
if (Test-Path "E:\Steam\dumps") {
    $steamFilter = if ($useX64) { "crash_hl2_win64*.dmp" } else { "crash_hl2*.dmp" }
    $newCrashes += Get-ChildItem "E:\Steam\dumps" -Filter $steamFilter -File -ErrorAction SilentlyContinue |
        Where-Object { $_.LastWriteTime -ge $startTime -and ($useX64 -or $_.Name -notlike "crash_hl2_win64*") }
}
foreach ($c in ($newCrashes | Sort-Object LastWriteTime)) {
    "CRASH ARTIFACT: {0}  {1,8}  ({2:yyyy-MM-dd HH:mm:ss})" -f $c.FullName, $c.Length, $c.LastWriteTime
}

Get-ChildItem $shots -Filter *.jpg | ForEach-Object { "{0}  {1,8}" -f $_.FullName, $_.Length }

if (Test-Path "$mod\console.log") {
    $fs = [IO.File]::Open("$mod\console.log", 'Open', 'Read', 'ReadWrite')
    if ($fs.Length -ge $logLen) { $fs.Seek($logLen, 'Begin') | Out-Null }
    $sr = New-Object IO.StreamReader($fs)
    $text = $sr.ReadToEnd(); $sr.Close()
    $text -split "`n" | Where-Object { $_ -match $LogFilter -and $_ -notmatch "(?i)cheat cvar|caption|particle function|Parent cvar|materialsphere|mapbase_russian|motd" } | Select-Object -First 80
}
