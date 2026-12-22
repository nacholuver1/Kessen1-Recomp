# Longer scripted run of the final 1.0.0 zip's exe in the clean folder (user-approved 2026-12-22, 1 launch, hands off).
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
$dir = "$root\work\cf-$([char]0xDC)n$([char]0xEF)3"
$iso = Join-Path (Split-Path $root) 'Kessen (USA).iso'
$out = "$root\work\cf3_s30"
if (-not (Test-Path "$dir\kessen1.exe")) { Write-Host "no clean folder"; exit 2 }
if (Test-Path $out) { Write-Host "output folder exists, stop"; exit 2 }
New-Item -ItemType Directory -Force "$out", "$dir\fbshots" | Out-Null
$env:PS2X_PERF_LOG = '1'
$env:PS2X_WATCH = '0x3fd610,0x3fd614'
$env:PS2X_MISSING_TARGET_DIALOG = '0'
$script = (Get-Content -LiteralPath "$root\work\s30.txt" -Raw).Trim()
$a = "--iso `"$iso`" --elf `"$dir\game\disc\SLUS_200.98`" --seconds 300 --input `"$script`" --shots-dir `"$dir\fbshots`" --shot-every 10"
$t0 = Get-Date
"start $($t0.ToString('o'))" | Out-File "$out\times.txt"
$p = Start-Process -FilePath "$dir\kessen1.exe" -ArgumentList $a -WorkingDirectory $dir -RedirectStandardOutput "$out\stdout.log" -RedirectStandardError "$out\stderr.log" -PassThru
$p.PriorityClass = 'Normal'
"pid $($p.Id)" | Add-Content "$out\times.txt"
if (-not $p.WaitForExit(420000)) { "timeout, closing" | Add-Content "$out\times.txt"; $p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(20000)) { $p.Kill(); "killed" | Add-Content "$out\times.txt" } }
"exit $($p.ExitCode) at $(Get-Date -Format o)" | Add-Content "$out\times.txt"
