# Installer

Pulse's installer from 2.0: an [Inno Setup 6](https://jrsoftware.org/isinfo.php) script, `installer/pulse.iss`, with one
PowerShell script for everything that needs administrator rights, `installer/admin.ps1`. It has the same identity (AppId) as
the installer of Pulse 1.x, so it updates a 1.x in place.

## User experience

1. Double-click `Setup-Pulse-vX.Y.Z.exe`
2. The install mode (*for me only*, the default, or *for all users*: see below), in English only
3. Accept the license (MIT)
4. Choose options:
   - ☐ **Start with Windows**
   - ☐ **CPU temperature, power and program colours in the core bars** (the sensors helper: see below)
     - ☑ **Install the PawnIO driver** (ticked with its parent, offered only when PawnIO is missing)
   - ☐ Create desktop shortcut
5. Click Install. With the PawnIO option its setup is downloaded first. Then, only if there is something for an
   administrator to do, **one** request for administrator rights; then the files are copied
6. Optionally launches Pulse at the end, as the user who installs

Uninstall via Settings → Apps closes the panel, stops the helper, removes its task (one request for administrator rights,
only if the task or the helper is there), the program, the shortcuts and the autostart value. Settings (`%APPDATA%\Pulse2`)
stay, so a reinstall finds them, and so does PawnIO, which other programs use too.

## Updating Pulse 1.x

Pulse 1.x was one .NET program, `Pulse.exe`, that could start elevated through a Scheduled Task (`Pulse`) and be restarted
after an error by a second one (`Pulse restart`). From 2.0 the panel is `Pulse2.exe`, never elevated, and the rights are
only the helper's. Setup therefore:

- stops the running Pulse 1.x and removes `Pulse.exe` and the libraries next to it;
- removes the two tasks of 1.x, if their action is the `Pulse.exe` of the folder being updated. They were registered
  elevated, so this needs the request for administrator rights. **If it is refused, Setup stops with nothing changed**: a
  task left behind would go on starting a program that is no longer there;
- removes the autostart value `Pulse`, which pointed at the old exe;
- on the options page, shown for the first time, ticks *Start with Windows* and the sensors option when 1.x had *Start
  with administrator privileges*: together they give back what that option gave. Not in a silent install, nor over options
  given on the command line.

The panel then takes position, width, theme, accent and density from the files of 1.x the first time it starts (see
[pulse2/README.md](../pulse2/README.md)). Those files are only read.

## Per-user vs system-wide

Default: **per-user install**, with no request for administrator rights unless the sensors option is ticked or a Pulse 1.x
with tasks is being updated.

- Files go to `%LocalAppData%\Programs\Pulse\`
- Shortcuts in the user's Start Menu
- Uninstall entry under `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall`; autostart, if chosen, as the `Pulse2`
  value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, the same value the tray menu's *Start with Windows* sets

The installer also offers *Install for all users* (`PrivilegesRequiredOverridesAllowed=dialog`): Setup itself then runs
elevated, so the administrator part asks for nothing more, and the Start Menu shortcuts go to the All Users profile; the
default folder stays `{userpf}\Pulse`, the `%LocalAppData%\Programs\Pulse` of the account that elevates. An update keeps the
mode of the install it finds.

## The sensors helper and its task

What needs administrator rights (the CPU's registers, the kernel's sampling of the cores) is in `sensors\Pulse2.Sensors.exe`,
a .NET program without a window. The option registers the Scheduled Task **`Pulse2 Sensors`** from
`installer/task-sensors.xml`: at the logon of the user who installs, with the highest available rights, no time limit, also
on battery. So the helper starts elevated with no UAC prompt at each logon, the way HWiNFO64 or MSI Afterburner start.

- The panel is started by the autostart value, not by the task, and never elevated.
- When the panel finds nobody on the other side it asks Windows to run the task (`schtasks /Run`, which needs no rights for
  a task of the user's own): three seconds after its start, then only if the helper had come back and gone again. So the
  order in which the two start at logon does not matter, and a helper that died comes back.
- The helper is a single instance: a second start does nothing.
- The task's name is written in three places that go together: `installer/admin.ps1`, `pulse2/src/sensors.cpp` and this
  page.

One thing to know: the helper's exe is in a folder its user can write to, and the task runs it elevated. A program already
running as that user could replace it and be elevated at the next logon. Pulse 1.x's task had the same property; UAC is not
a security boundary, but it is one layer less for anyone who relies on it.

### The administrator part: `admin.ps1`

Setup runs it before copying the files (`PrepareToInstall`), and the uninstaller before removing them. In one call, with one
request for administrator rights and none when there is nothing an administrator must do, it:

- stops a Pulse 1.x that runs from the folder (elevated or not) and the sensors helper that runs from the folder;
- removes the two tasks of Pulse 1.x that start the `Pulse.exe` of the folder;
- registers the sensors task (`-Register`), for the user who installs even when another account confirms the request, or
  removes it (`-Remove`, when the option is not ticked) if it starts a file of the folder. The task has one name for the
  whole PC: uninstalling one copy of Pulse must not take the task away from another;
- installs PawnIO from its downloaded setup (`-PawnIO`).

It touches only processes that run from the folder it is given, tasks of 1.x that point into that folder, and the sensors
task. It writes what happened to a log whose first line is `ok`, `refused` or `failed`: Setup stops if a Pulse 1.x is still
standing, and otherwise goes on, saying that the helper was not set up.

## PawnIO

The driver LibreHardwareMonitor reads the CPU's MSRs through. It is not bundled: its releases come with no licence to
redistribute them. Setup downloads its official setup (version, URL and SHA256 are at the top of `pulse.iss`, the hash is
the one of winget's manifest for `namazso.PawnIO`), checks it and has `admin.ps1` run it. A failed download does not stop
the installation: a message says how to install PawnIO later (`winget install namazso.PawnIO`).

## .NET runtime dependency

Only the helper needs it: the .NET 9 Runtime (`Microsoft.NETCore.App 9`; the Desktop Runtime that Pulse 1.x needed includes
it). With the sensors option ticked and no runtime found, Setup says so on the options page and offers its download page;
it never refuses to go on. The panel is a native program and needs nothing.

## What's in the installer

| In `{app}` | |
|---|---|
| `Pulse2.exe` | the panel (C++, fonts inside) |
| `sensors\` | the helper and its libraries (LibreHardwareMonitorLib and what it needs) |
| `install\admin.ps1`, `install\task-sensors.xml` | for the uninstaller, and to register the task by hand |
| `README.md`, `LICENSE`, `licenses\`, `docs\HARDWARE-SUPPORT.md` | |

About 4 MB. The portable zip has the same files: the panel runs as it is; for the helper either start
`sensors\Pulse2.Sensors.exe` as administrator, or register its task with
`install\admin.ps1 -Dir <folder> -Register -Template <folder>\install\task-sensors.xml -Exe <folder>\sensors\Pulse2.Sensors.exe`.

## Silent install

`Setup-Pulse-vX.Y.Z.exe /VERYSILENT /TASKS="startup,sensors"` and the other
[Inno Setup switches](https://jrsoftware.org/ishelp/topic_setupcmdline.htm). The options are the ones on the command line
(or of the previous install); the request for administrator rights still appears when one is needed.

## Code signing

Pulse is not code-signed. SmartScreen may show *"Windows protected your PC"*: **More info** → **Run anyway**.

## Building locally

```bat
pulse2\build.cmd
mkdir dist & copy pulse2\out\Pulse2.exe dist\
dotnet publish pulse2\sensors -c Release -r win-x64 --self-contained false -p:DebugType=none -o dist\sensors
"%LocalAppData%\Programs\Inno Setup 6\ISCC.exe" installer\pulse.iss
```

The result is `installer\Output\Setup-Pulse-v<version>.exe`. `/DDistDir=<folder>` takes the built files from elsewhere and
`/O<folder>` writes Setup elsewhere.

**Trying it next to an installed Pulse**: compile with `/DSetupTest` and install with `/DIR=<a temporary folder>`. That
build has another identity, leaves the open panels alone, does not look at what a Pulse 1.x left, and never asks for
administrator rights (ticking the sensors option then only reports that it was not set up). The real Setup, run on a PC
with Pulse installed, updates it.

## CI-built installers

`.github/workflows/release.yml`: a tag `vX.Y.Z` builds the panel with `build.cmd`, publishes the helper, writes the version
into `pulse2/src/version.h` and `pulse.iss`, compiles Setup, zips the portable build and opens a **draft** release with both.
A manual run does the same without the release, leaving the two files as artifacts.

## Checked, and not yet

- Compiled with Inno Setup 6 on the reference PC, in both identities.
- The test identity, installed silently into a temporary folder: the files above are all there. That run also showed two
  mistakes, since corrected: the options were ticked from the uninstall entry of the real Pulse 1.x, and so the sensors task
  was registered, pointing into the temporary folder.
- `admin.ps1` on an empty folder: nothing to do, no request, the tasks of a Pulse 1.x installed elsewhere left alone.
- **The real Setup, on the reference PC on 29/11/2026** (a 2.0.0-pre1 compiled by hand): run through its wizard after
  Pulse 1.3.3 had been uninstalled from Windows, with *Start with Windows* and the sensors option ticked. Looked at
  afterwards: the files above in the folder and nothing of 1.x; the task `Pulse2 Sensors` registered with the highest
  rights, at logon, pointing into the folder (it replaced the one of the test above); the autostart value pointing at
  the panel. The panel launched at the end asked Windows for the task three seconds later, the helper was running
  elevated at once, and CPU temperature and power were in the panel.
- **The release workflow, run by hand on GitHub the same day**: every step passed, and it left the installer (4 MB)
  and the portable zip (2.5 MB) as artifacts, with the version of the run in the exe; no release, as meant.
- **The update of a 2.0 by a newer one, the same day**: a 2.0.0-pre6 run by hand over the installed 2.0.0-pre1, with
  the panel open and the helper running. Looked at afterwards: the new version in Windows' list with the same options,
  the new exe in the folder, the settings file with every line it had (those of the NAS too) and the new ones, the
  task still pointing into the folder; the panel launched at the end asked for the task three seconds later and a new
  helper was running elevated.
- **Not yet run: the update in place of a Pulse 1.x with its tasks** (the first install above started from an
  uninstalled 1.x), the uninstaller of a real install, the PawnIO download (the driver was already there), and the
  workflow on a tag, with its draft release.
