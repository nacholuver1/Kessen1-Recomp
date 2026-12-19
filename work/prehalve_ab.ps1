Set-Location F:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
foreach ($v in @(@{n='run137';e='NOOP=1'},@{n='run138';e='KZGS_NO_PREHALVE=1'},@{n='run139';e='NOOP=1'})) {
  & powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name $v.n -Seconds 135 -Lean -ShotTimes "112,125" -Script $s -ExtraEnv $v.e -ExtraArgs '--player'
  Start-Sleep 3
}
"done" | Set-Content work\prehalve_ab.done
