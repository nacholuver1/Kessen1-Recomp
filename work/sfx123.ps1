Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -File work\runk.ps1 -Name run123 -Seconds 150 -Lean -ShotTimes "125" -Script $s -ExtraEnv 'PS2X_SPU2_LOG=1;PS2X_RPC_COUNT=1;PS2X_PERF_LOG=1;PS2X_AUDIO_CAPTURE=E:\Kessen\k1proj\work\run123.wav' -ExtraArgs '--player'
"done" | Set-Content work\sfx123.done

