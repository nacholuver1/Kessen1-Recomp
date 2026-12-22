# Release checks for a Kessen PC zip (global rules, section 6). Does NOT start the game.
#   powershell -File tools\release_checks.ps1 -Zip <release.zip> [-VirusTotal]
# 1. unzips into a new empty scratch folder (never into the project),
# 2. runs the content check over it (no game data, no generated code),
# 3. checks that recomplauncher.json and the exe are at the top, LICENSE / THIRD_PARTY_NOTICES / README are present,
# 4. with -VirusTotal: uploads our own exe(s) to VirusTotal through D:\Tools\ai-home\vt_check.py (only our binaries).
# Then do the clean-folder first start BY HAND (it launches the game: ask the user first): run the exe from the scratch
# folder, check logs\kessen1.log starts with the PC block and no error lines, and that kessen1.ini was written.
param(
    [Parameter(Mandatory = $true)][string]$Zip,
    [switch]$VirusTotal
)
$ErrorActionPreference = 'Stop'
$proj = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path $Zip)) { throw "zip not found: $Zip" }
$scratch = Join-Path $env:TEMP ("kessen-release-check-" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $scratch | Out-Null
Expand-Archive -Path $Zip -DestinationPath $scratch
Write-Host "unzipped to $scratch"

$fail = 0
foreach ($need in 'kessen1.exe', 'compiler\clang.exe', 'compiler\LLVM-LICENSE.txt', 'compiler\manifest.txt', 'recomplauncher.json', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md') {
    if (Test-Path (Join-Path $scratch $need)) { Write-Host "ok      $need" } else { Write-Host "MISSING $need"; $fail++ }
}
foreach ($bad in 'kessen1.ini', 'game', 'generated', 'out', 'mc0', 'mc1') {
    if (Test-Path (Join-Path $scratch $bad)) { Write-Host "SHOULD NOT SHIP: $bad (settings file or game data)"; $fail++ }
}
# Programs allowed above the size limit (MZ header still required): our exe and the compiler folder's tools, and the DLLs.
$allow = @('kessen1.exe', 'compiler/ps2_recomp.exe', 'compiler/ps2_analyzer.exe', 'compiler/clang.exe', 'compiler/lld-link.exe')
$allow += Get-ChildItem -Path $scratch -Filter *.dll -File | ForEach-Object { $_.Name }
$allowArgs = @(); foreach ($a in $allow) { $allowArgs += '--allow'; $allowArgs += $a }
& python -I (Join-Path $proj 'tools\content_check.py') @allowArgs $scratch
if ($LASTEXITCODE -ne 0) { Write-Host "content check FAILED"; $fail++ }

if ($VirusTotal) {
    $exes = Get-ChildItem -Path $scratch -Filter *.exe -File | ForEach-Object { $_.FullName }
    & python -I 'D:/Tools/ai-home/vt_check.py' @exes
    if ($LASTEXITCODE -ne 0) { Write-Host "VirusTotal: flagged or not final (exit $LASTEXITCODE)"; $fail++ }
}
if ($fail -eq 0) { Write-Host "ALL CHECKS PASSED. Next: the clean-folder first start by hand, in $scratch" } else { Write-Host "$fail check(s) failed"; exit 1 }
