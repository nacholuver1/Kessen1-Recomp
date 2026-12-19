& powershell -NoProfile -File F:\Kessen\k1proj\work\runk_hd7.ps1 -Name run114 -Seconds 25 -Lean -ShotTimes "4,10,16,22" -ExtraEnv 'PS2X_WATCH=0x3fd610,0x3fd614;K1_HD_MOVIES_CSV=F:\Kessen\k1proj\work\run114.csv' -ExtraArgs '--player --hd-movies on'
"done" | Set-Content F:\Kessen\k1proj\work\hd114.done
