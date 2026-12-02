# HL2RPM photo tour runner: starts the mod with +cl_weather_tour_map <map> <extra args>,
# waits for it to quit, lists the screenshots and the interesting console.log lines.
# Example: .\run_tour.ps1 -Map test_deferred -Extra "+cl_weather_tour_script my_steps.txt"
# Don't pass FCVAR_ARCHIVE convars in -Extra (they end up in cfg\config.cfg).
param(
    [string]$Map = "test_deferred",
    [string]$Extra = "",
    [int]$TimeoutSec = 480,
    [switch]$X64,
    [switch]$X86
)
$mod = "E:\Steam\steamapps\sourcemods\hl2rpm"
$running = Get-Process hl2, hl2_win64 -ErrorAction SilentlyContinue
if ($running) {
    Write-Error "hl2/hl2_win64 is already running (PID $($running.Id -join ', ')). Wait or close it first."
    exit 2
}
$shots = "$mod\screenshots"
New-Item -ItemType Directory -Force $shots | Out-Null
# previous screenshots go outside the mod folder (it is zipped for releases)
$archive = "$env:TEMP\hl2rpm_tour_archive\" + (Get-Date -Format "yyyyMMdd_HHmmss")
$old = Get-ChildItem $shots -Filter *.jpg
if ($old) { New-Item -ItemType Directory -Force $archive | Out-Null; $old | Move-Item -Destination $archive }

$logLen = 0
if (Test-Path "$mod\console.log") { $logLen = (Get-Item "$mod\console.log").Length }

$useX64 = $false
if ($X64) { $useX64 = $true }
elseif (-not $X86 -and (Test-Path "$mod\gameinfo.txt") -and ((Get-Content "$mod\gameinfo.txt" -Raw) -match '(?im)^\s*steamappid\s+243750\b')) {
    $useX64 = $true
}

if ($useX64) {
    $game = "E:\Steam\steamapps\common\Source SDK Base 2013 Multiplayer\hl2_win64.exe"
    $args = "-game `"$mod`" -window -w 1600 -h 900 -novid -condebug -nojoy +m_rawinput 1 +cl_cloud_settings 0 +cl_localnetworkbackdoor 0 +cl_weather_tour_map $Map $Extra"
} else {
    $game = "E:\Steam\steamapps\common\Source SDK Base 2013 Singleplayer\hl2.exe"
    $args = "-game `"$mod`" -window -w 1600 -h 900 -novid -condebug +cl_weather_tour_map $Map $Extra"
}
$p = Start-Process $game -ArgumentList $args -PassThru
if ($p.WaitForExit($TimeoutSec * 1000)) { "exit code: 0x{0:X8}" -f $p.ExitCode } else { "TIMEOUT - killing"; $p.Kill() }

Get-ChildItem $shots -Filter *.jpg | ForEach-Object { "{0}  {1,8}" -f $_.Name, $_.Length }

# new console output, filtered
$fs = [IO.File]::Open("$mod\console.log", 'Open', 'Read', 'ReadWrite')
$fs.Seek($logLen, 'Begin') | Out-Null
$sr = New-Object IO.StreamReader($fs)
$text = $sr.ReadToEnd(); $sr.Close()
$text -split "`n" | Where-Object { $_ -match "(?i)error|warning|weather|unknown|fail|unexpected|not a texture|crash|assert|exception|\[tour\]" -and $_ -notmatch "(?i)cheat cvar|caption|particle function|Parent cvar|materialsphere|abovewater|defaultcubemap|mapbase_russian|motd" } | Select-Object -First 60
