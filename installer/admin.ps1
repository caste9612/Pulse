# La parte dell'installazione di Pulse che vuole i diritti di amministratore, tutta in una chiamata: una sola richiesta UAC, e
# nessuna se non c'è niente da fare con quei diritti. La lanciano l'installer (prima di copiare i file, e alla disinstallazione) e
# gli script di prova in pulse2\; gira con Windows PowerShell 5.1. Quello che è successo lo scrive in -Log:
#   riga 1   ok | refused (richiesta rifiutata) | failed
#   riga 2   v1=0 | v1=1   se resta in piedi qualcosa di Pulse 1.x che solo un amministratore può togliere
#   poi      una riga per cosa fatta, o l'errore
#
# Che cosa fa, nell'ordine:
#   - ferma il Pulse 1.x che sta sotto -Dir (il vecchio Pulse.exe; se gira da amministratore serve un amministratore per fermarlo);
#   - ferma il processo dei sensori che sta sotto -Dir (gira sempre da amministratore), così i suoi file si possono sostituire;
#   - toglie i due task di Pulse 1.x, «Pulse» e «Pulse restart», se la loro azione è il Pulse.exe di -Dir: avviavano il vecchio
#     programma all'accesso coi diritti di amministratore e dopo un errore;
#   - con -Register registra il task «Pulse2 Sensors» dal modello (task-sensors.xml): all'accesso dell'utente che installa (-User,
#     il suo SID: resta lui anche se a confermare la richiesta è un altro account), coi diritti massimi, senza limite di durata.
#     Il nome è lo stesso che il pannello chiede di avviare (pulse2\src\sensors.cpp): vanno cambiati insieme;
#   - con -Remove lo toglie, se avvia un file di -Dir (il nome del task è uno per tutto il PC: un'altra copia di Pulse può
#     averlo preso, e non è questa disinstallazione a doverglielo togliere);
#   - con -PawnIO <setup> installa il driver PawnIO dal suo setup, già scaricato e controllato dall'installer.
# Tocca solo processi che stanno sotto -Dir, i task di Pulse 1.x che avviano il Pulse.exe di -Dir, e il task dei sensori.
# Con -NoElevate non chiede mai i diritti: se servirebbero risponde «refused» (lo usa la build di prova dell'installer).
param(
  [Parameter(Mandatory)] [string] $Dir,
  [string] $Log = (Join-Path $env:TEMP 'pulse-setup-admin.log'),
  [switch] $Register,
  [string] $Template,
  [string] $Exe,
  [switch] $Remove,
  [string] $PawnIO,
  [string] $User,
  [switch] $NoElevate,
  [switch] $Elevated
)
$ErrorActionPreference = 'Stop'
$sensorsTask = 'Pulse2 Sensors'
$oldTasks = 'Pulse', 'Pulse restart'
$me = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $User) { $User = $me.User.Value }
$isAdmin = ([Security.Principal.WindowsPrincipal]::new($me)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$root = $Dir.TrimEnd('\') + '\'

function Under([string] $path) { $path -and $path.StartsWith($root, [StringComparison]::OrdinalIgnoreCase) }
# un processo di cui non si legge il percorso gira con più diritti di questo script: può essere uno dei nostri
function Ours([string] $name) { @(Get-Process -Name $name -ErrorAction SilentlyContinue | Where-Object { -not $_.Path -or (Under $_.Path) }) }
# Pulse 1.x conta solo se è installato proprio in -Dir: un altro Pulse sullo stesso PC, coi suoi task, non è affare di questa
# installazione. I suoi task si riconoscono dall'azione: il Pulse.exe di questa cartella
$hasOld = Test-Path -LiteralPath (Join-Path $Dir 'Pulse.exe')
function OldPulse { if ($hasOld) { Ours 'Pulse' } }
function OldTasks {
  foreach ($n in $oldTasks) {
    $t = Get-ScheduledTask -TaskName $n -TaskPath '\' -ErrorAction SilentlyContinue
    if ($t -and ($t.Actions | Where-Object { $_.Execute -and (Under $_.Execute.Trim('"')) -and ([IO.Path]::GetFileName($_.Execute.Trim('"')) -ieq 'Pulse.exe') })) { $t }
  }
}
# quello di Pulse 1.x che un amministratore deve ancora togliere
function OldLeft { [int](@(OldTasks).Count -gt 0 -or @(OldPulse | Where-Object { -not $_.Path }).Count -gt 0) }
function Report([string] $status, [string[]] $lines) { Set-Content -LiteralPath $Log -Value (@($status, "v1=$(OldLeft)") + $lines) -Encoding ASCII }

$done = @()
try {
  # quello che si può fare senza diritti: il Pulse 1.x non elevato
  foreach ($p in @(OldPulse | Where-Object { $_.Path })) { Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(5000); $done += "stopped Pulse 1.x ($($p.Id))" }

  # Il task dei sensori ha un nome solo per tutto il PC. È di questa installazione se avvia un file di -Dir: solo allora -Remove
  # lo toglie (disinstallare una copia non deve spegnere i sensori di un'altra). -Register invece lo prende comunque
  $task = Get-ScheduledTask -TaskName $sensorsTask -TaskPath '\' -ErrorAction SilentlyContinue
  $taskHere = [bool]($task -and ($task.Actions | Where-Object { $_.Execute -and (Under $_.Execute.Trim('"')) }))
  $need = $Register -or $PawnIO -or ($Remove -and $taskHere) -or @(OldTasks).Count -or @(OldPulse).Count -or @(Ours 'Pulse2.Sensors').Count
  if (-not $need) { Report 'ok' ($done + 'nothing needed administrator rights'); exit 0 }

  if (-not $isAdmin) {
    # le prove dell'installer non chiedono mai i diritti: dicono che sarebbero serviti e si fermano qui
    if ($NoElevate) { Report 'refused' ($done + 'administrator rights were needed and not asked for (-NoElevate)'); exit 2 }
    # una sola richiesta: lo stesso script, elevato, con il SID di chi installa
    $arguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Dir', "`"$Dir`"", '-Log', "`"$Log`"", '-User', $User, '-Elevated')
    if ($Register) { $arguments += @('-Register', '-Template', "`"$Template`"", '-Exe', "`"$Exe`"") }
    if ($Remove) { $arguments += '-Remove' }
    if ($PawnIO) { $arguments += @('-PawnIO', "`"$PawnIO`"") }
    try { $process = Start-Process powershell.exe -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ArgumentList $arguments }
    catch { Report 'refused' ($done + 'the request for administrator rights was refused'); exit 2 }
    exit $process.ExitCode
  }

  foreach ($p in @(OldPulse)) { if (Under $p.Path) { Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(5000); $done += "stopped Pulse 1.x ($($p.Id))" } }
  # il task in corso si ferma se è di qui, o se sta per essere sostituito: il suo processo dei sensori terrebbe il posto al nuovo
  if ($task -and ($taskHere -or $Register)) { Stop-ScheduledTask -TaskName $sensorsTask -TaskPath '\' -ErrorAction SilentlyContinue; $done += 'stopped the running sensors task' }
  foreach ($p in @(Ours 'Pulse2.Sensors')) { if (Under $p.Path) { Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(5000); $done += "stopped the sensors process ($($p.Id))" } }
  foreach ($t in @(OldTasks)) {
    # -ErrorAction esplicito: i cmdlet del modulo ScheduledTasks non seguono $ErrorActionPreference dello script
    Unregister-ScheduledTask -TaskName $t.TaskName -TaskPath '\' -Confirm:$false -ErrorAction Stop; $done += "removed the task `"$($t.TaskName)`" of Pulse 1.x"
  }
  if ($Remove -and $taskHere) { Unregister-ScheduledTask -TaskName $sensorsTask -TaskPath '\' -Confirm:$false -ErrorAction Stop; $done += 'removed the sensors task' }
  if ($Register) {
    $xml = Get-Content -LiteralPath $Template -Raw -Encoding UTF8
    $xml = $xml.Replace('PULSE_EXE', [Security.SecurityElement]::Escape($Exe)).Replace('PULSE_USER', $User)
    Register-ScheduledTask -TaskName $sensorsTask -Xml $xml -Force -ErrorAction Stop | Out-Null; $done += 'registered the sensors task'
  }
  if ($PawnIO) {
    # il suo setup aspetta la fine dell'installazione; se non riesce Pulse resta installato, senza temperatura della CPU
    $setup = Start-Process -FilePath $PawnIO -ArgumentList '-install', '-silent' -Wait -PassThru
    $done += "PawnIO setup returned $($setup.ExitCode)"
  }
  Report 'ok' $done
}
catch {
  Report 'failed' ($done + (($_ | Out-String).Trim() -split "`r?`n"))
  exit 1
}
