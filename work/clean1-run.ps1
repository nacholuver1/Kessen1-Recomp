$ErrorActionPreference = 'Continue'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public struct RECT2 { public int L, T, R, B; }
public class Win2 {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT2 r);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
[Win2]::SetProcessDPIAware() | Out-Null
$root = 'F:\Kessen\k1proj'
$c = "$root\work\clean1"
$out = "$root\work\clean1-out"
Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $out | Out-Null
$t0 = Get-Date
$p = Start-Process -FilePath "$c\kessen1.exe" -ArgumentList "--iso `"F:\Kessen\Kessen (USA).iso`" --elf `"$root\game\SLUS_200.98`" --seconds 20 --player" -WorkingDirectory $c -RedirectStandardOutput "$out\stdout.log" -RedirectStandardError "$out\stderr.log" -PassThru
$h0 = $p.Handle
"pid $($p.Id)" | Set-Content "$out\times.txt"
function Shot($name) {
  $p.Refresh(); $h = $p.MainWindowHandle
  if ($h -eq [IntPtr]::Zero) { "$name no window" | Add-Content "$out\times.txt"; return }
  $r = New-Object RECT2; [Win2]::GetWindowRect($h, [ref]$r) | Out-Null
  $w = $r.R - $r.L; $ht = $r.B - $r.T
  if ($w -le 0 -or $ht -le 0) { "$name bad rect" | Add-Content "$out\times.txt"; return }
  $bmp = New-Object System.Drawing.Bitmap $w, $ht
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size)
  $bmp.Save("$out\$name.png", [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
  "$name ${w}x$ht at $((Get-Date) - $t0)" | Add-Content "$out\times.txt"
}
$pending = @(6, 12, 17)
while ($pending.Count -gt 0 -and -not $p.HasExited) {
  if (((Get-Date) - $t0).TotalSeconds -ge $pending[0]) { Shot "t$($pending[0])"; $pending = @($pending | Select-Object -Skip 1); continue }
  Start-Sleep -Milliseconds 300
}
if (-not $p.WaitForExit(60000)) { "force stop" | Add-Content "$out\times.txt"; Stop-Process -Id $p.Id -Force }
"exit=$($p.ExitCode) elapsed=$(((Get-Date) - $t0).TotalSeconds)" | Add-Content "$out\times.txt"
