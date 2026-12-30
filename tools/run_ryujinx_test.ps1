param(
    [int]$Seconds = 30,
    [string]$ScreenshotPath = 'e:\!port\Hyper_Front_Offline\.tmp\ryujinx_boot.png',
    [string]$RyujinxExe = ''
)

$ErrorActionPreference = 'Stop'
$root = 'e:\!port\Hyper_Front_Offline'
$tmp  = Join-Path $root '.tmp'
$env:TEMP = $tmp
$env:TMP  = $tmp
New-Item -ItemType Directory -Force -Path $tmp | Out-Null

# Auto-detect Ryujinx (prefer portable install on E: to keep C: clean)
if (-not $RyujinxExe) {
    $candidates = @(
        'E:\!port\sekiro\ryujinx\bin\Ryujinx.exe',
        'C:\Users\Admin\Desktop\ryujinx-canary-1.3.268-win_x64\publish\Ryujinx.exe'
    )
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c) { $RyujinxExe = $c; break }
    }
}
if (-not $RyujinxExe -or -not (Test-Path -LiteralPath $RyujinxExe)) {
    throw "Ryujinx.exe not found."
}

$ryuDir = Split-Path -Parent $RyujinxExe
$binLogs = Join-Path $ryuDir 'Logs'
$appData = Join-Path $env:APPDATA 'Ryujinx'
$portableRoot = Join-Path (Split-Path -Parent $ryuDir) 'portable'
# Ryujinx Canary 1.4.18 in bin/ runs in UserProfile mode unless portable/ sits beside Ryujinx.exe
if (Test-Path -LiteralPath (Join-Path $ryuDir 'portable\prod.keys')) {
    $dataDir = Join-Path $ryuDir 'portable'
    $ryuLogsDir = Join-Path $dataDir 'Logs'
} else {
    $dataDir = $appData
    $ryuLogsDir = if (Test-Path -LiteralPath $binLogs) { $binLogs } else { Join-Path $dataDir 'Logs' }
}
$sdSwitch   = Join-Path $dataDir 'sdcard\switch'
$junc       = Join-Path $sdSwitch 'Hyper-Front-nx'
$swTarget   = Join-Path $root 'switch\Hyper-Front-nx'
$nro        = Join-Path $swTarget 'Hyper-Front-nx.nro'
$hfLogsDir  = Join-Path $swTarget 'logs'

if (-not (Test-Path -LiteralPath $nro)) { throw "NRO not found: $nro" }

# Ensure 0-byte NTFS Junction: <ryujinx>/sdcard/switch/Hyper-Front-nx -> e:\!port\Hyper_Front_Offline\switch\Hyper-Front-nx
New-Item -ItemType Directory -Force -Path $sdSwitch | Out-Null
if (Test-Path -LiteralPath $junc) {
    $item = Get-Item -LiteralPath $junc -Force
    if (-not ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        Remove-Item -LiteralPath $junc -Recurse -Force
        New-Item -ItemType Junction -Path $junc -Target $swTarget | Out-Null
        Write-Output "[ryu] Replaced dir with Junction: $junc -> $swTarget"
    } else {
        Write-Output "[ryu] Junction active: $junc -> $($item.Target)"
    }
} else {
    New-Item -ItemType Junction -Path $junc -Target $swTarget | Out-Null
    Write-Output "[ryu] Created Junction: $junc -> $swTarget"
}

Get-Process -Name 'Ryujinx' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

New-Item -ItemType Directory -Force -Path $hfLogsDir, (Join-Path $hfLogsDir 'shaders'), (Join-Path $hfLogsDir 'dumped_shaders') | Out-Null
Get-ChildItem -LiteralPath $hfLogsDir -File -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue

$startTime = Get-Date
$stdout = Join-Path $tmp 'ryu_stdout.txt'
$stderr = Join-Path $tmp 'ryu_stderr.txt'
Remove-Item -Force -ErrorAction SilentlyContinue $stdout, $stderr

Write-Output "[ryu] Launching $RyujinxExe (data=$dataDir) with $nro (${Seconds}s)..."
$proc = Start-Process -FilePath $RyujinxExe -ArgumentList "`"$nro`"" -WorkingDirectory $ryuDir -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr

$deadline = $startTime.AddSeconds($Seconds)
while ((Get-Date) -lt $deadline) {
    if ($proc.HasExited) {
        Write-Output "[ryu] Exited early after $([math]::Round(((Get-Date) - $startTime).TotalSeconds, 1))s (code=$($proc.ExitCode))"
        break
    }
    Start-Sleep -Milliseconds 500
}

if (-not $proc.HasExited -and $ScreenshotPath) {
    try {
        Add-Type -AssemblyName System.Drawing
        Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public class HfWinRect {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
}
"@
        $proc.Refresh()
        if ($proc.MainWindowHandle -ne [IntPtr]::Zero) {
            $r = New-Object HfWinRect+RECT
            [HfWinRect]::GetWindowRect($proc.MainWindowHandle, [ref]$r) | Out-Null
            $w = $r.Right - $r.Left
            $h = $r.Bottom - $r.Top
            if ($w -gt 0 -and $h -gt 0) {
                $bmp = New-Object System.Drawing.Bitmap $w, $h
                $g = [System.Drawing.Graphics]::FromImage($bmp)
                $hdc = $g.GetHdc()
                $ok = [HfWinRect]::PrintWindow($proc.MainWindowHandle, $hdc, 2)
                $g.ReleaseHdc($hdc)
                $g.Dispose()
                New-Item -ItemType Directory -Force -Path (Split-Path -Parent $ScreenshotPath) | Out-Null
                $bmp.Save($ScreenshotPath, [System.Drawing.Imaging.ImageFormat]::Png)
                $bmp.Dispose()
                Write-Output "[ryu] Saved screenshot: $ScreenshotPath (${w}x${h}, PrintWindow=$ok)"
            }
        }
    } catch {
        Write-Output "[ryu/WARN] Screenshot failed: $($_.Exception.Message)"
    }
}

if (-not $proc.HasExited) {
    try {
        $null = $proc.CloseMainWindow()
        if (-not $proc.WaitForExit(3000)) { $proc.Kill() }
    } catch {}
    Write-Output "[ryu] Stopped Ryujinx after ${Seconds}s."
}

Write-Output "`n=== HYPER-FRONT-NX LOGS ($hfLogsDir) ==="
$files = Get-ChildItem -LiteralPath $hfLogsDir -File -ErrorAction SilentlyContinue
if (-not $files) {
    Write-Output "(no log files created in $hfLogsDir)"
}
foreach ($f in $files) {
    Write-Output "--- $($f.Name) ($($f.Length) B) ---"
    $lines = Get-Content -LiteralPath $f.FullName -ErrorAction SilentlyContinue
    if ($lines.Count -gt 120) {
        Write-Output "  [HEAD 60]"; $lines | Select-Object -First 60 | Write-Output
        Write-Output "  [... $($lines.Count - 120) skipped ...]"
        Write-Output "  [TAIL 60]"; $lines | Select-Object -Last 60 | Write-Output
    } else {
        $lines | Write-Output
    }
}

$sh1 = (Get-ChildItem -LiteralPath (Join-Path $hfLogsDir 'shaders') -File -ErrorAction SilentlyContinue | Measure-Object).Count
$sh2 = (Get-ChildItem -LiteralPath (Join-Path $hfLogsDir 'dumped_shaders') -File -ErrorAction SilentlyContinue | Measure-Object).Count
Write-Output "`n=== DUMPED SHADERS: shaders=$sh1 dumped_shaders=$sh2 ==="

Write-Output "`n=== NEWEST RYUJINX LOG ($ryuLogsDir) ==="
$newLog = Get-ChildItem -LiteralPath $ryuLogsDir -File -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -ge $startTime.AddSeconds(-3) } |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($newLog) {
    Write-Output "Log file: $($newLog.FullName)"
    $rl = Get-Content -LiteralPath $newLog.FullName -ErrorAction SilentlyContinue
    $rl | Select-String '\|E\||Crash|Abort|Fatal|Exception|Application Load|Nro|CodeMemory|Hyper|deko|dkgles' | Select-Object -First 60 | ForEach-Object { $_.Line }
} else {
    Write-Output "(no new Ryujinx log found)"
}
if ((Test-Path $stderr) -and ((Get-Item $stderr).Length -gt 0)) {
    Write-Output "`n=== RYUJINX STDERR (first 30 lines) ==="
    Get-Content $stderr | Select-Object -First 30
}
