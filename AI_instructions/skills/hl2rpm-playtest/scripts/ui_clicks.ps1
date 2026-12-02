<#
Drives the game UI with mouse clicks/keys and captures the window after each
action (menus, Options dialog, in-game VGUI panels).

  .\ui_clicks.ps1 -Actions "wait:25", "click:141,557", "wait:3", "shot", "click:1010,320", "wait:2", "shot"
  .\ui_clicks.ps1 -Map test_deferred -Actions "wait:40", "key:F1", "wait:2", "shot", "key:ESCAPE", "shot"

Actions (executed in order):
  wait:<sec>           sleep
  click:<x>,<y>        left click at window coordinates as seen in the captures
                       (the capture includes the title bar; top-left = 0,0)
  rclick:<x>,<y>       right click
  drag:<x1>,<y1>,<x2>,<y2>  left button down at 1, move there in steps, up
  wheel:<x>,<y>,<n>    turn the mouse wheel n notches (negative - toward you) at the point
  key:<NAME>           tap a key (VK name: F1, ESCAPE, RETURN, TAB, SPACE, A..Z, 0..9, OEM_3 = tilde)
  type:<text>          type text (ASCII)
  shot                 capture -> <OutDir>\ui_<n>.png
Always ends with a capture and closes the game. config.cfg is backed up/restored.
#>
param(
    [string[]]$Actions = @(),
    [string]$Map = "",
    [string]$Extra = "",
    [string]$OutDir = "$env:TEMP\hl2rpm_ui",
    [int]$Width = 1600,
    [int]$Height = 900,
    [switch]$X64,
    [switch]$X86
)
if ($X64 -and $X86) { throw "Specify at most one of -X64 or -X86" }
. "$PSScriptRoot\capture_lib.ps1"
if (-not ("HL2RPMInput" -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class HL2RPMInput {
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint f, IntPtr e);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern short VkKeyScan(char c);
}
"@
}
$mod = "E:\Steam\steamapps\sourcemods\hl2rpm"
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

New-Item -ItemType Directory -Force $OutDir | Out-Null
$cfgBackup = "$env:TEMP\hl2rpm_ui_config_backup.cfg"
if (Test-Path "$mod\cfg\config.cfg") { Copy-Item "$mod\cfg\config.cfg" $cfgBackup -Force }

$mapArg = ""
if ($Map -ne "") { $mapArg = "+map $Map" }
$startTime = Get-Date
$p = Start-Process $game -ArgumentList "-game `"$mod`" -window -w $Width -h $Height -novid -condebug $modeArgs $mapArg $Extra" -PassThru
Start-Sleep -Seconds 3

$vk = @{ F1 = 0x70; F2 = 0x71; F5 = 0x74; F9 = 0x78; ESCAPE = 0x1B; RETURN = 0x0D; TAB = 0x09; SPACE = 0x20; OEM_3 = 0xC0;
         LEFT = 0x25; UP = 0x26; RIGHT = 0x27; DOWN = 0x28; SHIFT = 0x10; CONTROL = 0x11 }
$n = 0
function Get-GameWindowHandle {
    $p.Refresh()
    if (-not $p.HasExited) {
        $h = Get-ProcessGameWindow -ProcessId $p.Id -ProcessNames @($procName)
        if ($h -ne [IntPtr]::Zero) { return $h }
    }
    return (Get-ProcessGameWindow -ProcessNames @($procName))
}
function Shot {
    $hwnd = Get-GameWindowHandle
    $path = Join-Path $OutDir ("ui_{0}.png" -f $script:n)
    if ($hwnd -ne [IntPtr]::Zero) {
        Save-WindowCapture $hwnd $path
    } else {
        Write-Warning "Window handle is 0 for $exeName - skipped capture $path"
    }
    $script:n++
}
function WinOrigin {
    $hwnd = Get-GameWindowHandle
    $r = New-Object HL2RPMWinCap+RECT
    if ($hwnd -ne [IntPtr]::Zero) {
        [HL2RPMWinCap]::GetWindowRect($hwnd, [ref]$r) | Out-Null
        [HL2RPMInput]::SetForegroundWindow($hwnd) | Out-Null
    }
    Start-Sleep -Milliseconds 200
    return $r
}
function TapKey([byte]$code) {
    [HL2RPMInput]::keybd_event($code, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 60
    [HL2RPMInput]::keybd_event($code, 0, 2, [IntPtr]::Zero); Start-Sleep -Milliseconds 60
}

foreach ($a in $Actions) {
    if ($p.HasExited) { Write-Warning "game exited early"; break }
    $kind, $arg = $a -split ":", 2
    switch ($kind) {
        "wait"  { Start-Sleep -Milliseconds ([int]([double]$arg * 1000)) }
        "shot"  { Shot }
        { $_ -in "click", "rclick" } {
            $x, $y = $arg -split ","
            $r = WinOrigin
            [HL2RPMInput]::SetCursorPos($r.Left + [int]$x, $r.Top + [int]$y) | Out-Null
            Start-Sleep -Milliseconds 150
            if ($kind -eq "click") { $dn = 2; $up = 4 } else { $dn = 8; $up = 16 }
            [HL2RPMInput]::mouse_event($dn, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 70
            [HL2RPMInput]::mouse_event($up, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 150
        }
        "move" {
            # hover without a click (a small wiggle: the game sees a movement)
            $x, $y = ($arg -split ",") | ForEach-Object { [int]$_ }
            $r = WinOrigin
            [HL2RPMInput]::SetCursorPos($r.Left + $x - 6, $r.Top + $y) | Out-Null
            Start-Sleep -Milliseconds 80
            [HL2RPMInput]::SetCursorPos($r.Left + $x, $r.Top + $y) | Out-Null
            Start-Sleep -Milliseconds 150
        }
        "drag" {
            $x1, $y1, $x2, $y2 = ($arg -split ",") | ForEach-Object { [int]$_ }
            $r = WinOrigin
            [HL2RPMInput]::SetCursorPos($r.Left + $x1, $r.Top + $y1) | Out-Null
            Start-Sleep -Milliseconds 200
            [HL2RPMInput]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 120
            for ($i = 1; $i -le 12; $i++) {
                [HL2RPMInput]::SetCursorPos($r.Left + $x1 + ($x2 - $x1) * $i / 12, $r.Top + $y1 + ($y2 - $y1) * $i / 12) | Out-Null
                Start-Sleep -Milliseconds 50
            }
            [HL2RPMInput]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 150
        }
        "wheel" {
            $x, $y, $w = ($arg -split ",") | ForEach-Object { [int]$_ }
            $r = WinOrigin
            [HL2RPMInput]::SetCursorPos($r.Left + $x, $r.Top + $y) | Out-Null
            Start-Sleep -Milliseconds 200
            for ($i = 0; $i -lt [Math]::Abs($w); $i++) {
                [HL2RPMInput]::mouse_event(0x800, 0, 0, [uint32]([int][Math]::Sign($w) * 120 -band 0xFFFFFFFFL), [IntPtr]::Zero)
                Start-Sleep -Milliseconds 80
            }
        }
        "key" {
            WinOrigin | Out-Null
            if ($vk.ContainsKey($arg)) { $code = $vk[$arg] } else { $code = [byte][char]$arg.ToUpper() }
            TapKey ([byte]$code)
        }
        "type" {
            WinOrigin | Out-Null
            foreach ($c in $arg.ToCharArray()) { TapKey ([byte]([HL2RPMInput]::VkKeyScan($c) -band 0xFF)) }
        }
    }
}
if (-not $p.HasExited) { Shot; Stop-Process -Id $p.Id -Force; Start-Sleep -Seconds 2 }
if (Test-Path $cfgBackup) {
    Copy-Item $cfgBackup "$mod\cfg\config.cfg" -Force
    Remove-Item $cfgBackup -ErrorAction SilentlyContinue
}
# Report newly written crash logs/dumps strictly by timestamp (read-only; NEVER delete/move E:\Steam\dumps\*)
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
"captures in $OutDir"
