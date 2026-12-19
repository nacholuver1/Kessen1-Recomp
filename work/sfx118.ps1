Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -File work\runk.ps1 -Name run118 -Seconds 150 -Lean -ShotEvery 15 -Script $s -ExtraEnv 'PS2X_SPU2_LOG=1;PS2X_RPC_COUNT=1;PS2X_PERF_LOG=1' -ExtraArgs '--player'
"done" | Set-Content work\sfx118.done
