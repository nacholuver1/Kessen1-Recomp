$s=(Get-Content F:\Kessen\k1proj\work\s30.txt -Raw).Trim()
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name run106 -Seconds 50 -Script $s -Lean -ShotTimes "38,42,46" -ExtraEnv 'K2_GS_HD_TEXTURES=1'
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name run107 -Seconds 50 -Script $s -Lean -ShotTimes "38,42,46"
"done" | Set-Content F:\Kessen\k1proj\work\kill0.done
