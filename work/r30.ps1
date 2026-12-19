$s = Get-Content F:\Kessen\k1proj\work\s30.txt -Raw
& F:\Kessen\k1proj\work\runk.ps1 -Name run30 -Seconds 440 -ShotEvery 4 -Script $s.Trim()
