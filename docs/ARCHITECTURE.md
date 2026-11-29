# Architecture

> **This page describes Pulse 1.x**, the .NET program in `ResourceMonitor/`. From 2.0 Pulse is the C++ program in
> `pulse2/`: its structure is in [pulse2/README.md](../pulse2/README.md).

How Pulse is structured under the hood.

## High-level

```
                         ┌─────────────────────────────────────┐
                         │  MainWindow (ReticleWindow, Mica)   │
                         │                                     │
                         │  ┌──────────────────┐               │
                         │  │  Sparkline x3,   │  ◄── values   │
                         │  │  MirrorSpark x2  │      arrays   │
                         │  └──────────────────┘               │
                         │  ┌──────────────────┐               │
                         │  │  TextBlocks +    │  ◄── strings  │
                         │  │  lists (drives,  │               │
                         │  │  top processes)  │               │
                         │  └──────────────────┘               │
                         └────────────▲────────────────────────┘
                                      │ Dispatcher.BeginInvoke
                                      │ (UI thread updates)
┌─────────────────────────────────────┼──────────────────────────────┐
│                       App.OnStartup │                              │
│                                     │                              │
│  ┌──────────────────┐  ┌────────────┴─────────┐                    │
│  │ AppSettings JSON │  │ MetricsService       │ ◄── fires every 1s │
│  │ %APPDATA%\Pulse  │  │ (CPU%, RAM, Disk,    │     on dispatcher  │
│  │ \settings.json   │  │  Net via Win32)      │                    │
│  └──────────────────┘  └──────────────────────┘                    │
│                                                                    │
│  ┌──────────────────┐  ┌──────────────────────┐                    │
│  │ HardwareMonitor  │  │ ProcessMonitor       │                    │
│  │ (LHM lib, 2s)    │  │ (Process.*, 5s)      │                    │
│  └─────┬────────────┘  └──────────────────────┘                    │
│        │                                                           │
│        │ Ring-0 via signed driver                                  │
│        ▼                                                           │
│  ┌──────────────────────────────┐                                  │
│  │ Kernel driver (Ring 0)       │  PawnIO (Intel and AMD),         │
│  │ exposes MSR / SMU / NVAPI    │  installed separately            │
│  └──────────────────────────────┘                                  │
│                                                                    │
│  ┌──────────────────┐  ┌──────────────────────┐                    │
│  │ NetworkMonitor   │  │ DriveMonitor         │                    │
│  │ (ping, IPs, 2s)  │  │ (DriveInfo, 30s)     │                    │
│  └──────────────────┘  └──────────────────────┘                    │
│                                                                    │
│  ┌──────────────────────────────────────────────────────┐          │
│  │ TrayIcon (Win32 Shell_NotifyIconW) + WPF ContextMenu │          │
│  └──────────────────────────────────────────────────────┘          │
└────────────────────────────────────────────────────────────────────┘
```

## Service polling intervals

Different metrics update at different rates to balance freshness vs CPU cost:

| Service | Interval | Cost per tick | Why |
|---|---|---|---|
| MetricsService | 1 s | ~5 ms | Direct Win32 calls through `NativeMetrics`; runs on the UI thread (`DispatcherTimer`) |
| HardwareMonitor (LHM, NVML) | 2 s | ~5 ms with an NVIDIA GPU, ~80 ms through LHM alone | CPU sensors through LHM, the shown GPU through NVML when it's an NVIDIA (see below), the average CPU speed when LHM has no core clocks (`CpuSpeed`, ~0.4 ms); background thread |
| ProcessMonitor | 5 s | 50-200 ms | Process.GetProcesses is expensive; background thread |
| NetworkMonitor | 2 s | <5 ms (ping) | Async ping to 8.8.8.8; the active adapter and the local IP (`GetAllNetworkInterfaces`, ~30 ms with 65 interfaces) only when Windows reports an address change and once a minute, on a background thread (until v1.3.0 every 2 s); `netsh wlan` only when the active connection is Wi-Fi (every 30 s: until v1.2.0 every 8 s even on a cable, 31 ms of CPU each); public IP every 10 min |
| DriveMonitor | 30 s | <5 ms | DriveInfo is fast; can stall on sleeping HDDs (background) |

The 1 s tick is cheap enough to run on the UI thread. All slower work happens on `Task.Run` background threads, and the UI thread only does the final text/sparkline updates.

**GPU sensors.** LibreHardwareMonitor reads every sensor of every GPU: on the reference RTX 5070 Ti that is 41 sensors, about twenty D3D engines and the PCIe traffic among them (which the driver samples with a wait), 73 ms and 15 ms of CPU every two seconds, for the six values the widget shows. So the first full read still goes through LHM and chooses the GPU to show as before (the largest plausible VRAM). From then on:

- if it is an NVIDIA GPU that `Services/NvidiaGpu.cs` can see through NVML (the NVIDIA driver's own library, `nvml.dll` loaded only from System32 or the driver's NVSMI folder, never from the app folder), those six values come from NVML, about 1 ms, and LHM no longer reads any GPU. Any missing piece (no NVIDIA driver, an NVML without the `_v2` functions, no device answering load and memory) leaves LHM in charge; a failed read at run time hands the GPU back to LHM; `PULSE_NO_NVML=1` keeps LHM;
- otherwise LHM keeps reading, but only the chosen GPU: the others (an integrated GPU next to a discrete one) cost time, and the integrated GPU's power sensor (53 W at idle on the reference 7950X, overlapping the CPU package power) inflated the PC power estimate by about 50 W.

Measured with Pulse's own `HardwareMonitor` on the reference PC, not elevated: a sensor read went from 84 ms (22 ms of CPU) to 4.8 ms (1 ms of CPU), with the same values.

A GPU with no memory of its own, an integrated one (LHM's `gpu-intel-integrated`, or any GPU with shared memory only), is chosen only when no card has dedicated memory. An Intel integrated GPU has no "GPU Core" load and no "GPU Memory" sensors, only the D3D statistics of the adapter: the load is that of the busiest engine (3D, copy, video...), the way Task Manager computes it, and the memory is the RAM shared with the CPU (`GpuMemShared`, "shared" in the widget). Its power is left out of the PC estimate (`GpuIntegrated`): it is part of the CPU package. Until v1.3.0 such a GPU read 0%.

Performance log: ticks that exceed thresholds (50 ms metrics tick, 200 ms hardware/network/process ticks, 500 ms whole slow tick) get logged to `%TEMP%\pulse-perf.log` for debugging UI freezes. The same file gets a line when the core sampling of an elevated Pulse can't start or delivers no samples (see "Which process runs on which core").

## Data flow

1. **MetricsService timer fires** (1 s, UI thread) → `NativeMetrics` reads the CPU times (`GetSystemTimes`), the times of every logical processor (`NtQuerySystemInformation`, `SystemProcessorPerformanceInformation`), memory (`GlobalMemoryStatusEx`, `GetPerformanceInfo` for the committed memory, `NtQuerySystemInformation` for the memory lists, `SystemMemoryListInformation`, and the page files, `SystemPageFileInformation`), the system-wide I/O byte counters (`NtQuerySystemInformation`, `SystemPerformanceInformation`), the counters of the physical adapters that are up (`GetIfEntry2`; which adapters, `GetIfTable2` says every 10 s and as soon as one goes down: reading the whole table every second cost 2.4–3 ms with 64 interfaces, with peaks over 100 ms) and the clock Windows reports (`CallNtPowerInformation`, the last fallback for the CPU clock). CPU %, the per-core loads and the disk/network rates come from the delta with the previous sample. Which logical processors share a physical core is read once, at startup (`GetLogicalProcessorInformationEx`). With Pulse elevated, `CoreSampler` adds which processes ran on each core (see below).
2. Raises `Updated` event.
3. `MainWindow.OnMetricsUpdated` updates TextBlocks and assigns a fresh `ToArray()` of each 60-value history to its graph: load and temperature to the three `Sparkline`s (CPU, RAM, GPU), in and out to the two `MirrorSpark`s (NET, DSK), kept as separate histories in bytes per second. The same tick sets the level behind each metric (`LevelTint`: the value now and the highest of its history) and the fresh per-core array of `CoreBars`. Every assignment triggers `OnRender`.
4. **Slow tick fires** (2 s, separate timer) → background `Task.Run(_hw.Update)` (LHM, and the average CPU speed when LHM has no core clocks), then `_net.UpdateAsync()`, then back on the UI thread to update temp/clock/watt/IP labels.
5. `MetricsService.GpuExternal`, `VramUsedExternalGb`, `CpuTempExternal` and `GpuTempExternal` are set from `HardwareMonitor` outputs, so the GPU sparkline and the two temperature histories still advance on the 1 s tick (`NaN` when there is no reading).
6. **Process tick** (5 s) and **drive tick** (30 s) scan on `Task.Run`, then replace the items of the *Top CPU* / *Top RAM* panels and of the drive list. `ProcessMonitor` samples every process as before, then adds up the processes with the same name (case-insensitive) into one `ProgramSample`: CPU and working set summed, the process IDs ordered from the heaviest. A row of the panels is a program.

## The panel layout

From v1.4.0 every metric is a `Grid` with the same three columns: 168 units of text, a 12-unit gap and the graph (`*`). Inside the text column a second grid (38, 70, `*`) holds the label, the main value and the second value, the last two right-aligned, so a value that gets longer never moves another one and the five graphs start at the same place. The row under it has the one detail line of the metric on the left and, under the graph, its bar (cores, memory, VRAM), the addresses (NET) or the time ruler (DSK). An integrated GPU has no memory of its own to draw a bar for: its name, which says which GPU is shown on a PC without a graphics card, takes that place; the name and the clocks of a graphics card are in the tooltip of the GPU row. The text column fits its values by construction, so the Fit button measures only the header and the address line at their longest text.

`Controls/LevelTint.cs` sits behind the text of each metric: a track in the series colour at 5 %, the same colour at 18 % from the left for `Value` (0 to 1) of the width, solid only on a 2-unit line along the bottom, and a small tick at `Peak`, the highest value of the 60-second history (`TickWidth` × `TickHeight`, 2 × 6 units). No vertical edge crosses the text. NET and DSK have two of them, one per direction (the second at 60 % strength), starting after the label and the arrows, with the tick as a 4 × 2 dash on the bottom edge: in 16-unit rows the digits reach almost to the edge, and a taller tick would end up over them; their value is logarithmic, `log10(KB/s) / 6`, i.e. 1 KB/s to 1 GB/s, because the graph next to them already has the linear scale.

## CPU speed without the MSR sensors

LibreHardwareMonitor reads the core clocks from the MSRs, so only with the PawnIO driver and administrator rights (`docs/HARDWARE-SUPPORT.md`). The clock Windows gives cheaply, `CallNtPowerInformation`, is the base clock on recent Intel processors: 3.50 GHz at all times on the i9-11900K test PC. Task Manager's *Speed* is the base clock times *% Processor Performance*, a counter of the kernel's *Processor Information* counterset that goes over 100 % with turbo: the average performance of the cores while they run.

`Services/CpuSpeed.cs` reads it with the PerfLib V2 consumer API of advapi32 (`PerfOpenQueryHandle`, `PerfAddCounters`, `PerfQueryCounterData`): the counterset by GUID, the counters by their English names (a Windows in another language works the same), the `_Total` instance, and the ratio between the counter and its base from one read to the next. `HardwareMonitor` opens it at start when Pulse is not elevated or PawnIO is missing, otherwise only if the core clocks don't come, and reads it at each slow tick; `HardwareMonitor.CpuClockIsAverage` tells the widget which clock it shows, for the tooltip.

PDH gives the same values (checked side by side on the i9-11900K, to the decimal) but costs 6.4 MB of private memory and 420 ms at the first query, for its counter name tables; PerfLib V2 under 1 MB and about 0.4 ms per read. The distribution of the performance states (`NtQuerySystemInformation`, class 100) would be cheaper still, but gave nothing usable on that CPU.

## Sparkline rendering

`Controls/Sparkline.cs` is a `FrameworkElement` (not UserControl) that overrides `OnRender(DrawingContext)`. It:

- Draws the time grid first: a 1-pixel vertical line every `GridStep` samples (10, i.e. ten seconds) counted from the newest, in `GridBrush` (the text colour at 7 %, 10 % on the light theme)
- Reads `Values` (an enumerable of 60 doubles) into a `Point[]` buffer reused between renders
- Normalizes to `MaxValue` (100 for CPU, RAM and GPU; `AutoScale="True"`, the highest value, is no longer used by the widget)
- Smooths the line: a cardinal spline (tension 0.5) written as cubic Bezier segments
- Builds a `StreamGeometry` for the fill (closed area to baseline) and a second one for the stroke line
- Draws the fill (vertical gradient from `FillOpacity` to transparent), the stroke and a dot with a halo on the last value (`ShowEndDot`)
- Draws `TempValues`, when given (CPU and GPU), as a thin straight line in `TempStroke` on the same 0 to `MaxValue` scale, so the degrees read on the scale of the percentages; the line breaks where a value is `NaN`

The gradient and halo brushes are cached and rebuilt only when the colour changes. The dotted grid under the curve is not drawn here: it is the `Reticle.Brush.Dots` background of the hosting border (`SparkBed` in `MainWindow.xaml`).

`Values` is registered with `FrameworkPropertyMetadataOptions.AffectsRender`, so any assignment re-triggers render. The MainWindow assigns a fresh `ToArray()` of each history every tick.

`Controls/MirrorSpark.cs` draws NET and DSK: `Above` (downloaded, read) over the middle line and `Below` (uploaded, written) under it, each as an area with its line, the second lighter, with the same time grid (`Sparkline.DrawGrid`). The lines are straight from one second to the next: the rates jump, and a smoothed curve would overshoot them. `MaxValue` is not the peak: `MainWindow.SetMirror` picks the smallest round scale that holds the highest value of both histories (1-2-5 steps from 100 KB/s to 10 GB/s) and writes it in the corner of the graph, so the peak of the minute takes at least two fifths of the height and a change of scale shows as text. With steps of ten the peak could be a tenth of a 16-unit half, two pixels: on the reference PC, where the I/O counters pass 100 MB/s almost every minute, the disk graph was a flat line on the 1 GB/s scale. Below 100 KB/s the scale doesn't go, so a quiet minute stays flat. Under the DSK graph a 12-column grid (4 parts, then eleven of 5: the 59 steps between 60 samples) places the ruler texts "50 s" … "now" on their grid lines; the ruler holds for all five graphs.

`Controls/CoreBars.cs`, under the CPU sparkline, works the same way: one bar per logical processor from the latest sample (no history, no animation), the threads of one physical core side by side, a track in the series colour at 10 % and the fill from the bottom. Gaps and edges are rounded to device pixels, so the narrow bars stay sharp at any scale.

`Controls/MemoryBar.cs`, under the RAM sparkline, is the composition bar of Task Manager drawn the same way: in use, modified, standby (shown as "in cache") and free from the left, in the RAM colour at 100 %, 60 %, 30 % and 10 % (the free part is the track), with a 1 px gap between parts. "In use" is what the memory lists leave: total minus free, modified and standby.

## Which process runs on which core

Windows keeps no cheap answer to "which process is on which core": the scheduler moves threads between cores all the time. `Services/CoreSampler.cs` asks the kernel for samples instead, the way profilers do:

- It opens a real-time ETW session in system-logger mode (`EVENT_TRACE_SYSTEM_LOGGER_MODE`, so it doesn't take the single *NT Kernel Logger*), named `Pulse core sampling`, with the `PROFILE` and `THREAD` flags, only while there is a process to colour: `MainWindow` asks for it at each process tick (`MetricsService.SetCoreSampling`), and the session opens and closes off the UI thread. With the PC idle there is none, so nothing is sampled. Only an elevated Pulse can open it; otherwise the core tooltip says that the colours need the administrator.
- The profiling interval is global: Pulse sets it to 10 ms (100 samples per second per logical processor, instead of Windows' default 1 ms) and puts the previous value back when the session closes, unless someone else changed it meanwhile. If it can't set it, it closes the session rather than run at ten times the samples.
- A background thread runs `ProcessTrace`. Each `SampledProfile` event says which thread was running on which processor; the thread events (`DCStart` for the threads alive at startup, then `Start` and `End`) map threads to processes, and a thread seen nowhere is looked up once with `OpenThread` + `GetProcessIdOfThread`.
- The samples are counted per core in four columns: the three tracked programs and everything else; idle samples don't count. A program is all the processes with its name: `Track` gets, for each colour, the name and the process IDs, and the process of a sample is looked up in a process-to-colour dictionary that is replaced as a whole at each process tick, never changed while the ETW thread reads it. The counts of a colour start again only when its program changes, not when one of its processes comes or goes. Every second `MetricsService` takes the shares of the last two seconds, and `CoreBars` draws them as layers inside each bar, whose height still comes from the per-core times of `NtQuerySystemInformation`.
- `MainWindow` chooses the tracked programs at each process tick: the programs of *Top CPU* that use at least half a core (all their processes together), up to three. A program keeps its colour until it drops below a quarter of a core, so one hovering around the threshold doesn't blink.
- The session is stopped when the last tracked process goes and on exit (`ExitApp`, with `ProcessExit` as a fallback). If Pulse is killed while sampling the session stays open without a consumer; an elevated Pulse closes it at its next start.
- `PULSE_NO_CORE_SAMPLING=1` turns it off, like `PULSE_NO_LHM` and `PULSE_NO_PROC`.

Cost of an open session, measured on the Ryzen 9 7950X reference with the PC idle, an elevated build and the sampling on and off alternated in two 40 s rounds: Pulse's own CPU 3.30% of one core with it, 3.34% without (no measurable difference), private memory +1 MB. The kernel side (about 3,200 samples per second on 32 logical processors) didn't show in the system-wide busy time, whose noise on an idle PC was larger (1.5–2.9% in both cases).

## State persistence

Window state lives in a single JSON file at `%APPDATA%\Pulse\settings.json` (on first launch it is copied from `%APPDATA%\ResourceMonitor\settings.json`, the pre-v1.1.0 location, if only that one exists):

```json
{
  "Left": 2654, "Top": 59,
  "Width": 670, "Height": 519,
  "IsVisible": true,
  "Topmost": true,
  "StartHidden": false,
  "AutoStart": false
}
```

Saved on `LocationChanged`, `SizeChanged`, on close, when the widget is hidden or shown, and on toggle of tray menu options.

The appearance (theme, accent, transparency, fill, density) is saved by Reticle in `%LOCALAPPDATA%\Pulse\reticle-theme.json` (see below). *Start with Windows* writes the `Pulse` value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.

## UI: Reticle

From v1.2.0 the widget is built on Reticle, the author's WPF design system (v0.6.1, as the two DLLs in `lib/Reticle`, updated with `scripts/update-reticle.ps1`):

- `App.xaml` merges `ReticleTheme` (the app defaults: dark, green accent, Mica, compact) and `ReticleControls`; `App.OnStartup` loads the user's choices with `ThemeManager.Current.Initialize(new JsonThemeSettingsStore("Pulse"))`, i.e. `%LOCALAPPDATA%\Pulse\reticle-theme.json`.
- `MainWindow` is a `ReticleWindow` without caption bar (`ShowCaption="False"`) that hosts a `TickBorder` frame: the widget pattern of Reticle. No `AllowsTransparency`, no `DropShadowEffect`: the transparency is the Windows 11 backdrop (Mica by default, Acrylic or opaque from *Appearance...*), composed by DWM instead of copied back from the GPU on every update.
- Since Reticle 0.6.0 there is no WPF `WindowChrome` either: `ReticleWindow` answers `WM_NCCALCSIZE` (the whole window is client area) and `WM_NCHITTEST` (6-unit resize borders) itself. With `ShowCaption="False"` its drag area is 0 high, so dragging the header and double-clicking it stay Pulse's own handlers.
- The tray menu switches the theme (*Theme*); *Appearance...* opens Reticle's `AppearanceSettingsView` with `TextLanguage="English"` (Reticle 0.6.1; the library default is Italian). Every change is applied live and saved.
- Series colours: CPU, GPU, NET and DSK use the theme tones (info, success, warning, danger); RAM violet and temperature amber are fixed categories, with darker shades on the light theme (`MainWindow.UpdateSeriesBrushes`).
- Reticle's animations and timers run only while the widget is on screen. Pulse's own polling keeps running while the widget is hidden in the tray, so the values are current when it comes back: hidden costs less CPU than visible, not zero (see the v1.2.0 figures in the README).

## Tray icon without WinForms

WPF doesn't include a `NotifyIcon`. Three ways to get one:

1. Third-party NuGet (e.g., `H.NotifyIcon.Wpf`) — adds dependency
2. Enable WinForms in the WPF project (`<UseWindowsForms>true</UseWindowsForms>`) and use `System.Windows.Forms.NotifyIcon` — what Pulse did before v1.0.0; loading the WinForms assemblies cost 20-30 MB of RAM
3. Call the Windows shell directly — what Pulse does

`Services/TrayIcon.cs` registers the icon with `Shell_NotifyIconW` (`NOTIFYICON_VERSION_4`) and gets its messages through a message-only window (an `HwndSource` parented to `HWND_MESSAGE`). The icon is the exe's own, loaded with `ExtractIconEx`. Left click shows or hides the widget, double click brings it back, right click opens a WPF `ContextMenu` at the mouse position: `App.PopulateMenu` rebuilds it at every opening, and it takes its style from the Reticle theme.

## Single instance

A named mutex `Pulse.SingleInstance` is created at startup (`ResourceMonitor.SingleInstance` before v1.1.0). If already taken, the second launch silently exits, so a build started while another Pulse is running doesn't start: close the other one first. It exits without touching the mutex: until v1.2.0 `OnExit` released it anyway, and the second Pulse crashed on its way out (a crash the restart task below would have restarted forever). If Windows denies a Pulse without the rights access to the mutex of an elevated one, that too means a Pulse is running.

The exceptions are the restarts, whose previous process may still be on its way out: with `--restart` (after a display driver change, or *Restart as administrator*, which before could see the old Pulse still running and quit) or `--after-crash` (from the restart task) the new Pulse waits up to 10 s for the mutex.

## Starting elevated

With *Start with administrator privileges* the installer registers the `Pulse` logon task with the highest privileges (`docs/INSTALLER.md`): Windows starts it elevated at logon, without a UAC prompt. Every other start is a normal user's: *Launch Pulse* at the end of the installer (Inno Setup runs it as the user who started the setup, unelevated even from an elevated setup), the Start menu, the desktop icon. Until v1.3.0 Pulse then ran without the rights until the next logon.

`Services/AdminStart.cs` closes that gap. A Pulse started with no arguments, by an administrator whose token is the UAC-limited one, reads the task through the Task Scheduler COM API (`Schedule.Service`). If the task is enabled, runs with the highest privileges, belongs to the same user and starts this very `Pulse.exe`, Pulse releases the single-instance mutex, runs the task, waits up to 10 s for the elevated Pulse to take the mutex and exits. In every other case it carries on unelevated, as before:

- no task, a disabled one, or one that starts another exe (a portable copy, a test build);
- a standard user or UAC turned off, where the task would start an unelevated Pulse anyway;
- any COM error;
- no elevated Pulse within 10 s: the first one takes the mutex back.

`SettingsService.AllowAdminHandOff` allows one hand-off a minute (`%APPDATA%\Pulse\admin-start.txt`), so a task that started an unelevated Pulse could not bounce forever. Restarts (`--restart`, `--after-crash`) and `--appearance` never hand off: they already have their rights, and a task can't pass arguments. `PULSE_NO_ADMIN_START=1` turns it off. A hand-off, a task that exists but is not used, or one that brings no elevated Pulse leaves a line in `%TEMP%\pulse-perf.log`.

## Staying up

Two things closed Pulse for good before v1.3.0, and both now bring it back:

- **A display driver change.** `Services/GpuWatch.cs` registers for display adapter arrival and removal with `CM_Register_Notification` (no window, nothing to do until it fires). On the first notice `HardwareMonitor.Pause()` stops every sensor read, also between two hardware items of a running update, because an NVML call with the old driver's handle crashes the process (a native access violation .NET can't catch: what happened on 10/10/2026, four seconds after an NVIDIA driver update). Five seconds after the last notice Pulse restarts itself: `App.RestartAfterGpuChange` saves the window, closes the tray icon and the metrics (the core sampling session too), releases the mutex and starts `Pulse.exe --restart`, which inherits the same token, so an elevated Pulse stays elevated. LibreHardwareMonitor is not closed: closing it would call into NVML too. A new process is also simpler and safer than reopening NVML inside the old one, which would keep the `nvml.dll` it loaded with the old driver.
- **A crash.** The installer's `Pulse restart` task (see `docs/INSTALLER.md`) starts `Pulse.exe --after-crash` ten seconds after Windows logs the crash; `SettingsService.AllowCrashRestart` keeps the last restarts in `%APPDATA%\Pulse\crash-restarts.txt` and refuses a fourth one within ten minutes.

Both were checked on test builds with a simulated driver change and a deliberate crash: the restarted Pulse came back in 0.7 s and in 11 s, at the same place on screen; four crashes in a row gave three restarts and a refusal.

## Build configuration

`ResourceMonitor.csproj` key flags:

- `<TargetFramework>net9.0-windows</TargetFramework>`, `<UseWPF>true</UseWPF>` — WPF on .NET 9, no WinForms
- `<AssemblyName>Pulse</AssemblyName>` — the exe is `Pulse.exe`; the namespace stays `ResourceMonitor`
- `<ServerGarbageCollection>false</ServerGarbageCollection>` — Workstation GC: lower memory floor
- `ConcurrentGarbageCollection`, `TieredCompilation`, `TieredPGO` set to `true` — the .NET defaults, made explicit
- `<PublishReadyToRun>true</PublishReadyToRun>` (Release) — precompiled IL: ~30% less JIT at cold start, +4 MB exe size
- `<PublishReadyToRunComposite>true</PublishReadyToRunComposite>` (Release) — composite for better startup
- `LibreHardwareMonitorLib` 0.9.6 from NuGet; `Reticle.Wpf` and `Reticle.Tokens` referenced as DLLs from `lib/Reticle`
- Framework-dependent + single-file deployment → ~10 MB exe (Reticle and its fonts included) + 1.5 MB native DLLs

## What got removed for performance

Earlier iterations measured ~6.77% idle CPU. Optimizations dropped it to ~1.5%:

1. **Per-core CPU counters** (16-32 PerfCounters) — we collected them but never displayed. Removed. The per-core bars that came later read every core with one `NtQuerySystemInformation` call per tick.
2. **GPU Engine counter sum** (100+ instances) — replaced by single LHM read for GPU load %.
3. **GPU Adapter Memory counter** — replaced by LHM `GPU Memory Total/Used` sensors.
4. **NetworkMonitor.UpdateWifi sync `netsh` call** — moved to `Task.Run` (was blocking UI up to 800 ms every 8 s).
5. **DriveMonitor.Update sync `DriveInfo.GetDrives`** — moved to `Task.Run` (could stall on sleeping HDDs).

Later releases removed whole layers:

- v1.0.0: WinForms (the tray icon, see above) and `System.Management` (WMI)
- v1.1.0: `PerformanceCounter` altogether, replaced by the Win32 calls of `NativeMetrics` (~45 ms → ~5 ms per tick)
- v1.2.0: the layered transparent window (`AllowsTransparency`) and its drop shadow, replaced by the Mica backdrop

See `docs/BUILD.md` for the measurement methodology and `measure-deep.ps1`.
