$s=(Get-Content F:\Kessen\k1proj\work\s44.txt -Raw).Trim()
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name run111 -Seconds 130 -Script $s -Lean -ShotTimes "112,118,124" -ExtraEnv 'PS2X_WATCH=0x3fd610,0x3fd614;K2_GS_UPSCALE=4' -ExtraArgs '--player --battle-hud sharp --button-icons xbox'
"done" | Set-Content F:\Kessen\k1proj\work\hud111.done
