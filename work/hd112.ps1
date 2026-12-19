$env:K1_REALESRGAN_DIR='F:\Kessen\k1proj\work\tools\realesrgan\bin'
$exe='F:\Kessen\k1proj\out\k1\Release\kessen1.exe'
$t=Get-Date
& $exe --build-hd-pictures --hd-pictures ai --iso 'F:\Kessen\Kessen (USA).iso' *> F:\Kessen\k1proj\work\hd112-build.log
"build exit $LASTEXITCODE secs $([int]((Get-Date)-$t).TotalSeconds)" | Add-Content F:\Kessen\k1proj\work\hd112-build.log
Remove-Item Env:K1_REALESRGAN_DIR
$s=(Get-Content F:\Kessen\k1proj\work\s44.txt -Raw).Trim()
& powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name run112 -Seconds 150 -Script $s -Lean -ShotTimes "56,86,112" -ExtraEnv 'PS2X_WATCH=0x3fd610,0x3fd614;K2_GS_UPSCALE=3' -ExtraArgs '--player --hd-pictures ai'
"done" | Set-Content F:\Kessen\k1proj\work\hd112.done
