# Pulse

**A small system monitor widget for Windows.**

[![Latest release](https://img.shields.io/github/v/release/caste9612/Pulse?style=flat-square&color=69f0ae)](https://github.com/caste9612/Pulse/releases/latest)
![Platform: Windows 10/11](https://img.shields.io/badge/platform-Windows%2010%2F11-4c8dff?style=flat-square)
[![License: MIT](https://img.shields.io/badge/license-MIT-7c5cff?style=flat-square)](LICENSE)

Task Manager is big, doesn't remember its position and size, and has to be opened every time. Pulse is a
small window that starts with Windows: it shows CPU per core, RAM, GPU, network and disk with graphs of the
last minute. From 2.0 it is one native program of under 1 MB with nothing to install beside it, and it uses
about a third of a percent of one core.

<p>
  <img src="docs/screenshots/dark.webp" width="420" alt="Pulse with the sensors helper running: CPU with temperature, power and per-core bars colored by program, RAM, GPU, network and disk with mirrored graphs, drives, top programs" />
  <img src="docs/screenshots/light.webp" width="420" alt="Pulse with the light theme" />
</p>

## Download

Download `Setup-Pulse-vX.Y.Z.exe` (installer) or `Pulse-vX.Y.Z-portable.zip` from the
[latest release](https://github.com/caste9612/Pulse/releases/latest).

- **Windows 10 or 11**, 64-bit. The panel needs nothing else. The helper that reads the CPU's sensors is a
  .NET program and needs the [.NET 9 Runtime](https://dotnet.microsoft.com/download/dotnet/9.0); without it
  everything else works and the CPU temperature reads `n/a`.
- The installer offers *Start with Windows*, *CPU temperature, power and program colours in the core bars*
  with *Install the PawnIO driver* under it, and a desktop shortcut. Only the second asks for administrator
  rights, once.
- **Coming from Pulse 1.x**: the installer updates it in place. The panel opens where the old one was, as
  wide, with its theme, accent and density; the old program, its two scheduled tasks and its autostart are
  taken away. If the update gives trouble, uninstall Pulse 1.x from Windows first and then install 2.0: that
  way is the one that was tried. What 2.0 does not have yet is [below](#coming-from-pulse-1x).
- The portable build runs from any folder: extract it and start `Pulse2.exe`.
- Pulse is not code-signed, so SmartScreen may say *"Windows protected your PC"* the first time: choose
  **More info**, then **Run anyway**.

## What it shows

- **CPU**: usage, clock, temperature and power; one bar per logical processor (the threads of a core side by
  side) and the load counted in full cores. With the sensors helper the bars also show, in color, how much of
  each core the busiest programs take.
- **RAM**: usage, available memory and the composition bar of Task Manager (in use, modified, cached, free);
  the tooltip adds committed memory and page file usage.
- **GPU**: usage, temperature and video memory with its bar. NVIDIA cards are read through NVML, which adds
  power and clocks; the others (AMD, Intel, integrated) from Windows, as Task Manager does.
- **Network**: download and upload speed, the adapter or the Wi-Fi name and signal, local and public IP, ping.
- **Disk**: read and write speed, and a row for each drive with its free space.
- **Top programs**: the six using the most CPU and the most memory, every five seconds, with the processes
  of the same program added up and counted ("chrome ×21"); right-click one to open its folder, see its
  properties, search it online or end it.
- **System**: uptime and an estimate of what the whole PC takes from the wall, power supply losses included.
- **A NAS, if you have one**: a box under the drives that says whether it is on and how full it is, with a
  button that turns it on (Wake-on-LAN) and off (over ssh). It is set up in a window of its own, from
  *Settings…*, and does not exist until you do: see [The NAS](pulse2/README.md#the-nas).

Every value has a graph of the last minute (or of the last 5 minutes, 15 minutes or hour: it is a setting),
all five drawn the same way and starting at the same place:
load and temperature for CPU and GPU, download over upload and read over write for network and disk, on a
scale written in the corner. Behind each value is its level of the moment, with the highest of the last
minute marked. Move the mouse over a graph and a line on all five marks that second, with its values.

The header has a **fit** button (the smallest size that shows everything) and a **corner** button (sends
the widget to a corner of its screen). The tray menu switches between dark, light and Windows theme, opens
*Settings…* (accent, transparency, density, how long the graphs show, which sections and which drives are
shown) and toggles *Always on top* and *Start with Windows*.
Hidden in the tray, with the session locked or the display off, Pulse keeps reading and draws nothing.

## CPU temperature and power

The panel never runs with administrator rights. What needs them is in a second, small program without a
window, the **sensors helper**:

- **CPU temperature, power and the fastest core's clock** need the rights *and* the **PawnIO** driver, through
  which LibreHardwareMonitor reads the CPU's registers. Without them they read `n/a`, and the clock is the
  average speed of the cores at work, as in Task Manager.
- **The programs on each core** (the colors in the core bars) need the rights only.

The installer's option registers a Scheduled Task that starts the helper at logon, elevated, with no UAC
prompt each time, as HWiNFO64 or MSI Afterburner do; the panel asks Windows to start that task when it
finds nobody on the other side. With the panel closed the helper reads nothing. *Install the PawnIO driver*
downloads PawnIO's official setup, checks it and installs it; PawnIO can also be installed from
[pawnio.eu](https://pawnio.eu) or with `winget install namazso.PawnIO`.

The details per CPU family are in [docs/HARDWARE-SUPPORT.md](docs/HARDWARE-SUPPORT.md), the installer and
its task in [docs/INSTALLER.md](docs/INSTALLER.md).

## Coming from Pulse 1.x

Pulse 2.0 is written again from nothing, in C++ on Windows alone, and draws the panel of 1.4. Some things of
1.x are not in it yet:

- the **SSD temperature**, and the **power of graphics cards other than NVIDIA** (Windows does not know it);
- the **blurred backdrop**: transparency in 2.0 is the whole panel letting what is behind it show through;
- an **accent typed as a colour code** (there are four, plus the colour Windows uses);
- **vertical scrolling**: the window is as high as its content;
- the task that **restarted Pulse after an error**.

Settings moved from `%APPDATA%\Pulse\settings.json` to `%APPDATA%\Pulse2\settings.txt`; the old files are
read once and left where they are. Pulse 1.4.0 stays among the
[releases](https://github.com/caste9612/Pulse/releases), and its source in `ResourceMonitor/`.

## Footprint

First readings on the reference PC (Ryzen 9 7950X, RTX 5070 Ti, Windows 11), single runs with the PC in use,
not yet a measurement like those of 1.x: about 0.3% of one core with the widget visible and 0.1% hidden in
the tray; 42 MB of private memory just started, half of it the NVIDIA library, and 57 MB after four hours.
Pulse 1.4.0 measured 1.7% and 130 MB. How it is done, and what is still unknown about the memory, is in
[pulse2/README.md](pulse2/README.md#first-figures).

## Build from source

```bat
git clone https://github.com/caste9612/Pulse
cd Pulse
pulse2\build.cmd
dotnet publish pulse2\sensors -c Release -r win-x64 --self-contained false -o dist\sensors
```

`build.cmd` needs Visual Studio with the 64-bit C++ compiler and writes `pulse2\out\Pulse2.exe`: no
libraries to fetch, the fonts are in the exe. The second command builds the sensors helper and needs the
.NET 9 SDK. Arguments, structure and tests are in [pulse2/README.md](pulse2/README.md), the installer in
[docs/INSTALLER.md](docs/INSTALLER.md). [docs/BUILD.md](docs/BUILD.md) and
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) describe Pulse 1.x.

## License

[MIT](LICENSE). The sensors helper bundles LibreHardwareMonitorLib (MPL 2.0); the panel carries four fonts
under the SIL Open Font License: see [licenses/](licenses/README.md).
