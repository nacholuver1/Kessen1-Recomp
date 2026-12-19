Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run140 -Seconds 135 -Lean -ShotTimes "45,112,125" -Script $s -ExtraEnv 'NOOP=1' -ExtraArgs '--player'
"done" | Set-Content work\prehalve_reg.done
