# Multi-Stream Stats

A native OBS Studio plugin that adds a **Multi-Stream Statistics** dock: live statistics for **every** streaming destination at once (OBS's own stream, each **Aitum Multistream** destination, and outputs of other multistream plugins), plus OBS's rendering, encoding and system performance and your recording.

OBS's built-in Stats dock only covers the primary stream. This dock also covers the destinations added by multistream plugins. Since 1.2.0 it also shows everything the built-in Stats dock shows, including your **recording**, so one dock is enough.

<p>
  <img src="docs/v110-two-active.png" alt="Dock in a side column: OBS's own stream not streaming, two Aitum Multistream destinations streaming with their details, and OBS Performance below" width="300">
  &nbsp;
  <img src="docs/v110-docked-bottom.png" alt="Dock below the preview: summary and OBS Performance side by side, and a table with one line per output, all three streaming" width="560">
</p>

<sub>Screenshots of version 1.1.0 (since 1.2.0 the dock also shows your recording, and OBS Performance sits on the right in wide docks), from an isolated test copy of OBS Studio 33.0.1 with Aitum Multistream 1.0.9, streaming to a local loopback server (test destinations, real plugin output).</sub>

## Download

> **Release status:** the current version is 1.3.0, for **Windows x64** and **Linux x86_64** (verified on Ubuntu 26.04). macOS support is planned for a future release. Development and compatibility testing are not yet complete. No release date is currently available. [COMPATIBILITY.md](COMPATIBILITY.md) shows what has been verified on each platform.

**[Download the latest release](../../releases/latest)**. You need **OBS Studio 33** (33.x).

| Your computer | Download | Notes |
|---|---|---|
| **Windows 10/11** (64-bit) | `obs-multistream-stats-<version>-windows-x64-installer.exe` | Recommended. Works with a standard OBS installation and with portable OBS folders. |
| | `obs-multistream-stats-<version>-windows-x64-manual.zip` | Copy the files yourself ([how](INSTALL.md#windows-manual-zip)). |
| **Ubuntu 26.04** (x86_64) | `obs-multistream-stats_<version>_ubuntu-26.04_amd64.deb` | For OBS Studio 33 from the official OBS PPA ([how](INSTALL.md#linux-deb-ubuntu-2604)). |
| **Linux** (x86_64), manual | `obs-multistream-stats-<version>-linux-x86_64-manual.tar.xz` | Per-user install. Tested on Ubuntu 26.04 only; other distributions are not tested ([details](COMPATIBILITY.md#other-linux-distributions)). |
| **macOS** | – | Not available. macOS support is planned for a future release. Development and compatibility testing are not yet complete. No release date is currently available. |
| OBS from **Flatpak** | – | Not supported yet ([why](COMPATIBILITY.md#flatpak)). |

Each release lists SHA-256 checksums in `SHA256SUMS.txt`. The packages are **not code-signed** yet: Windows SmartScreen shows a warning the first time ([INSTALL.md](INSTALL.md#windows-installer) explains what to click), and the Linux packages are not GPG-signed, so compare them with `SHA256SUMS.txt`.

## Install

Close OBS Studio first.

- **Windows:** run the installer. It asks whether you use a **standard** OBS installation (installer or Steam) or a **portable** OBS folder, and finds your OBS if it can. Portable OBS installs need no administrator rights.
- **Ubuntu 26.04:** `sudo apt install ./obs-multistream-stats_<version>_ubuntu-26.04_amd64.deb` (needs OBS Studio 33 from the official OBS PPA).
- **Other Linux** (x86_64): copy the folder from the manual archive into `~/.local/share/obs-studio/plugins/` ([how](INSTALL.md#linux-manual-archive)).

Then start OBS and open **Docks → Multi-Stream Statistics**.

Manual installation, portable OBS, custom plugin folders, upgrading and uninstalling: **[INSTALL.md](INSTALL.md)**.

### Is it installed correctly?

- **Docks** menu: **Multi-Stream Statistics** is listed.
- **Tools → Plugin Manager** lists **Multi-Stream Statistics** (without a "Legacy" flag).
- **Help → Log Files → View Current Log** contains `[multistream-stats] loaded version …`.

Dock missing? See [Troubleshooting](INSTALL.md#troubleshooting).

## Features

### Which outputs are listed
- **OBS's own stream** is always listed, streaming or not ("Not streaming").
- **Every other output** (each Aitum Multistream destination, other plugins' outputs) is listed only while it is active: connecting, streaming, reconnecting or stopping. It appears when it starts and disappears when it stops or fails, independently of the others.
- When an output **fails on its own** (connection lost and reconnecting gave up, or it could not connect), it leaves the list, and the summary shows a **Last failure** line with the destination, the reason and how long ago (full error in the tooltip). The line disappears when the output starts again, or with **Clear Last Failure** (right-click menu).
- No platform names are built in; any Aitum destination works.

### Layout adapts to the dock
- **Two parts (1.2.0):** your streams (summary and outputs) on the **left**, and OBS's own statistics (OBS Performance and Recording) on the **right**, separated by a line.
- **Wide docks** (e.g. below the preview): the two parts sit side by side. The outputs are a **table** with Status, Bitrate, Dropped (network), Data sent and, when there is room, Duration; click a line for its details. With enough width, OBS Performance uses two columns, exactly like the native Stats dock.
- **Drag the line between the parts (1.3.0)** to give either side more room. The position is remembered (as a proportion, so it follows when you resize the dock). Double-click the line, or right-click → **Reset Divider Position**, to go back to the automatic layout. Values are never cut off: the right part keeps at least one full column, and a narrow left part shows its outputs as sections instead of the table.
- **Tall or narrow docks** (e.g. a side column): the parts are stacked: streams on top, then OBS Performance and Recording.
- The layout follows the dock as you resize it. Narrow docks (down to 260 px) never cut off measured values; captions shorten first, and the full text is in the tooltip.

### Per destination
Status (with stop reason and OBS's last error), duration, current and average **bitrate** (same formula as OBS's Stats dock), **network-dropped frames**, congestion, resolution and frame rate, encoders and their target bitrates, encoder lag (for encoders with their own video pipeline), data sent, connection time and reconnect count, ingest server host and protocol (the stream key is never read), stream delay.

### Summary
Overall health, streaming/connecting/reconnecting/failed counts, **Σ total bitrate**, total network-dropped frames.

### OBS Performance (always visible, also when you are not streaming)
CPU usage, free disk space (yellow below 5 GB, red below 1 GB), **disk full in (approx.)** while recording, memory usage, FPS, average render time, frames missed due to rendering lag and frames skipped due to encoding lag (counted over the same period as OBS's native Stats dock), in the native dock's order.

### Recording (1.2.0)
OBS's own recording: status (Recording, **Paused**, Starting, Stopping, Not recording), data written, current and average bitrate, and the **recorded duration without paused time**. After you stop, the last recording's values stay (greyed out) until the next one starts.

### Accuracy
- No value is ever invented. Anything that cannot be measured shows **N/A**, and its tooltip says why. A genuine 0 is shown as 0.
- Rendering lag, encoding lag and network drops are kept separate; OBS-wide values are never attributed to individual destinations.
- Each output is counted exactly once.

### Native look, lightweight
Uses OBS's own theme classes, so the dock follows any OBS theme; scales with DPI and font size. A statistics tick takes about 30 µs and a dock refresh well under a millisecond on a typical PC.

## How it works

- Aitum Multistream creates a standard libobs output when a destination starts. The dock discovers outputs through the public `obs_enum_outputs` API and reads statistics with the same public `obs_output_*` APIs as OBS's own Stats dock.
- Aitum's documented obs-websocket vendor request `get_outputs` (read-only) tells the dock which destinations are configured, so each keeps its identity and order across restarts. It is optional: without obs-websocket, Aitum destinations are still shown while they are active.
- No memory scanning, no hooks, no private structures.

Details: [ARCHITECTURE.md](ARCHITECTURE.md).

## Known limitations

1. **Very fast starts:** libobs has no "output created" signal, so outputs are found by a 250 ms scan. If a connection succeeds before that scan, the start time is measured from detection (the tooltip says so). Outputs already live when OBS or the plugin started show their duration and average bitrate as N/A.
2. **Outputs shorter than 250 ms** (for example an instant connection failure) are not seen. Aitum's own dock still reports such errors.
3. **N/A by design:** SRT/RIST outputs report only bytes, and WHIP reports bytes and connect time; OBS itself reports no dropped frames or congestion for them.
4. **Multiple RTMP Outputs** (not tested live) names every output `multi-output`; rows are labelled by ingest host.
5. **Aitum Vertical** outputs are listed as generic outputs.
6. **Per-output encoder lag** is shown only for encoders with a dedicated video pipeline; outputs on the main pipeline share the OBS Performance value.
7. The dock's **Reset** and OBS's native "Reset stats" hotkey are independent (OBS offers no public event for the hotkey).
8. **English only** for now; other OBS languages fall back to English.
9. **OBS Studio 33.x.** Each build targets one OBS major version (the Linux build is made for the OBS 33 package from the official OBS PPA). See [COMPATIBILITY.md](COMPATIBILITY.md).
10. **Recording (1.2.0)** covers OBS's own recording only, like the native Stats dock (not the replay buffer or other plugins' recordings). A recording already running when the plugin started shows its duration as N/A. OBS only lets you pause a recording that does not use the stream's encoder.

## Reporting bugs

Please [open an issue](../../issues/new/choose) with your plugin and OBS versions, operating system, how you installed both, and your OBS log (**Help → Log Files → Upload Current Log File**). A screenshot of the dock helps; hovering an **N/A** value shows the reason.

## Building from source

See [BUILDING.md](BUILDING.md).

## License

GPL-2.0-or-later (see [LICENSE](LICENSE)). The plugin links libobs (GPL-2.0-or-later) and Qt 6 (LGPL-3.0, not redistributed) and includes `obs-websocket-api.h` (GPL-2.0-or-later). Details: [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

This is an independent project. It is not affiliated with or endorsed by the OBS Project or Aitum. "OBS" and "OBS Studio" are names of the OBS Project.

This plugin was developed with AI assistance: most of its code and documentation were written with Claude Code, Anthropic's AI coding assistant. What was tested, and how, is listed in [COMPATIBILITY.md](COMPATIBILITY.md).
