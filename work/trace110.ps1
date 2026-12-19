$s=(Get-Content E:\Kessen\k1proj\work\s44.txt -Raw).Trim()
& powershell -NoProfile -File E:\Kessen\k1proj\work\runk.ps1 -Name run110 -Seconds 150 -Script $s -Lean -ShotTimes "110,130,148" -ExtraEnv 'PS2X_WATCH=0x3fd610,0x3fd614,0x4b11d8;K2_GS_TRACE=E:\Kessen\k1proj\work\trace110.bin'
"done run110 $(Get-Date)" | Set-Content E:\Kessen\k1proj\work\trace110.done
