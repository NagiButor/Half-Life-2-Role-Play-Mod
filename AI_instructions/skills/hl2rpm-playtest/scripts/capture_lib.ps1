# Window capture that works for the game window (DirectX) and VGUI menus,
# unlike the in-game "jpeg" command which is black outside of a map.
Add-Type -AssemblyName System.Drawing
if (-not ("HL2RPMWinCap" -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class HL2RPMWinCap {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@
}
if (-not ("HL2RPMWinFind" -as [type])) {
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class HL2RPMWinFind {
  public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

  public static IntPtr FindLargestVisibleWindow(int targetPid) {
    IntPtr best = IntPtr.Zero;
    long bestArea = 0;
    EnumWindows((hWnd, lParam) => {
      uint pid = 0;
      GetWindowThreadProcessId(hWnd, out pid);
      if ((int)pid != targetPid) return true;
      if (!IsWindowVisible(hWnd)) return true;
      RECT r;
      if (!GetWindowRect(hWnd, out r)) return true;
      int w = r.Right - r.Left;
      int h = r.Bottom - r.Top;
      if (w >= 320 && h >= 240) {
        long area = (long)w * (long)h;
        if (area > bestArea) {
          bestArea = area;
          best = hWnd;
        }
      }
      return true;
    }, IntPtr.Zero);
    return best;
  }
}
"@
}
if (-not ("HL2RPMWgcCap" -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public class HL2RPMWgcCap {
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  private static extern IntPtr LoadLibraryW(string lpFileName);

  [DllImport("wgc_capture.dll", CallingConvention = CallingConvention.Cdecl)]
  private static extern int CaptureWindowWGC(IntPtr hWnd, [MarshalAs(UnmanagedType.LPWStr)] string outPngPath, out int outW, out int outH);

  private static bool _loaded = false;

  public static int CaptureWindowToPng(string dllPath, IntPtr hWnd, string outPngPath, out int outW, out int outH) {
    outW = 0;
    outH = 0;
    if (IntPtr.Size != 8) return -100;
    if (!_loaded) {
      if (string.IsNullOrEmpty(dllPath) || !System.IO.File.Exists(dllPath)) return -101;
      IntPtr mod = LoadLibraryW(dllPath);
      if (mod == IntPtr.Zero) return -102;
      _loaded = true;
    }
    return CaptureWindowWGC(hWnd, outPngPath, out outW, out outH);
  }

  public static bool IsBitmapAllBlack(Bitmap bmp) {
    if (bmp == null || bmp.Width <= 0 || bmp.Height <= 0) return true;
    Rectangle rect = new Rectangle(0, 0, bmp.Width, bmp.Height);
    BitmapData data = bmp.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
    try {
      int w = bmp.Width;
      int h = bmp.Height;
      byte[] row = new byte[w * 4];
      for (int y = 0; y < h; y++) {
        IntPtr rowPtr = IntPtr.Add(data.Scan0, y * data.Stride);
        Marshal.Copy(rowPtr, row, 0, w * 4);
        for (int i = 0; i < w * 4; i += 4) {
          if (row[i] != 0 || row[i + 1] != 0 || row[i + 2] != 0) {
            return false;
          }
        }
      }
      return true;
    } finally {
      bmp.UnlockBits(data);
    }
  }
}
"@
}
$Global:HL2RPMWgcDllPath = Join-Path $PSScriptRoot "wgc_capture.dll"
# the desktop runs at 125 % DPI: without this the capture is cropped/scaled
[HL2RPMWinCap]::SetProcessDPIAware() | Out-Null

# Finds the real game window (>= 320x240, largest visible HWND for the PID),
# skipping SDL2's 50x50 helper MainWindowHandle on hl2_win64.exe.
function Get-ProcessGameWindow([int]$ProcessId = 0, [string[]]$ProcessNames = @()) {
    if ($ProcessId -gt 0) {
        $h = [HL2RPMWinFind]::FindLargestVisibleWindow($ProcessId)
        if ($h -ne [IntPtr]::Zero) { return $h }
    }
    if ($ProcessNames -and $ProcessNames.Count -gt 0) {
        foreach ($proc in (Get-Process $ProcessNames -ErrorAction SilentlyContinue)) {
            $h = [HL2RPMWinFind]::FindLargestVisibleWindow($proc.Id)
            if ($h -ne [IntPtr]::Zero) { return $h }
        }
    }
    return [IntPtr]::Zero
}

function Save-WindowCapture([IntPtr]$h, [string]$path) {
    $r = New-Object HL2RPMWinCap+RECT
    [HL2RPMWinCap]::GetWindowRect($h, [ref]$r) | Out-Null
    $w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
    if ($w -le 0 -or $hh -le 0) {
        Write-Warning "Invalid window rect (${w}x${hh}) for $path"
        return
    }
    $bmp = New-Object System.Drawing.Bitmap $w, $hh
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [HL2RPMWinCap]::PrintWindow($h, $hdc, 2) | Out-Null   # 2 = PW_RENDERFULLCONTENT
    $g.ReleaseHdc($hdc); $g.Dispose()
    # D3D9Ex SDL2 windows (hl2_win64.exe) return all-black from GDI PrintWindow;
    # fall back to strictly per-HWND Windows.Graphics.Capture (CreateForWindow).
    if ([HL2RPMWgcCap]::IsBitmapAllBlack($bmp) -and $Global:HL2RPMWgcDllPath -and (Test-Path $Global:HL2RPMWgcDllPath)) {
        $cw = 0; $ch = 0
        $fullOut = [System.IO.Path]::GetFullPath($path)
        $parentDir = [System.IO.Path]::GetDirectoryName($fullOut)
        if ($parentDir -and -not (Test-Path $parentDir)) {
            New-Item -ItemType Directory -Force $parentDir | Out-Null
        }
        $rc = [HL2RPMWgcCap]::CaptureWindowToPng($Global:HL2RPMWgcDllPath, $h, $fullOut, [ref]$cw, [ref]$ch)
        if ($rc -eq 0 -and (Test-Path $fullOut)) {
            $bmp.Dispose()
            return "saved $path (${cw}x${ch}) [wgc]"
        }
        Write-Warning "WGC per-HWND fallback returned $rc for $path; saving PrintWindow bitmap"
    }
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    "saved $path (${w}x${hh})"
}
