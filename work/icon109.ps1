$s=(Get-Content F:\Kessen\k1proj\work\s30.txt -Raw).Trim()
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name run109 -Seconds 50 -Script $s -Lean -ShotTimes "38,42,46" -ExtraArgs '--player --button-icons xbox'
"done" | Set-Content F:\Kessen\k1proj\work\icon109.done
