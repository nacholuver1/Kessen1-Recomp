# P5 (user-approved 2026-12-21): 3 runs of 60 s, same exe, only the game DLL changes. Plan: docs/first-start-build-k1.md.
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
$slot = "$root\out\k1\Release\game\code\k1_game.dll"
$dev = "$root\work\clang-dll\k1_game.dll"
$pinned = "$root\work\clang-dll-pinned\k1_game.dll"
$log = "$root\work\p5_log.txt"
"p5 start $(Get-Date -Format o)" | Out-File $log
$devHash = (Get-FileHash $dev -Algorithm SHA256).Hash
foreach ($arm in @(@('p5_A1', $dev), @('p5_A2', $dev), @('p5_B', $pinned))) {
    $name = $arm[0]
    Copy-Item $arm[1] $slot -Force
    "$name uses DLL sha $((Get-FileHash $slot -Algorithm SHA256).Hash)" | Add-Content $log
    $dump = "$root\work\$name`_ram.bin"
    Remove-Item $dump -ErrorAction SilentlyContinue
    & "$root\work\runk.ps1" -Name $name -Seconds 60 -Lean -ExtraEnv "PS2X_RAM_DUMP=$dump"
    "$name done $(Get-Date -Format o); ram dump bytes: $((Get-Item $dump -ErrorAction SilentlyContinue).Length)" | Add-Content $log
    Start-Sleep -Seconds 5
}
Copy-Item $dev $slot -Force
"slot restored; sha matches dev: $((Get-FileHash $slot -Algorithm SHA256).Hash -eq $devHash)" | Add-Content $log
"p5 end $(Get-Date -Format o)" | Add-Content $log
