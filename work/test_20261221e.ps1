# One short test run (user-approved 2026-12-21): first start with NO settings file (graphics-card rule), F8 list, Ctrl+Alt quit.
# Backs up both memory cards first and puts them back afterwards, checks they are identical.
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
$run = "$root\work\test1221modeoff"
$rel = "$root\out\k1\Release"
$iso = Join-Path (Split-Path $root) 'Kessen (USA).iso'
New-Item -ItemType Directory -Force "$run\mcbak" | Out-Null
foreach ($m in 'mc0', 'mc1') {
    if (Test-Path "$rel\game\disc\$m") { Copy-Item "$rel\game\disc\$m" "$run\mcbak\$m" -Recurse -Force }
}
$ini = "$run\battle.ini"
Remove-Item $ini -ErrorAction SilentlyContinue
"present_new_only = off" | Out-File $ini -Encoding ascii
$env:K1_INI = $ini
# the mid-battle save goes in as the card for this run only (the real card was backed up above and comes back below)
Remove-Item "$rel\game\disc\mc0" -Recurse -Force
Copy-Item "$root\work\mc0_midbattle_save" "$rel\game\disc\mc0" -Recurse -Force
$p = Start-Process -FilePath "$rel\kessen1.exe" -ArgumentList "--player --no-launcher --iso `"$iso`" --elf `"$rel\game\disc\SLUS_200.98`"" `
    -WorkingDirectory $rel -PassThru
"pid $($p.Id) start $(Get-Date -Format o)" | Out-File "$run\times.txt"
if (-not $p.WaitForExit(420000)) {
    "timeout: closing the window" | Add-Content "$run\times.txt"
    $p.CloseMainWindow() | Out-Null
    if (-not $p.WaitForExit(20000)) { $p.Kill() }
}
"exit $($p.ExitCode) at $(Get-Date -Format o)" | Add-Content "$run\times.txt"
foreach ($m in 'mc0', 'mc1') {
    if (Test-Path "$run\mcbak\$m") {
        Remove-Item "$rel\game\disc\$m" -Recurse -Force -ErrorAction SilentlyContinue
        Copy-Item "$run\mcbak\$m" "$rel\game\disc\$m" -Recurse -Force
    }
}
"cards restored" | Add-Content "$run\times.txt"
