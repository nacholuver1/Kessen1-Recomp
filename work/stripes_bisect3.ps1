Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
& powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name run129 -Seconds 135 -Lean -ShotTimes "125" -Script $s -ExtraEnv 'NOOP=1'
"done" | Set-Content work\stripes_bisect3.done
