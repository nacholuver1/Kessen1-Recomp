Set-Location F:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
$variants = @(
 @{n='run126'; e='K1_W2D_OFF=1'},
 @{n='run127'; e='K2_GS_FINE_DEPTH=0'},
 @{n='run128'; e='K2_GS_SHARPEN=0;K2_GS_AA=off'}
)
foreach ($v in $variants) {
  & powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name $v.n -Seconds 135 -Lean -ShotTimes "125" -Script $s -ExtraEnv $v.e -ExtraArgs '--player'
  Start-Sleep 3
}
"done" | Set-Content work\stripes_bisect.done
