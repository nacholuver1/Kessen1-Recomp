$s=(Get-Content E:\Kessen\k1proj\work\s30.txt -Raw).Trim()
& powershell -NoProfile -File E:\Kessen\k1proj\work\runk.ps1 -Name run108 -Seconds 50 -Script $s -Lean -ShotTimes "38,42,46" -ExtraEnv 'K2_GS_HD_TEXTURES=1'
"done" | Set-Content E:\Kessen\k1proj\work\kill1.done
