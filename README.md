<h1 align="center">Quietick</h1>

<p align="center">
  <b>CPU, GPU, memory, network and ACPI thermal zone, in your taskbar.</b><br>
  A 329 KB native widget. No installer, no runtime, no telemetry.
</p>

<p align="center">
  <a href="../../actions/workflows/build.yml"><img src="https://github.com/BDhackers009/quietick/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="../../releases/latest"><img src="https://img.shields.io/github/v/release/BDhackers009/quietick" alt="Release"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2011-0078D4" alt="Platform">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C" alt="C++20">
  <img src="https://img.shields.io/badge/license-MIT-blue" alt="License">
</p>

<p align="center">
  <a href="../../releases/latest">Download</a> ·
  <a href="#features">Features</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#benchmarks">Benchmarks</a> ·
  <a href="#build">Build</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

<p align="center">
  <a href="docs/quietick_ui.png"><img src="docs/quietick_ui.png" alt="Quietick widget, right-click menu and settings" width="100%"></a>
</p>

## What is this?

Quietick (quiet + tick) is a native Windows 11 taskbar widget for CPU, GPU, memory, network and the ACPI thermal zone. It is one C++20 executable built on Win32 and Direct2D, with no installer, runtime, admin rights, kernel drivers or telemetry.

Built with AI assistance, then reviewed, tested and benchmarked by hand.

## Features

- CPU, GPU, RAM and a validated ACPI thermal zone, with fixed columns. The thermal zone is off by default; an unavailable, out-of-range or implausible reading shows a stable dash instead of a number.
- Network up and down from the interface Windows actually routes through.
- Per-metric warning and critical colours, held briefly before they fire.
- Multi-GPU support: automatic or pinned to one adapter.
- Taskbar-native placement: keeps clear of Start, Search and the task buttons when a free gap fits, and snaps around them when dragged. Drag, lock and borderless modes; follows light/dark, DPI, compact 30 px bars, right-to-left taskbars, Explorer restarts and virtual desktops.
- Readable on any accent, with contrast-checked check marks and switches.
- Keyboard settings with Tab, arrows, Space and Esc.

## Screenshots

| Menu | Settings |
| --- | --- |
| <img src="docs/menu.png" width="232" alt="Right-click menu"> | <img src="docs/settings.png" width="425" alt="Settings"> |

## Benchmarks

Measured on a laptop with Windows 11 26H2 at 1920×1200 and 125% scaling, one minute after launch with all metrics enabled.

| | Quietick | TrafficMonitor Lite 1.86 |
| --- | --- | --- |
| Download | **329 KB, one exe** | 1.92 MB exe |
| Private memory | **about 10 MB** | 12.0 MB |
| CPU at 1 s | **about 0.4% of one core** | 0.63% |
| Temperature | **ACPI thermal zone** | none |

Private memory is the private working set. CPU is the process's total processor time over a 60 s run at the default 1 s sample interval.

## Install

Download `Quietick.exe` from the [latest release](../../releases/latest) and run it. There is no installer.

It adds itself to the current user's Run key. Turn **Start with Windows** off in Settings to remove it. Settings live in `%APPDATA%\Quietick\settings.ini`.

Upgrading from Taskbar Pulse: the first launch copies existing settings to `%APPDATA%\Quietick\settings.ini` and moves the Start with Windows entry to Quietick. The old `%APPDATA%\TaskbarPulse` folder is left untouched as a backup.

Windows may warn that the publisher is unknown because the exe is unsigned. The release notes list the SHA-256. Choose **More info > Run anyway**, or run `Unblock-File .\Quietick.exe` first.

## Usage

Right-click the widget for the menu. Drag it along the taskbar (unlock in Settings first), lock it, or make it borderless. Placement picks the nearest free taskbar gap wide enough for the widget instead of covering buttons; dragging snaps around buttons. On a bar with no gap wide enough it falls back to its preferred spot.

Settings apply live. Tab moves between controls, arrows change a value, Space or Enter activates one, and Esc closes.

The ACPI thermal zone is opt-in. It reads firmware thermal zones rather than a CPU core sensor; a dash means the reading is missing, out of range, or looked like a fixed placeholder during real CPU load.

## Compatibility

Windows 11 22H2 to 26H2 on x64. Windows 10 1809 and later should work but is untested; the Windows 10 weather-button handling has not been run on a Windows 10 machine. No ARM64 build.

GPU usage comes from the WDDM counters. Some VMs and RDP sessions do not expose them and show a dash.

## Known limitations

- Only the primary taskbar is supported; vertical taskbars are not.
- The widget is a topmost overlay drawn above the taskbar, not a taskbar band built into Windows. Placement keeps it clear of Start, Search and the task buttons when a free gap fits; on a full taskbar with no gap wide enough for the widget it can overlap a button. Opening or closing apps animates the centered button group, so a brief overlap can happen during that animation.
- While Start or Search is open, Windows puts the taskbar above every window, so the widget is covered.
- The temperature is the warmest trusted ACPI thermal zone, not a core sensor. Values outside 0.5–125 °C, and a zone that stays completely flat through a sustained CPU load, are shown as a dash rather than a number. Accuracy and update rate vary by OEM. Verified on an Acer Predator PHN16-72, which exposed one zone (`\_TZ.TZ00`); an offset against HWiNFO or Core Temp was not measured.
- The network column follows the default-route interface only; a second NIC or a host-only VM network is not added in.

## Build

Visual Studio with the C++ toolset and the Windows 11 SDK.

```powershell
.\build.ps1
```

The output is `Quietick.exe`, statically linked. The script also runs the contrast, thermal, and anchor regression tests. Every push builds in GitHub Actions, and a `v*` tag publishes a release with the exe and SHA-256.

## License

MIT. Use it, fork it, ship it, keep the copyright notice. See [LICENSE](LICENSE).
