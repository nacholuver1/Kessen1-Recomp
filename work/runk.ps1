param([string]$Name='run14',[int]$Seconds=60,[string]$ExtraEnv='',[string]$Presses='',[string]$Script='',[int]$ShotEvery=3,[switch]$Lean,[string]$Gs = "pcsx2",[string]$ShotTimes="",[string]$Spu2="toolkit",[string]$ExtraArgs="",[string]$Affinity="")
$ErrorActionPreference = 'Continue'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public struct RECT { public int L, T, R, B; }
public class Win {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, UIntPtr e);
}
"@
[Win]::SetProcessDPIAware() | Out-Null
$root = Split-Path $PSScriptRoot   # project folder
$iso = Join-Path (Split-Path $root) 'Kessen (USA).iso'
$run = "$root\work\$Name"
New-Item -ItemType Directory -Force "$run", "$run\fbshots", "$run\cwd", "$run\shots", "$run\mcbak" | Out-Null
Copy-Item "$root\game\mc0" "$run\mcbak\mc0" -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item "$root\game\mc1" "$run\mcbak\mc1" -Recurse -Force -ErrorAction SilentlyContinue
$exe = "$root\out\k1\Release\kessen1.exe"
if (-not $Lean) {
$env:K1_THREAD_LOG = '1'
$env:K1_MPEG_LOG = '1'
$env:K1_B0_LOG = 'all'
$env:K1_GS_LOG = '1'
$env:PS2X_WATCH = '0x92b290,0x92b294,0x4b12c0,0x3fd610,0x3fd614'
}
$env:PS2X_MISSING_TARGET_DIALOG = '0'
$env:PS2X_PERF_LOG = '1'
if (-not $Lean) {
$env:K1_GS_DIAG = '1'
$env:K1_CD_LOG = '1'
}
$env:K1_GS_DIAG_DIR = $run
foreach ($kv in ($ExtraEnv -split ';')) { if ($kv -match '^(\w+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] } }
$args1 = "--iso `"$iso`" --elf `"$root\game\SLUS_200.98`" --seconds $Seconds --gs $Gs --spu2 $Spu2 $ExtraArgs"
if ($Script -ne '') { $args1 += " --input `"$Script`" --shots-dir `"$run\fbshots`" --shot-every $ShotEvery" }
$t0 = Get-Date
"start $($t0.ToString('o'))" | Out-File "$run\times.txt"
$p = Start-Process -FilePath $exe -ArgumentList $args1 -WorkingDirectory "$run\cwd" -RedirectStandardOutput "$run\stdout.log" -RedirectStandardError "$run\stderr.log" -PassThru
$p.PriorityClass = 'BelowNormal'
if ($Affinity -ne '') { $p.ProcessorAffinity = [IntPtr][Convert]::ToInt64($Affinity,16); "affinity $Affinity" | Add-Content "$run\times.txt" }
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
$pressList = @(); foreach ($pr in ($Presses -split ',')) { if ($pr -match '^([\d.]+):([\d.]+)$') { $pressList += ,@([double]$Matches[1],[double]$Matches[2],0) } }
$clicked = $false
$lastHb = 0; $base = $null; $changed = $false; $pending = @(10,20,25,30,35,40,45,55); if ($ShotTimes -ne "") { $pending = @($pending + @($ShotTimes -split "," | ForEach-Object { [int]$_ }) | Sort-Object) }
while ($pending.Count -gt 0 -and -not $p.HasExited) {
  $el = ((Get-Date) - $t0).TotalSeconds
  if ($el -ge $pending[0]) { Shot "t$($pending[0])"; $pending = @($pending | Select-Object -Skip 1); continue }
  if (-not $clicked -and $el -ge 8) {
    $clicked = $true; $p.Refresh(); $h = $p.MainWindowHandle
    if ($h -ne [IntPtr]::Zero) { $r = New-Object RECT; [Win]::GetWindowRect($h, [ref]$r) | Out-Null
      [Win]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 200
      [Win]::SetCursorPos([int](($r.L + $r.R)/2), [int]($r.T + ($r.B - $r.T)*0.6)) | Out-Null
      [Win]::mouse_event(2,0,0,0,[UIntPtr]::Zero); [Win]::mouse_event(4,0,0,0,[UIntPtr]::Zero)
      "clicked window at $([int]$el)" | Add-Content "$run\times.txt" }
  }
  foreach ($pr in $pressList) {
    if ($pr[2] -eq 0 -and $el -ge $pr[0]) { $pr[2] = 1; [Win]::keybd_event(0x0D,0x1C,0,[UIntPtr]::Zero); "key down at $([int]$el)" | Add-Content "$run\times.txt" }
    elseif ($pr[2] -eq 1 -and $el -ge ($pr[0] + $pr[1])) { $pr[2] = 2; [Win]::keybd_event(0x0D,0x1C,2,[UIntPtr]::Zero); "key up at $([int]$el)" | Add-Content "$run\times.txt" }
  }
  if (-not $changed -and $el -ge 3) {
    $sg = Sig
    if ($sg) { if ($null -eq $base) { $base = $sg } elseif ($sg -ne $base) { Shot 'change'; $changed = $true } }
  }
  if (($el - $lastHb) -ge 1) { $lastHb = $el; $p.Refresh(); "hb $([int]$el) cpu=$([math]::Round($p.TotalProcessorTime.TotalSeconds,1)) resp=$($p.Responding)" | Add-Content "$run\hb.txt" }
  Start-Sleep -Milliseconds 400
}
while (((Get-Date) - $t0).TotalSeconds -lt ($Seconds + 6) -and -not $p.HasExited) { Start-Sleep -Milliseconds 300 }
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

foreach ($m in 'mc0','mc1') { if (Test-Path "$run\mcbak\$m") { Remove-Item "$root\game\$m" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$run\mcbak\$m" "$root\game\$m" -Recurse -Force } }
