Set-Location F:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
$base='PS2X_SPU2_LOG=1;PS2X_RPC_COUNT=1;PS2X_RPC_PAYLOAD=4000009a;PS2X_PERF_LOG=1'
& powershell -NoProfile -File work\runk.ps1 -Name run119 -Seconds 150 -Lean -ShotEvery 30 -Script $s -ExtraEnv ($base+';PS2X_AUDIO_CAPTURE=F:\Kessen\k1proj\work\run119.wav') -ExtraArgs '--player'
& powershell -NoProfile -File work\runk.ps1 -Name run120 -Seconds 150 -Lean -ShotEvery 30 -Script $s -ExtraEnv ($base+';PS2X_IOP_TIMER_IRQ=1;PS2X_AUDIO_CAPTURE=F:\Kessen\k1proj\work\run120.wav') -ExtraArgs '--player'
"done" | Set-Content work\sfx119.done
