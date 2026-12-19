# Changelog

## 1.3.0

The second public release. Includes the changes of 1.2.0 below, which was not published.

### Adjustable divider
- **Drag the vertical line** between your streams (left) and OBS Performance/Recording (right) to resize both sides. The line's whole gap is the grab area, with a resize cursor.
- The position is remembered across OBS restarts, as a proportion of the dock's width, so it follows when you resize the dock. Tall or narrow docks still stack; the position applies again when the dock is wide.
- **Double-click the line** or right-click → **Reset Divider Position** to return to the automatic layout.
- Values are never cut off: the right side keeps at least one full column (two columns, like the native grid, once there is room for them); a narrow left side shows its outputs as sections instead of the table.

### Tests
- Unit tests for the dragged position (clamping on both sides, two columns, scroll-bar hysteresis).
- New isolated scenarios `divider-drag` (real mouse events at a 1050 × 300 dock: drag, clamp, resize, tall, reset) and `divider-persist` (position restored after a restart).

## 1.2.0 – not publicly released

One dock instead of two: everything OBS's native Stats dock shows, next to the multistream statistics.

### Two parts, separated by a line
- **Left:** your streams (summary and outputs), as before.
- **Right:** OBS Performance and Recording, always visible, also while you are not streaming or recording.
- **Wide docks:** the parts sit side by side with a vertical line, when the output table still fits next to OBS Performance; with enough width OBS Performance uses two columns like the native grid. **Tall or narrow docks:** stacked, with a horizontal line.
- OBS Performance can no longer be collapsed (it was easy to miss when collapsed). Expand/Collapse All affect the outputs only. Replaces 1.1.0's "summary and OBS Performance side by side" arrangement.

### New values
- **Recording:** OBS's own recording with status (Recording, Paused, Starting, Stopping, Not recording), data written, current and average bitrate (same formula as the native dock) and the recorded duration without paused time. The last recording's values stay, greyed out, until the next one starts. A failed start keeps them too.
- **Disk full in (approx.):** while recording, free space divided by the bitrate averaged over the last 30 s of recording (paused time not counted), updated every second. "Calculating…" for the first 30 s, N/A when not recording.
- **Disk space available:** yellow below 5 GB, red below 1 GB (like the native dock); shown in TiB above 1 TiB.
- OBS Performance in the native dock's order: CPU, disk space, disk full in, memory | FPS, render time, rendering lag, encoding lag.

### Tests
- Unit tests for the recording tracker (events and polling, pause, stop, missed events, counter resets, unknown start), the disk estimate and the pane layout decision.
- New isolated scenario `recording` (records about 40 s in the test copy, inside the workspace). The test copy's profile now records with its own encoder, because OBS only allows pausing a recording that does not share the stream's encoder.

## 1.1.0 – first public release

Plugin build of 2026-11-09 for OBS Studio 33. The first version published on GitHub.

### Packages
- **Windows x64:** installer (standard OBS installations and portable OBS folders, upgrade and uninstall that keep your settings) and a manual ZIP. The Windows packages contain exactly the DLL that passed the isolated regression and installer tests before release.
- **Linux x86_64:** a `.deb` for Ubuntu 26.04 (system-wide, for OBS Studio 33 from the official OBS PPA) and a manual `.tar.xz` (per-user install). Built and tested on Ubuntu 26.04 by the project's automated builds: unit tests, package installation and removal, and plugin loading in OBS Studio 33. Other distributions are not tested.
- **macOS:** not included. macOS support is planned for a future release. Development and compatibility testing are not yet complete. No release date is currently available.
- The plugin's source code is the same for every platform. See [COMPATIBILITY.md](COMPATIBILITY.md) for what has been verified on each platform.

### Only active outputs are listed (OBS's own stream always)
- OBS's own stream is always listed, in every state.
- Every other output (Aitum Multistream destinations, other plugins' outputs) is listed while it runs (Connecting, Streaming, Reconnecting, Stopping) and disappears as soon as it stops, disconnects or fails. Destinations that are configured in Aitum but not started are not listed.
- **Last failure** summary line: the most recent output that ended Disconnected or Error, with the reason and how long ago (full OBS error text in the tooltip). It is information only, not counted as an output. It disappears when that output starts again or via **Clear Last Failure** in the right-click menu.
- A failure of OBS's own stream stays in its always-listed row.
- Wording: "Live" → "Streaming"; the Outputs line no longer shows "(N total)".

### Responsive, native-style layout
- **Tall docks** keep the stacked layout.
- **Wide docks** (wider than tall): summary and OBS Performance side by side; outputs as a table with Status, Bitrate, Dropped (network), Data sent and, when it fits, Duration. Columns line up across outputs and never jump while values change. Click a line for its remaining details.
- Label/value lists flow into several columns wherever they fit.
- Collapse state is remembered separately for both layouts.
- Fixed during testing: the status line was wider than a 260 px dock; it now has a compact form ("2 live · 1 failed").

## 1.0.1 – not publicly released

### Narrow docks: values are never cut off
- The dock first opens 360 px wide (only when OBS has no saved layout for it).
- Measured values are never shortened with "…". When a value does not fit, it switches to a compact form that keeps the key number (`720 / 25142 (2.9%)` → `720 (2.9%)`; the full text is in the tooltip). Labels shorten first.
- Output headers drop the provider word first, then shorten the destination name; the header's bitrate/state is never cut off.
- The horizontal scroll bar appears only below the content's real minimum width (not reached at 260 px).

### Rendering/encoding lag counted like OBS's native Stats dock
- Counting starts when OBS finishes loading and restarts when the video settings are applied, exactly like the native dock (1.0.0 also counted frames lost while OBS was loading).
- Counters going backwards after a video reset re-baseline instead of underflowing.
- Tooltips state which counting period applies. 0 counted frames shows N/A, not 0.0%.

## 1.0.0 – not publicly released

First version.
