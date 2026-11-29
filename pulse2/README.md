# Pulse 2

Pulse rewritten in C++ on Windows alone: no external libraries, no exceptions, no C++ standard library, one exe of
under 1 MB with its fonts inside. It is Pulse from 2.0; the releases up to 1.4 are the WPF program in
`ResourceMonitor/`. What a user needs to know is in the [main README](../README.md); this page is how it is made and
what has been checked.

It draws the panel of Pulse 1.4 (one text column, the level behind each value, mirrored network and disk graphs,
programs instead of processes) with Direct2D rendered by the CPU, on an opaque background: in the prototype measured on
26/11/2026 the GPU path cost about 60 MB for its driver alone, the software one about 14.

## What is there

- **Readings that need no rights**, each checked against Windows' own figures:
  - every second, on the window thread: CPU and every logical core (with the physical core it belongs to), memory with
    its page lists, committed memory and page file, disk and network rates (physical adapters only);
  - on a worker thread: programs every 5 s (one call for all processes, added up by name), the graphics card every
    2 s (an NVIDIA one through NVML, any other from Windows: see below), the average CPU speed as in Task Manager
    (PerfLib V2, with the clock Windows reports as a fallback), ping, adapter and local address (when Windows reports
    a change and once a minute), the Wi-Fi name and signal every ten seconds, drives every 30 s, the public address
    every ten minutes.
- **Graphics cards other than NVIDIA** (AMD, Intel, integrated ones), and an NVIDIA one without its library, are read
  from Windows, with what Task Manager shows and no rights: the card with the most memory of its own among the real
  ones (DXGI), and from the graphics kernel (D3DKMT) the load of its busiest engine, the memory of its segments and the
  temperature where the driver reports one. An integrated card has little memory of its own and uses the PC's: that is
  the one shown, as `Shared`. Windows does not know the watts: the field stays empty and the PC estimate says so.
  Checked on the reference PC with `PULSE_NO_NVML=1`: on the RTX 5070 Ti the same temperature as NVML within a degree
  and 1.78 GB of memory in use where Windows' counter said 1.70; on the processor's integrated Radeon
  (`PULSE_GPU=1`) 0% load, 38°C and 0.03 GB of shared memory, as Windows' counter. **Not seen: a PC whose only card is
  an AMD or Intel one, and a discrete AMD or Intel card under load.**
- **The Wi-Fi name and signal** are read (Windows' WLAN API, from `wlanapi.dll` loaded by hand: where the WLAN service
  is not installed the DLL is missing) while the adapter that leads out is the wireless one, and written where the
  adapter's name is; a long name is the part that gets shortened. **Seen only in part**: the reference PC's wireless
  card is not connected, so the reading found one card and none connected, as Windows says, and a connected network
  has only been rendered with a made-up name (`--shot --demo-wifi`).
- **Five graphs, one style**: the same curve, line width, fade and dot on the latest value for CPU, memory, GPU,
  network and disk, each as long as the bars under it and each with its scale written in the corner (`100` for the
  three percentages, a round rate for network and disk). The curve passes through the readings and between two of
  them never goes above the higher or below the lower, so a spike looks as high as it was. Network and disk are
  mirrored, in above the axis and out below it; with nothing passing the two lines lie on the axis as one. (Pulse 1.4
  draws these two with straight lines and a flat fill.)
- **Five rows, one box**: behind each value the level of now, in a box of the same width for all five metrics, full
  only on its edge line. The highest value of the last minute is that line going on, fainter, from now up to it; when
  now is the highest there is nothing to add. Network and disk have two levels, in on the top edge and out on the
  bottom one.
- **Reading a past second**: with the mouse on a graph, a line on all five marks that second, with its values next to
  it (load and temperature, in and out) and how many seconds ago it was on the ruler.
- **Drives**: one row each, with a grey bar that turns red from 80% full.
- **The window**: no frame, dragged by its header, resized from its left and right edges; its height is always the
  content's. Dragged near an edge of the screen's work area it stops 12 units from it. Header buttons: fit, corner
  (four arrows open under it, one per corner of the screen; they stay open while the mouse is on the panel and close
  when it leaves, at a click elsewhere, at Esc or when the panel is dragged), always on top, hide. Light and dark
  theme, or the one Windows uses.
- **Tray icon** with its menu (show or hide, theme, always on top, start with Windows, exit) and the three loads in
  its tooltip, **settings** in `%APPDATA%\Pulse2\settings.txt`, a **single instance**. If the shell loses the icon
  (it restarted, was not ready at startup, or a third-party bar hooked the tray later), Pulse 2 puts it back: at once
  when the shell announces itself, otherwise at the next tooltip update, within half a minute.
- **What the PC takes from the wall**, in the header, with a tilde because it is an estimate: the CPU's own figure plus
  the 10% the motherboard loses feeding it, the graphics card's figure, 30 to 50 W for the rest, and what the power
  supply turns into heat (85% efficient under 100 W, 91% from 250 W, as an 80 Plus Gold). On the reference PC at rest
  that is about 155 W where the plain sum of 1.x said 127. Without the sensors process the CPU's part is guessed from
  its load, on a curve that rises fast and then slowly, between a floor and a ceiling that grow with the cores (lower
  ones where there is a battery): at rest it gives 40 to 60 W for the 16 cores of the reference PC, which measured 58;
  the straight line of 1.x gave 11. The tooltip says what each part is and which ones are readings. Not checked
  against a wattmeter: there is none here.
- **How long the graphs show**: the last minute, 5 minutes, 15 minutes or an hour, chosen in the settings window. A
  graph always has 60 points: on the minute a point is a second, on the other scales it is the highest value of 5, 15
  or 60 seconds, so a spike stays as high as it was and loses only its exact second. The seconds of the last hour are
  kept (130 KB), so changing scale shows at once all the past there is. The ruler and the grid follow: seconds on the
  minute, minutes elsewhere, with the ticks on round numbers; the reading of a past moment says how long ago it was.
- **What the panel shows** is chosen in the settings window, with two boxes of ticks: the sections (graphics card,
  network, disk activity, drives, top programs) and the drives that are there now, one by one. What is unticked takes
  no room: the panel gets shorter and what follows moves up. CPU and memory are always there. The time ruler lives
  under the disk graph; without that graph it has a strip of its own under the last one. Saved as `hide` and
  `hide_drives`, a bit per section and per drive letter, so a hidden USB stick stays hidden when it comes back.
- **Settings window**, from the tray menu (it was *Appearance* until the graphs' scale joined it): the accent (Reticle's green, amber, cyan and lime, or the colour Windows
  uses), the theme, transparency and density. Every choice applies at once and is saved. Transparency here is the whole
  panel letting what is behind it show through, a little or more; it is not the blurred backdrop of Pulse 1.x, which
  needs another way of drawing that cost memory in the prototype for a difference that could not be seen. Density adds
  air between the metrics and height to the rows of the lists; the text keeps its size.
- **A changed display driver** (an update, also from Windows Update, a reset after a hang, a card removed): the NVIDIA
  library stays tied to the driver it was opened with, and calling it afterwards can take the process down. Windows
  tells Pulse 2 that a display adapter went or came: from that moment the library is not called, and five seconds after
  the last notice Pulse 2 starts again by itself, as Pulse 1.x does. A crashing call is caught anyway (`__try`) and
  turns the GPU readings off instead of taking the process down.
- **A NAS, if there is one**: a box of its own between the drives and the programs, framed and titled like *Top CPU*.
  In it a dot in the colour of its state, the state in words, what is going on (how much space is left, when the
  settings name its folders; how long the wait has lasted; why it did not turn off) and a button, *TURN ON* or *TURN
  OFF*, which is not there while Pulse 2 waits; the same command is in the tray menu. Nothing of it exists until the
  settings have a `nas_host` line: no box, no menu entry, no connection ever opened. See [The NAS](#the-nas).
- **Drawing only when someone can see it**: hidden in the tray, with the session locked or the display off, Pulse 2
  keeps reading, so the last minute is there when it comes back, but draws nothing.
- **Tooltips** for the cores, the memory, the GPU, the power estimate, the header buttons and each program row, and the
  **menu of a program** (open file location, properties, end, search online). *End* closes every process of the
  program, after a confirmation that says how many.
- **Tooltips and menus drawn by Pulse 2**, with the panel's fonts, colours and border instead of the system's. A
  tooltip appears after half a second on its zone, follows the readings while it is open and lets the mouse through;
  a menu takes the arrow keys, Enter and Esc and closes at a click elsewhere. What Windows did by itself is lost:
  screen readers do not read them.

## The sensors process

What needs administrator rights is not in the panel: `sensors/` is a second, small program (`Pulse2.Sensors.exe`, .NET,
no window), the only one meant to run elevated. It reads the CPU's registers with LibreHardwareMonitor and the PawnIO
driver (temperature, package power, the clock of the fastest core) and samples the cores with the kernel, with the same
`CoreSampler.cs` as Pulse 1.x, compiled from `ResourceMonitor/`, to know which program runs on which core.

The two talk through a block of shared memory, `Local\Pulse2.Shared`, that the panel creates (`src/shared.h`): the
panel writes which programs of *Top CPU* it wants in colour (those above half a core, up to three, with their process
IDs), the sensors process answers with the three CPU values and, for every logical core, the share of each program.
Each side writes only its own half, with a counter that is odd while a write is in progress. Without the sensors
process, or with one that is not elevated, the panel works as before: the temperature reads `n/a` and the core bars
have one colour; the tooltip says what is missing. When the panel is closed or silent for five seconds the sensors
process reads nothing and keeps no kernel session open.

Checked on the reference PC on 27/11/2026, next to the installed Pulse:

- without rights: with `--fake` (made-up values, to test the link) and with the real process not elevated, where
  everything stays `n/a` with no errors;
- **as administrator**, with the panel not elevated: CPU temperature (60°C, with its line in the graph), package power
  (112 W) and the fastest core's clock (5.33 GHz) reached the panel, and the core bars took the colours of three
  programs above half a core, one of three processes and one of two, each process tied to its own core: three, two
  and one coloured bars, counted on the capture. The kernel session opened with them and closed by itself twelve
  seconds after they stopped, the system's profiling interval went back to 1 ms, and the installed Pulse kept its own
  session. The sensors process had 10 MB of private memory and used 0.23 s of CPU in 45 s.

## The NAS

For a NAS that is not on all day. It is configured in a window of its own, *SET UP A NAS...* at the bottom of the
settings window, or by hand: either way it is a few lines in `%APPDATA%\Pulse2\settings.txt`, read when Pulse 2
starts. The window has a field per line, marks in red the values that are not in the right form and saves nothing
until they are; saving writes the lines and restarts the panel, which takes under a second. With no address the NAS
goes away. When Pulse 2 saves its own settings it copies these lines back from the file as they are. The address, the
MAC and the command live only in that file.

The window is the only one of Pulse 2 with text to type: its fields are Windows' own edit controls, in Windows' font
and the panel's colours. Checked on a test panel with a settings file of its own, filled with messages and without
taking the keyboard: wrong values (a port of 99999, a MAC of five characters) turned red and left the file as it was;
right ones were saved, the panel restarted and showed the box.

| Line | |
|---|---|
| `nas_host=<address or name>` | who to ask whether it is on. The only line that is needed |
| `nas_name=NAS` | the name written in the panel |
| `nas_port=445` | the port to ask (445, the shared folders, when the line is missing) |
| `nas_mac=AA:BB:CC:DD:EE:FF` | to turn it on. Without it the button does nothing when the NAS is off |
| `nas_broadcast=<address>` | where the wake packet goes (255.255.255.255 when the line is missing) |
| `nas_ssh=<host in ~/.ssh/config>` and `nas_off=<command>` | to turn it off. Without them the button does nothing when the NAS is on |
| `nas_path=S:\` or `nas_path=\\name\folder` | its folders whose space the box shows, up to four separated by `;` and added up (name one per volume). Without it the box says only that the NAS is reachable |

- **On or off**: a connection to the port, which must succeed within half a second, every ten seconds; every two while
  Pulse 2 waits for it to turn on or off.
- **How full**: the space of the folders of `nas_path`, read right after the port has answered, every thirty seconds
  and never while waiting for it to turn off: asked of a NAS that is off, Windows would wait a long time. If one of the
  folders cannot be read the box says only that the NAS is reachable: never a sum of only some of them. A network
  drive that Windows did not reconnect at logon, because the NAS was off, stays unavailable until somebody opens it:
  for a drive letter that cannot be read Pulse 2 asks Windows which network folder it points to, and reads that.
- **Turning it on** sends the Wake-on-LAN packet three times, from the network adapter that reaches the NAS, and again
  every ten seconds while it waits for the port to answer, up to three minutes. One packet alone is lost on a NAS that
  is still shutting down: its port goes silent long before it is really off, and until then it does not listen. The
  NAS must have Wake-on-LAN on, in its BIOS and in its network settings: Pulse 2 cannot tell from here.
- **Turning it off** asks first, then runs Windows' own `ssh.exe` (from `System32\OpenSSH`, not from the `PATH`) with
  the command of `nas_off` as one argument, with no window and in batch mode: it never asks for a password, so the key
  and the right to shut down must already be in place on the NAS. The shutdown has worked when the NAS stops answering,
  whatever ssh returns.
- **When it does not turn off**: if the command fails on the NAS itself (a missing permission, a command that is not
  there), the box says so as soon as ssh returns, with the last line ssh wrote next to it, for example
  `sudo: a password is required` (in full in the button's tooltip). If ssh did not get there, or the command returned
  no error, the box waits a minute and then says the NAS still answers, with ssh's line if there was one.

Checked on the reference PC on 28/11/2026 against a stand-in on the PC itself, a port that opens and closes and a
receiver for the wake packet: the row follows the port, the three packets arrive as they should (102 bytes, six `FF`
and the MAC sixteen times), a second click while waiting sends nothing, the lines of the settings survive a save.
Turning off was checked the same day with the stand-in port and harmless commands sent over ssh to a real NAS, which
the row shows as online: a command refused there (`sudo: a password is required`) shows as not turned off a second
after the click, with that line in the tooltip; a host ssh cannot find shows after the minute, with ssh's own line; a
command that succeeds, with the port closing four seconds later, ends as off. The space was checked with two local
drives standing in for the folders (the row said 374 GB free of 1.4 TB, their sum according to Windows) and then with
two network drives of a real NAS.
The repeated packet was counted on the stand-in: nine in 25 seconds, none once the port answers.
Until 29/11/2026 the NAS was a row among the drives, and "the row" above is that one; the box took its place that day,
and the wake test was run again on it (the click on the button, the wait with its seconds, the space once it answers).
On 29/11/2026 a real NAS was turned off from the row: its port went silent within 18 seconds of the command. It did
not come back on: the packet, sent again for two minutes once it was off, got no answer, so Wake-on-LAN was not on
there.
**Not checked yet: a real NAS coming back on, and a folder that stops answering while it is read.**

## What is missing

Of what Pulse 1.x had:

- The SSD temperature, and the power of graphics cards other than NVIDIA.
- Of its *Appearance* window: an accent typed as a colour code, and the blurred backdrop.
- Vertical scrolling: the window is as high as its content, so on a short screen the bottom is cut.
- The task that restarted Pulse after an error.

## Installed, and coming from Pulse 1.x

- **The installer** ([docs/INSTALLER.md](../docs/INSTALLER.md)) installed Pulse 2 on the reference PC on 29/11/2026,
  after Pulse 1.3.3 had been uninstalled, and then updated it with a newer build: both times the panel came up, asked
  for the sensors task three seconds later and had CPU temperature and power at once. **The update in place of a
  Pulse 1.x has not been run**: what the installer does for it is written there, with what has been checked.
- **The sensors process is started by a Scheduled Task**, `Pulse2 Sensors`, registered by the installer: at logon, elevated.
  When nobody answers on the sensors' side for three seconds the panel asks Windows to run that task (`schtasks /Run`,
  which needs no rights for a task of the user's own): once after its start, then only if the sensors had come back and
  gone again, three times at most. Where the task does not exist nothing happens. Test copies (`--nosave`, `--settings`)
  never ask.
- **The first start takes Pulse 1.x's settings**, when there is no settings file yet: position, width, visible and always
  on top from `%APPDATA%\Pulse\settings.json`; theme, accent and density from `%LOCALAPPDATA%\Pulse\reticle-theme.json`.
  Not the transparency, which there was the blurred backdrop. The two files are only read. Checked with made-up folders
  in place of the two (both files, one, none).
- **The exe says what it is**: product and description `Pulse`, the version from `src/version.h`, which the release
  workflow rewrites from the tag.

## Build and run

`build.cmd` needs Visual Studio with the 64-bit C++ compiler and writes `out\Pulse2.exe`.

| Argument | |
|---|---|
| `--pos <x> <y>`, `--width <n>` | position and width, instead of the saved ones |
| `--theme dark\|light` | theme, instead of the saved one |
| `--nosave` | a test copy: reads and writes no settings, no single instance |
| `--noactivate`, `--seconds <n>` | don't take the focus; close after n seconds |
| `--shot <file.bmp>` | read for a second, render one frame off screen, save it and exit; `--demo-ui` adds a hovered row and the open corner arrows, `--demo-data` uses the made-up data of `--bench`, `--ago <n>` adds the reading of n seconds ago, `--dpi <n>` another scale (144 is 150%) |
| `--bench <n>` | draw n frames in a row with the same made-up data and log the CPU each one cost |
| `--accent <0..4>`, `--opacity <0..2>`, `--density <0..1>`, `--scale <0..3>`, `--hide <mask>` | the choices of the settings window, instead of the saved ones (`--hide`: 1 graphics card, 2 network, 4 disk activity, 8 drives, 16 top programs, added up) |
| `--demo-settings` | with `--shot`: the settings window instead of the panel, so it can be looked at without opening it |
| `--after <pid>` | wait for that Pulse 2 to exit before starting: added by Pulse 2 when it restarts itself |
| `--settings <file>` | another settings file instead of `%APPDATA%\Pulse2\settings.txt`: a test copy with its own settings, without the single instance |
| `--demo-nas <1..6>` | with `--shot`: the NAS row in that state (off, on, turning on, turning off, did not turn on, did not turn off) |
| `--test-hover` | for tests that send mouse messages to the window: what a move lights stays lit although the real mouse is elsewhere |
| `--dump <file.txt>` | read for a second and write the readings, the regions and their tooltips as text |

The sensors process builds with `dotnet build sensors` and takes `--fake` (made-up values instead of sensors and
sampling) and `--seconds <n>`; its log is `%TEMP%\pulse2-sensors.log`.

`PULSE_NO_PUBLIC_IP=1` keeps Pulse 2 from asking for the public address, `PULSE_NO_NVML=1` from loading the NVIDIA
library (the card is then read from Windows), `PULSE_GPU=<n>` makes that reading take the n-th real card instead of
the one with the most memory. The log is `%TEMP%\pulse2.log`.

## First figures

Looks, not measurements: single runs on the reference PC next to the installed Pulse, on 27 and 28/11/2026, with the PC
in use.

- First frame after about 50 ms.
- **CPU**: hidden in the tray 0.12% of one core, which is the readings alone; visible 0.27%. Before the drawing was
  reworked it was about 1.2% visible: one frame cost 6.1 ms of CPU and now costs 1.4 (`--bench`). Pulse 1.4.0
  measured 1.65% visible.
- **Private memory**: 42 MB just started (19.5 MB with `PULSE_NO_NVML=1`, so about 21 MB arrive with the NVIDIA
  library), then it grows slowly. A panel left alone had 55 to 58 MB after five and a half hours, flat over the 24
  minutes it was watched. One in real use, read every minute, went from 51 MB at half an hour to 57 MB at four hours
  and a quarter, with a peak of 61, and over its last two hours was still gaining about 1 MB an hour: that it stops
  has not been shown yet. Pulse 1.4.0 measured 132 MB.
  - Looked for a leak in what the mouse does, with a test panel that is sent the mouse's messages: 3,000 tooltips shown
    one after the other add about 6 MB, most of it in the first 600; 11,000 readings of a past second, ten a second,
    add 7 MB and nothing in the last seven minutes of twenty. Handles and GDI objects do not move. In real use the
    handles rose once, by about 40, when the first confirmation dialog opened, and stayed there for two hours.
  - What the memory is has not been found. Asking Direct2D to let go of what it keeps (`ID2D1Device::ClearResources`,
    every 30 frames, in a trial build) changes nothing.
- The sensors process, elevated: 10 MB and 0.23 s of CPU in 45 s.
