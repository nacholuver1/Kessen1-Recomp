New-Item -ItemType Directory -Force F:\Kessen\k1proj\work\run116dump | Out-Null
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk_hd7.ps1 -Name run116 -Seconds 40 -Lean -ShotTimes "10,22" -ExtraEnv 'PS2X_WATCH=0x3fd610,0x3fd614;K1_HD_MOVIES_CSV=F:\Kessen\k1proj\work\run116.csv;K1_HD_MOVIES_DUMP_DIR=F:\Kessen\k1proj\work\run116dump' -ExtraArgs '--player --hd-movies on'
"done" | Set-Content F:\Kessen\k1proj\work\hd116.done
