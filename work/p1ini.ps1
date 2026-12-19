param([int]$Up,[string]$Aa,[int]$An,[string]$Sharp,[string]$Fine)
$t = "aspect = 4:3`r`ndisplay = windowed`r`nresolution = 1280x960`r`ninternal_resolution = $Up`r`nanti_aliasing = $Aa`r`nanisotropic_filtering = $An`r`nsharpening = $Sharp`r`nfine_depth = $Fine`r`nfps_counter = off`r`n"
[IO.File]::WriteAllText('E:\Kessen\k1proj\out\k1\Release\kessen1.ini',$t)
