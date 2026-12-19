$ErrorActionPreference = 'Continue'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public struct RECT { public int L, T, R, B; }
public class Win {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
[Win]::SetProcessDPIAware() | Out-Null
$root = 'E:\Kessen\k1proj'
$run = "$root\work\run12b"
New-Item -ItemType Directory -Force "$run", "$run\cwd", "$run\shots", "$run\mcbak" | Out-Null
Copy-Item "$root\game\mc0" "$run\mcbak\mc0" -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item "$root\game\mc1" "$run\mcbak\mc1" -Recurse -Force -ErrorAction SilentlyContinue
$exe = "$root\out\k1\Release\kessen1.exe"
$env:K1_THREAD_LOG = '1'
$env:K1_MPEG_LOG = '1'
$env:K1_B0_LOG = 'all'
$env:K1_GS_LOG = '1'
$env:PS2X_WATCH = '0x92b290,0x92b294,0x4b12c0,0x3fd610,0x3fd614'
$env:PS2X_MISSING_TARGET_DIALOG = '0'
$env:PS2X_PERF_LOG = '1'
$args1 = "--iso `"E:\Kessen\Kessen (USA).iso`" --elf `"$root\game\SLUS_200.98`" --seconds 50 --gs cpu --spu2 toolkit"
$t0 = Get-Date
"start $($t0.ToString('o'))" | Out-File "$run\times.txt"
$p = Start-Process -FilePath $exe -ArgumentList $args1 -WorkingDirectory "$run\cwd" -RedirectStandardOutput "$run\stdout.log" -RedirectStandardError "$run\stderr.log" -PassThru
$p.PriorityClass = 'BelowNormal'
"pid $($p.Id)" | Add-Content "$run\times.txt"
function Shot($name) {
  $p.Refresh()
  $h = $p.MainWindowHandle
  if ($h -eq [IntPtr]::Zero) { "$name no window" | Add-Content "$run\times.txt"; return }
  $r = New-Object RECT
  [Win]::GetWindowRect($h, [ref]$r) | Out-Null
  $w = $r.R - $r.L; $ht = $r.B - $r.T
  if ($w -le 0 -or $ht -le 0) { "$name bad rect" | Add-Content "$run\times.txt"; return }
  $bmp = New-Object System.Drawing.Bitmap $w, $ht
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size)
  $bmp.Save("$run\shots\$name.png", [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
  "$name ${w}x$ht at $((Get-Date) - $t0)" | Add-Content "$run\times.txt"
}
function Sig() {
  $p.Refresh(); $h = $p.MainWindowHandle
  if ($h -eq [IntPtr]::Zero) { return $null }
  $r = New-Object RECT; [Win]::GetWindowRect($h, [ref]$r) | Out-Null
  $w = $r.R - $r.L; $ht = $r.B - $r.T
  if ($w -le 0 -or $ht -le 0) { return $null }
  $bmp = New-Object System.Drawing.Bitmap $w, $ht
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size)
  $sb = New-Object System.Text.StringBuilder
  for ($y = 40; $y -lt $ht; $y += [Math]::Max(1,[int]($ht/12))) { for ($x = 0; $x -lt $w; $x += [Math]::Max(1,[int]($w/12))) { [void]$sb.Append($bmp.GetPixel($x,$y).ToArgb()); [void]$sb.Append(',') } }
  $g.Dispose(); $bmp.Dispose(); return $sb.ToString()
}
$lastHb = 0; $base = $null; $changed = $false; $pending = @(10,20,25,30,35,40,45)
while ($pending.Count -gt 0 -and -not $p.HasExited) {
  $el = ((Get-Date) - $t0).TotalSeconds
  if ($el -ge $pending[0]) { Shot "t$($pending[0])"; $pending = @($pending | Select-Object -Skip 1); continue }
  if (-not $changed -and $el -ge 3) {
    $sg = Sig
    if ($sg) { if ($null -eq $base) { $base = $sg } elseif ($sg -ne $base) { Shot 'change'; $changed = $true } }
  }
  if (($el - $lastHb) -ge 1) { $lastHb = $el; $p.Refresh(); "hb $([int]$el) cpu=$([math]::Round($p.TotalProcessorTime.TotalSeconds,1)) resp=$($p.Responding)" | Add-Content "$run\hb.txt" }
  Start-Sleep -Milliseconds 400
}
while (((Get-Date) - $t0).TotalSeconds -lt 56 -and -not $p.HasExited) { Start-Sleep -Milliseconds 300 }
if (-not $p.HasExited) { Shot "end1"; Start-Sleep -Milliseconds 700; Shot "end2" }
if (-not $p.HasExited) {
  "closing window at $((Get-Date) - $t0)" | Add-Content "$run\times.txt"
  $p.CloseMainWindow() | Out-Null
  $p.WaitForExit(8000) | Out-Null
}
if (-not $p.HasExited) { "force stop pid $($p.Id)" | Add-Content "$run\times.txt"; Stop-Process -Id $p.Id -Force }
$p.WaitForExit()
"stop $((Get-Date).ToString('o')) exit=$($p.ExitCode) elapsed=$(((Get-Date) - $t0).TotalSeconds)" | Add-Content "$run\times.txt"
Get-Process kessen1 -ErrorAction SilentlyContinue | Out-String | Add-Content "$run\times.txt"
