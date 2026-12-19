Set-Location F:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run134 -Seconds 140 -Lean -ShotTimes "125" -Script $s -ExtraEnv 'K2_GS_TRACE=F:\Kessen\k1proj\work\night\trace16x9.bin' -ExtraArgs '--player'
"done" | Set-Content work\trace16x9.done
