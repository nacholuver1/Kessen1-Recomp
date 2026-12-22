# Clean-folder first start of the final 1.0.0 zip as a player would (user-approved 2026-12-22, 1 launch, hands off).
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
$dir = "$root\work\cf-$([char]0xDC)n$([char]0xEF)3"
$zip = "$root\work\release\Kessen1PC-1.0.0-Windows-x64.zip"
$iso = Join-Path (Split-Path $root) 'Kessen (USA).iso'
if (Test-Path $dir) { Write-Host "folder exists, stop"; exit 2 }
Expand-Archive -LiteralPath $zip -DestinationPath $dir
$log = "$root\work\cf3_times.txt"
$t0 = Get-Date
$p = Start-Process -FilePath "$dir\kessen1.exe" -ArgumentList "--no-launcher --iso `"$iso`"" -WorkingDirectory $dir -PassThru
$p.PriorityClass = 'BelowNormal'
$p.ProcessorAffinity = 0xFF00
"pid $($p.Id) start $t0" | Out-File $log
$dll = "$dir\game\code\k1_game.dll"
while (-not $p.HasExited -and -not (Test-Path $dll) -and ((Get-Date) - $t0).TotalSeconds -lt 900) { Start-Sleep 5 }
"dll seen after $([int]((Get-Date) - $t0).TotalSeconds) s: $(Test-Path $dll)" | Add-Content $log
if (-not $p.HasExited) {
    $p.ProcessorAffinity = 0xFFFF; $p.PriorityClass = 'Normal'
    Start-Sleep 70
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    [System.Drawing.Graphics]::FromImage($bmp).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bmp.Save("$root\work\cf3_shot.png")
    "title: $((Get-Process -Id $p.Id).MainWindowTitle) responding: $((Get-Process -Id $p.Id).Responding)" | Add-Content $log
    $p.CloseMainWindow() | Out-Null
    if (-not $p.WaitForExit(20000)) { $p.Kill(); "killed" | Add-Content $log }
}
"exit $($p.ExitCode) at $(Get-Date)" | Add-Content $log
