# Toglie il Pulse 2 messo da install.ps1: chiude il suo pannello, ferma i sensori e toglie il task «Pulse2 Sensors» (con
# install\admin.ps1, lo stesso dell'installer: UNA richiesta di amministratore, e nessuna se task e sensori non ci sono), toglie
# l'avvio automatico se punta a questa cartella, e cancella la cartella. Le impostazioni (%APPDATA%\Pulse2) restano.
# Si lancia dalla cartella installata o dal repository (con -Dir). Niente di Pulse 1.x viene toccato.
# Non ancora provato su un PC.
param([string] $Dir = $(if (Test-Path (Join-Path $PSScriptRoot 'Pulse2.exe')) { $PSScriptRoot } else { Join-Path $env:LOCALAPPDATA 'Programs\Pulse2' }))
$ErrorActionPreference = 'Stop'
$exe = Join-Path $Dir 'Pulse2.exe'
if (-not (Test-Path $exe)) { "nothing installed in $Dir"; return }

# il pannello non è mai elevato: si ferma senza chiedere niente (alla prossima apertura il tray toglie la sua icona rimasta)
foreach ($p in @(Get-Process -Name 'Pulse2' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe })) {
  Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(5000); "stopped the panel (PID $($p.Id))"
}

$admin = Join-Path $Dir 'install\admin.ps1'
if (-not (Test-Path $admin)) { $admin = Join-Path (Split-Path $PSScriptRoot -Parent) 'installer\admin.ps1' }
$log = Join-Path $env:TEMP 'pulse2-install-admin.log'
Remove-Item $log -ErrorAction SilentlyContinue
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $admin -Dir $Dir -Log $log -Remove
$result = if (Test-Path $log) { @(Get-Content $log) } else { @('no log') }
if ($result[0] -ne 'ok') { throw "The administrator part did not go through, nothing was removed:`n$($result -join "`n")" }
$result | Select-Object -Skip 2

$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$value = (Get-ItemProperty -Path $run -Name 'Pulse2' -ErrorAction SilentlyContinue).Pulse2
if ($value -and $value.Trim('"') -eq $exe) { Remove-ItemProperty -Path $run -Name 'Pulse2'; 'removed the autostart value' }

# la cartella: da un'altra posizione, perché questo script può stare lì dentro
Set-Location $env:TEMP
Remove-Item -LiteralPath $Dir -Recurse -Force
"removed $Dir"
