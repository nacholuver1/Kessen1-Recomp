$s=(Get-Content F:\Kessen\k1proj\work\s44.txt -Raw).Trim()
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name run104 -Seconds 2100 -Script $s -Lean -ShotTimes "600,1500,1930,1990,2040" -ExtraEnv 'PS2X_WATCH=0x3fd610,0x3fd614,0x4b11d8'
"done run104 $(Get-Date)" | Add-Content F:\Kessen\k1proj\work\item0-progress.txt
