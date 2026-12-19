Set-Location E:\Kessen\k1proj
$s=(Get-Content work\s44.txt -Raw).Trim()
foreach ($v in @(@{n='run131';i='a'},@{n='run132';i='b'},@{n='run133';i='c'})) {
  $ini = "E:\Kessen\k1proj\work\night\ini_$($v.i).ini"
  & powershell -NoProfile -ExecutionPolicy Bypass -File work\runk.ps1 -Name $v.n -Seconds 135 -Lean -ShotTimes "112,119,126" -Script $s -ExtraEnv "K1_INI=$ini" -ExtraArgs '--player'
  Start-Sleep 3
}
"done" | Set-Content work\stripes_bisect4.done
