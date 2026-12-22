# Clean-folder first start of the unpacked release as a player would (user-approved 2026-12-21, 1 launch, hands off).
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
$dir = "$root\work\cf-$([char]0xDC)n$([char]0xEF)2"
$iso = Join-Path (Split-Path $root) 'Kessen (USA).iso'
if (Test-Path $dir) { Write-Host "folder exists, stop"; exit 2 }
Copy-Item "$root\work\fs1\release\unpacked-0.0.1" $dir -Recurse
$t0 = Get-Date
$p = Start-Process -FilePath "$dir\kessen1.exe" -ArgumentList "--no-launcher --iso `"$iso`"" -WorkingDirectory $dir -PassThru
$p.PriorityClass = 'BelowNormal'
$p.ProcessorAffinity = 0xFF00
"pid $($p.Id) start $t0" | Out-File "$root\work\cf2_times.txt"
$dll = "$dir\game\code\k1_game.dll"
while (-not $p.HasExited -and -not (Test-Path $dll) -and ((Get-Date) - $t0).TotalSeconds -lt 900) { Start-Sleep 5 }
"dll seen after $([int]((Get-Date) - $t0).TotalSeconds) s: $(Test-Path $dll)" | Add-Content "$root\work\cf2_times.txt"
if (-not $p.HasExited) {
    $p.ProcessorAffinity = 0xFFFF; $p.PriorityClass = 'Normal'
    Start-Sleep 70
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    [System.Drawing.Graphics]::FromImage($bmp).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bmp.Save("$root\work\cf2_shot.png")
    "title: $((Get-Process -Id $p.Id).MainWindowTitle) responding: $((Get-Process -Id $p.Id).Responding)" | Add-Content "$root\work\cf2_times.txt"
    $p.CloseMainWindow() | Out-Null
    if (-not $p.WaitForExit(20000)) { $p.Kill(); "killed" | Add-Content "$root\work\cf2_times.txt" }
}
"exit $($p.ExitCode) at $(Get-Date)" | Add-Content "$root\work\cf2_times.txt"
