Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
foreach ($v in @(@{n='run135';e='K2_GS_DITHERING=0'},@{n='run136';e='K2_GS_UPSCALE=4'})) {
  & powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name $v.n -Seconds 135 -Lean -ShotTimes "105,125" -Script $s -ExtraEnv $v.e -ExtraArgs '--player'
  Start-Sleep 3
}
"done" | Set-Content work\stripes_bisect5.done
