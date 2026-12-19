$s=(Get-Content F:\Kessen\k1proj\work\s30.txt -Raw).Trim()
$W='PS2X_WATCH=0x3fd610,0x3fd614,0x4b11d8'
$runs=@(@('run100','A'),@('run101','B'),@('run102','B'),@('run103','A'))
foreach($r in $runs){
  $env=$W; if($r[1] -eq 'B'){ $env="$W;PS2X_LOOP_CYCLES=8;PS2X_VU1_THREAD=1" }
  & powershell -NoProfile -File F:\Kessen\k1proj\work\runk.ps1 -Name $r[0] -Seconds 420 -Script $s -Lean -ExtraEnv $env -ExtraArgs "--player" -Affinity FF
  "done $($r[0]) $($r[1]) $(Get-Date)" | Add-Content F:\Kessen\k1proj\work\item5-progress.txt
}
