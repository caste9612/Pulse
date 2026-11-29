# Mette Pulse 2 accanto a un Pulse 1.x installato, per usarlo qualche giorno prima di sostituirlo con l'installer vero
# (installer\pulse.iss, che invece aggiorna Pulse 1.x). Sta in un'altra cartella e non tocca niente di Pulse 1.x.
#
#   - copia il pannello (out\Pulse2.exe) e il processo dei sensori (out\sensors) in %LocalAppData%\Programs\Pulse2;
#   - registra il task «Pulse2 Sensors» con installer\admin.ps1, lo stesso script dell'installer: è l'unico passo che chiede i
#     diritti di amministratore, con UNA richiesta UAC. Se un Pulse 2 è già lì, la stessa richiesta ferma i suoi sensori;
#   - mette il pannello nell'avvio automatico dell'utente (-NoAutostart per non farlo) e lo avvia (-NoStart per non farlo): il
#     pannello chiede poi a Windows di avviare il task dei sensori.
#
# Prima vanno compilati tutti e due:
#   build.cmd
#   dotnet publish sensors -c Release -r win-x64 --self-contained false -o out\sensors
# Per toglierlo: uninstall.ps1. Non ancora provato su un PC: scritto il 28/11/2026, rifatto sul nuovo admin.ps1 il 29/11/2026.
param(
  [string] $Dir = (Join-Path $env:LOCALAPPDATA 'Programs\Pulse2'),
  [switch] $NoAutostart,
  [switch] $NoStart
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$installer = Join-Path (Split-Path $here -Parent) 'installer'
$panel = Join-Path $here 'out\Pulse2.exe'
$sensors = Join-Path $here 'out\sensors'
if (-not (Test-Path $panel)) { throw "Missing ${panel}: run build.cmd first." }
if (-not (Test-Path (Join-Path $sensors 'Pulse2.Sensors.exe'))) { throw "Missing the sensors build in ${sensors}: run 'dotnet publish sensors -c Release -r win-x64 --self-contained false -o out\sensors' first." }

Add-Type @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Pulse2Install {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr h, uint msg, IntPtr w, IntPtr l);
  // chiede alla finestra del pannello di quel processo di chiudersi, come dal suo menu
  public static bool Close(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p != pid) return true;
      var s = new StringBuilder(32); GetClassNameW(h, s, 32); if (s.ToString() == "Pulse2") { found = h; return false; } return true; }, IntPtr.Zero);
    return found != IntPtr.Zero && PostMessageW(found, 0x0010, IntPtr.Zero, IntPtr.Zero);
  }
}
'@

# il Pulse 2 installato lì e aperto si chiude come dal suo menu; le copie di prova, che stanno altrove, restano
$exe = Join-Path $Dir 'Pulse2.exe'
foreach ($p in @(Get-Process -Name 'Pulse2' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe })) {
  [void][Pulse2Install]::Close([uint32]$p.Id)
  if (-not $p.WaitForExit(5000)) { Stop-Process -Id $p.Id -Force }
  "closed the installed panel (PID $($p.Id))"
}

# la parte da amministratore, prima dei file: ferma i sensori in corso e registra il task (una richiesta UAC)
$log = Join-Path $env:TEMP 'pulse2-install-admin.log'
Remove-Item $log -ErrorAction SilentlyContinue
'asking for administrator rights to register the task "Pulse2 Sensors"...'
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $installer 'admin.ps1') -Dir $Dir -Log $log -Register `
  -Template (Join-Path $installer 'task-sensors.xml') -Exe (Join-Path $Dir 'sensors\Pulse2.Sensors.exe')
$result = if (Test-Path $log) { @(Get-Content $log) } else { @('no log') }
if ($result[0] -ne 'ok') { throw "The administrator part did not go through, nothing was installed:`n$($result -join "`n")" }
$result | Select-Object -Skip 2

# i file
New-Item -ItemType Directory -Force (Join-Path $Dir 'sensors'), (Join-Path $Dir 'install') | Out-Null
Copy-Item $panel $exe -Force
Copy-Item (Join-Path $sensors '*') (Join-Path $Dir 'sensors') -Recurse -Force
Copy-Item (Join-Path $installer 'admin.ps1'), (Join-Path $installer 'task-sensors.xml') (Join-Path $Dir 'install') -Force
Copy-Item (Join-Path $here 'uninstall.ps1') $Dir -Force
"copied to $Dir"

if (-not $NoAutostart) {
  Set-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'Pulse2' -Value "`"$exe`""
  'the panel starts with Windows (tray menu > Start with Windows to change it)'
}
if (-not $NoStart) {
  Start-Process $exe
  'started the panel: it asks Windows for the sensors task three seconds later'
}
