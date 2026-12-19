Set-Location F:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -File work\runk.ps1 -Name run121 -Seconds 150 -Lean -ShotTimes "112,125,140" -Script $s -ExtraEnv 'PS2X_PERF_LOG=1;PS2X_SPU2_LOG=1' -ExtraArgs '--player --dithering off'
"done" | Set-Content work\dth121.done
