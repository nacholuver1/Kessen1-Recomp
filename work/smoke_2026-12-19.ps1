Set-Location (Split-Path $PSScriptRoot)
$a=(Get-Content work\s44.txt -Raw).Trim(); $b=(Get-Content work\s30.txt -Raw).Trim()
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run150 -Seconds 150 -Lean -ShotTimes '60,100,125,145' -Script $a -ExtraEnv 'PS2X_SPU2_LOG=1;PS2X_RPC_COUNT=1' -ExtraArgs '--player'
Start-Sleep 3
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run151 -Seconds 150 -Lean -ShotTimes '86,121,145' -Script $b -ExtraArgs '--player'
