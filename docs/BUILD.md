# Build & Development

How to build Pulse from source.

## Pulse 2.0

- **The panel**: `pulse2\build.cmd`. It needs Visual Studio (2022 or later) with the 64-bit C++ compiler, finds it by itself
  and writes `pulse2\out\Pulse2.exe`. No packages to restore: only Windows' own libraries, and the fonts go into the exe.
- **The sensors helper**: `dotnet build pulse2\sensors` to try it, and for an installable copy
  `dotnet publish pulse2\sensors -c Release -r win-x64 --self-contained false -o dist\sensors`. It needs the .NET 9 SDK; it
  compiles `ResourceMonitor\Services\CoreSampler.cs` too, the one file it shares with Pulse 1.x.
- **Arguments for testing** (`--nosave`, `--shot`, `--dump`, `--demo-data` and the others), the structure of the code and
  what has been checked: [pulse2/README.md](../pulse2/README.md).
- **The installer and the release workflow**: [INSTALLER.md](INSTALLER.md).
- **The README's screenshots** are off-screen renders with made-up data, so nothing of the PC they are made on is in them:
  `Pulse2.exe --shot dark.bmp --demo-data --dpi 192`, and the same with `--theme light`, converted to WebP.

> **The rest of this page describes Pulse 1.x**, the .NET program in `ResourceMonitor/`.

## Prerequisites

- Windows 10 / 11
- .NET 9 SDK or newer ([download](https://dotnet.microsoft.com/download/dotnet/9.0)): the project targets `net9.0-windows`, and the .NET 10 SDK builds it too
- (Optional) Inno Setup 6.1+ to build the installer (6.1 brought the download page the PawnIO option uses) ([download](https://jrsoftware.org/isdl.php) or `winget install JRSoftware.InnoSetup`)
- (Optional) Visual Studio 2022/2026 or VS Code with C# extension

The Reticle UI library (the author's WPF design system, v1.2.0 onwards) ships as two DLLs in `lib/Reticle`, so nothing else is needed to build.

## Clone

```bash
git clone https://github.com/caste9612/Pulse
cd Pulse
```

## Updating Reticle

`lib/Reticle/README.md` says which Reticle tag the DLLs come from. To move to another tag, with the Reticle repository cloned next to Pulse (`../Reticle`):

```powershell
./scripts/update-reticle.ps1 -Tag v0.5.0
```

It builds Reticle at that tag in a temporary worktree, copies `Reticle.Wpf.dll` and `Reticle.Tokens.dll` into `lib/Reticle` and updates the version line of its README.

## Debug build

```bash
cd ResourceMonitor
dotnet build
```

Output: `bin/Debug/net9.0-windows/Pulse.exe` (~170 KB launcher; the code is in `Pulse.dll` and the DLLs alongside).

Run from VS / Rider / `dotnet run` for a debugging session. Pulse is single-instance: if another Pulse is already running (an installed one, for example), a new instance doesn't start, so close the other first.

## Release build

```bash
dotnet publish -c Release -r win-x64 --self-contained false -p:PublishSingleFile=true -o ../dist
```

Flags explained:
- `-c Release` — optimizations on, no debug symbols inlined
- `-r win-x64` — Windows x64 runtime identifier
- `--self-contained false` — assumes .NET 9 Desktop Runtime is installed (saves ~70 MB exe)
- `-p:PublishSingleFile=true` — bundles managed DLLs into a single exe (native LHM DLLs stay separate)

Result in `dist/`:
- `Pulse.exe` — ~10 MB (includes Reticle and its fonts)
- `libMonoPosixHelper.dll`, `MonoPosixHelper.dll` — native deps of LibreHardwareMonitorLib (~1.5 MB)
- `Pulse.pdb` — symbols (the portable zip includes them, the installer doesn't)

`ResourceMonitor.csproj` Release config also enables:
- `PublishReadyToRun=true` — precompiles managed IL to native code → ~30% less JIT at cold start
- `PublishReadyToRunComposite=true` — better R2R packaging

## Project layout

```
ResourceMonitor/                   namespace ResourceMonitor, assembly Pulse
├── ResourceMonitor.csproj         project file
├── App.xaml / App.xaml.cs         entry point + tray icon + Reticle theme (ReticleTheme, ThemeManager)
├── MainWindow.xaml / .cs          main UI (ReticleWindow, widget pattern) + drag/resize/persist
│
├── Views/
│   └── AppearanceWindow.xaml      Reticle appearance page (accent, theme, transparency, fill, density)
│
├── Services/
│   ├── MetricsService.cs          1s tick: CPU/RAM/Disk/Net via Win32 native
│   ├── NativeMetrics.cs           Win32 P/Invoke (GetSystemTimes, GetIfEntry2, ...)
│   ├── CoreSampler.cs             which process runs on which core (ETW sampling, admin)
│   ├── HardwareMonitor.cs         2s tick: LHM wrapper (temps/clocks/watts)
│   ├── NvidiaGpu.cs               NVIDIA GPUs read directly with NVML
│   ├── CpuSpeed.cs                average CPU speed without MSR clocks (PerfLib V2)
│   ├── GpuWatch.cs                display adapter changes → restart
│   ├── ProcessMonitor.cs          5s tick: top processes by CPU/RAM
│   ├── NetworkMonitor.cs          2s tick: ping, IPs, Wi-Fi
│   ├── DriveMonitor.cs            30s tick: free space per drive
│   ├── TrayIcon.cs                tray icon via Shell_NotifyIconW (no WinForms)
│   ├── AdminStart.cs              unelevated start → the installer's elevated task
│   ├── SettingsService.cs         JSON load/save (%APPDATA%)
│   └── PerfLog.cs                 logs slow ticks (debug)
│
├── Controls/
│   ├── Sparkline.cs               custom-render sparkline chart
│   ├── CoreBars.cs                one bar per logical processor
│   └── MemoryBar.cs               RAM composition bar
│
└── Resources/
    └── app.ico                    multi-resolution icon (scripts/generate-icon.ps1)
```

## Performance measurement

The repo includes `measure-deep.ps1`, which:

1. Stops running Pulse instances (and old `ResourceMonitor` ones). An installed Pulse running as administrator can't be stopped from a non-elevated shell, and then the new instance doesn't start: close it first
2. With `-ClearCache`, clears the single-file extraction cache (`%LOCALAPPDATA%\Temp\.net\Pulse`) for true cold-start timing
3. Launches and measures:
   - `WaitForInputIdle` time (message loop ready)
   - Working set, private memory, handles and threads after 25 s settle
   - Then every second for `-DurationSec` (default 120): CPU % (average, P95, max), working set (average, min/max, growth) and handles
4. Appends a row to `perf-deep.csv` (the path is `$csvPath` at the bottom of the script)

Usage:

```powershell
./measure-deep.ps1 -ExePath .\dist\Pulse.exe -Label "baseline" -ClearCache
```

`-ExePath` defaults to a path on the author's PC, so pass it. On a PC with an Intel integrated GPU the working set of a newly built exe is about 80 MB higher in its first runs (the Intel driver compiles WPF's shaders for a new executable, then reuses them): compare working sets after a couple of runs; private memory is not affected. `measure.ps1`, the shorter v1.0 script (30 s CPU sample, `perf-history.csv`), predates the rename to `Pulse.exe`: it still stops `ResourceMonitor` processes and looks for a "Resource Monitor" window.

History from refactoring (Ryzen 9 7950X reference):

| Label | Exe MB | RAM (MB) | CPU idle % | Notes |
|---|---|---|---|---|
| Initial | 5.07 | 158 | 6.77 | All PerfCounters including per-core CPU |
| r2-no-percore | 5.08 | 157 | 3.18 | Removed 32 per-core CPU counters |
| r3-no-gpu-perfctr | 5.08 | 157 | 1.35 | GPU stats via LHM only |
| r4-r2r | 9.4 | 155 | ~2 | + ReadyToRun precompile |
| current | 9.4 | 146-155 | 1.5-3 | + Wifi/Drive offload to background |
| **v1.1.0 (Win32 native)** | **7.0** | **144** | **~1.5** | PerfCounter replaced with GetSystemTimes / GetIfTable2 / NtQuerySystemInformation |

## Seeing the sensors LHM exposes

To see what LibreHardwareMonitorLib exposes on a new system, run the LibreHardwareMonitor app as admin, with the PawnIO driver installed (without it the CPU temperatures, powers and clocks stay empty): it is built on the same library (ideally take the release matching the `LibreHardwareMonitorLib` version in `ResourceMonitor.csproj`). Look for non-zero values and copy any new sensor names to the filters in `HardwareMonitor.Update()`.

Useful when adding support for new CPU generations.

## Perf log

Pulse writes to `%TEMP%\pulse-perf.log` whenever a tick exceeds its threshold (50 ms metrics, 200 ms hardware/network/procs, 500 ms slow total). Empty file = no UI freezes detected.

## Building the installer

Requires Inno Setup 6.1+:

```powershell
winget install JRSoftware.InnoSetup
```

Build the release first (above), then:

```powershell
& "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer/pulse.iss
```

Output: `installer/Output/Setup-Pulse-vX.Y.Z.exe`, with the version of `#define MyAppVersion` in `pulse.iss`. That define stays 1.0.0 in the repository, because the release workflow overwrites it with the tag: set it by hand for a local installer with the right number.

See [INSTALLER.md](INSTALLER.md) for what the installer does.

## CI/CD

`.github/workflows/release.yml` builds and packages on every `vX.Y.Z` tag:

```bash
git tag v1.0.0
git push origin v1.0.0
```

The workflow runs on Windows runners, calls `dotnet publish` + `iscc.exe`, and uploads both `Setup-Pulse-vX.Y.Z.exe` and `Pulse-vX.Y.Z-portable.zip` to a draft GitHub Release.

Running the workflow by hand (*Actions → Build & Release → Run workflow*) builds the installer and the portable zip as artifacts without creating a release, which is how a branch gets tested.

## Debugging the installed instance

After install, the exe lives at `%LocalAppData%\Programs\Pulse\Pulse.exe`, in both install modes (see [INSTALLER.md](INSTALLER.md#per-user-vs-system-wide)).

To attach a debugger:

1. Launch the installed Pulse. It has no console: its `Debug.WriteLine` messages exist only in Debug builds, in the debugger's Output window
2. In Visual Studio: Debug → Attach to Process → Pulse.exe

Settings + logs paths:

- Settings: `%APPDATA%\Pulse\settings.json` (migrated from `%APPDATA%\ResourceMonitor` if exists)
- Appearance (theme, accent, transparency, fill, density): `%LOCALAPPDATA%\Pulse\reticle-theme.json`
- Autostart: the `Pulse` value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, or the `Pulse` scheduled task (installer option, elevated)
- Perf log: `%TEMP%\pulse-perf.log`

## Contributing

PRs welcome. Conventions:

- 4-space indent (C# default)
- File-scoped namespaces (`namespace X;`)
- Nullable enabled — use `?` and pattern matching
- No comments explaining *what* — explain *why* if non-obvious
- Match existing structure: services in `Services/`, controls in `Controls/`
- Test on at least one AMD and one Intel system before submitting CPU-related changes
