Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run129 -Seconds 135 -Lean -ShotTimes "125" -Script $s -ExtraEnv ''
Start-Sleep 3
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run130 -Seconds 135 -Lean -ShotTimes "125" -Script $s -ExtraEnv 'K2_GS_UPSCALE=1' -ExtraArgs '--player'
"done" | Set-Content work\stripes_bisect2.done
