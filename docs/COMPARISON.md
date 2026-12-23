# `gsr-qt` Detailed Feature & Capability Comparison

This document provides a parameter-by-parameter and feature-by-feature comparison of **`gsr-qt`** against the core [`gpu-screen-recorder`](https://git.dec05eba.com/gpu-screen-recorder/about/) CLI engine, the deprecated official [`gpu-screen-recorder-gtk`](https://git.dec05eba.com/gpu-screen-recorder-gtk/about/) frontend, and the official [`gpu-screen-recorder-ui`](https://git.dec05eba.com/gpu-screen-recorder-ui/about/)(`gsr-ui`) fullscreen overlay.

## Legend

| Icon | Meaning |
| :---: | :--- |
| ✅ Full | Full native support directly exposed in the interface / tool |
| ⚠️ Partial | Partial, limited subset, or indirect support (e.g., config-only) |
| 🛠️ Extra CLI | No dedicated UI control, but can be passed via *Extra CLI Arguments* |
| ❌ No | Not supported |

---

## 1. Compared Versions & Architectural Overview

| Component | Version | Status | Technology / Interface Style | Primary Use Case |
| :--- | :---: | :--- | :--- | :--- |
| **`gpu-screen-recorder` (Core CLI)** | **`v6.2.3`** | Active (Core engine) | C (GNU11), FFmpeg, EGL / VAAPI / NVENC / Vulkan, KMS / Wayland / X11 / V4L2 | Command-line engine powering all frontends |
| **`gpu-screen-recorder-gtk`** | **`v5.8.1`** | Deprecated / Being removed | C++ / GTK3, `ayatana-appindicator3`, X11 + XDG Portal | Legacy desktop window (monolithic `main.cpp`) |
| **`gpu-screen-recorder-ui` (`gsr-ui`)** | **`v2.0.3`** | Official successor GUI | C++17, custom OpenGL / Wayland / X11 renderer (overlay + optional windowed mode) | ShadowPlay-style fullscreen overlay (default) & custom-rendered windowed mode, video editor, gallery |
| **`gsr-qt` (This Project)** | **`v1.1.3`** | Active | C++20 / Qt6 Widgets (`Network`, `DBus`, `Svg`, `LinguistTools`) | Modern, modular classic desktop window tailored for KDE Plasma 6 / Wayland |

---

## 2. Core CLI (`v6.2.3`) Parameter-by-Parameter Matrix

The tables below cover all **40 runtime CLI options** plus query flags supported by `gpu-screen-recorder v6.2.3`.

### 2.1. Capture, Scaling & Portal Options

| CLI Option (`v6.2.3`) | Description | Core CLI `v6.2.3` | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-w <target>` | Monitor, `window`, `focused`, `portal`, `region`, V4L2 camera path | ✅ Full | ⚠️ Partial (no V4L2) | ✅ Full | ✅ Full |
| `-region WxH+X+Y` | Region coordinates paired with `-w region` | ✅ Full | ❌ No | ✅ Full (visual drag selector) | ✅ Full (`-w region -region WxH+X+Y` with geometry validation) |
| `-s WxH` | Output resolution scaling | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-cursor yes\|no` | Record mouse cursor | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-restore-portal-session yes\|no` | Restore Wayland XDG Desktop Portal session | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-portal-session-token-filepath` | Custom portal session token file path | ✅ Full | ❌ No | ✅ Full | ⚠️ Partial (configured via `config.json`, validated in `CommandBuilder`; read-only display + one-click *Clear* button in UI when set) |

### 2.2. Recording, Containers, Replay Buffer & Parallel Recording

| CLI Option (`v6.2.3`) | Description | Core CLI `v6.2.3` | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-c <container>` | `mp4`, `mkv`/`matroska`, `webm`, `flv`, `mov`, `ts`/`mpegts`, `m3u8`/`hls`, `whip` | ✅ Full | ⚠️ Partial (no `whip`) | ✅ Full | ⚠️ Partial (all file containers; no `whip` streaming; auto-switches VP8/VP9 to `webm`) |
| `-o <file\|dir\|url>` | Normal recording file, replay directory, or RTMP/WHIP URL | ✅ Full | ✅ Full (file, dir, RTMP) | ✅ Full (file, dir, RTMP/WHIP) | ⚠️ Partial (local file & replay dir; no livestream URL mode) |
| `-r <2..86400>` | Replay buffer length in seconds | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-replay-storage ram\|disk` | Keep replay buffer in RAM or on disk | ✅ Full | ❌ No | ✅ Full | ✅ Full |
| `-restart-replay-on-save yes\|no` | Clear replay buffer immediately after saving | ✅ Full | ❌ No | ✅ Full | ✅ Full |
| `-ro <directory>` | Parallel regular recording directory while replay is active | ✅ Full | ❌ No | ✅ Full | ✅ Full (UI, IPC, `SIGRTMIN`, D-Bus, Portal shortcut) |
| `-df yes\|no` | Organize recordings/replays into `YYYY-MM-DD` date subfolders | ✅ Full | ❌ No | ❌ No (uses its own game/date naming) | ✅ Full (date subfolders for normal recordings + `-df yes` for replay) |

### 2.3. Video Encoding, Color, HDR & Performance

| CLI Option (`v6.2.3`) | Description | Core CLI `v6.2.3` | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-k <codec>` | `auto`, `h264`, `hevc`, `av1`, `vp8`, `vp9`, `*_hdr`, `*_10bit`, `*_vulkan` | ✅ Full | ⚠️ Partial (older subset) | ✅ Full | ✅ Full (dynamically populated from `--info`, including Vulkan/HDR/10-bit) |
| `-encoder gpu\|cpu` | Hardware GPU or software CPU (`libx264`) encoder | ✅ Full | ✅ Full | ✅ Full | ✅ Full (maps `h264_software` to `-k h264 -encoder cpu`) |
| `-fallback-cpu-encoding yes\|no` | Fall back to CPU encoding if hardware encoder is unavailable | ✅ Full | ❌ No | ✅ Full | ✅ Full |
| `-f <1..1000>` | Target framerate (FPS) | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-fm cfr\|vfr\|content` | Framerate mode | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-bm auto\|qp\|vbr\|cbr` | Bitrate control mode | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-q <preset\|kbps>` | Quality preset (`medium`/`high`/`very_high`/`ultra`) or CBR kbps | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-cr limited\|full` | Color range (MPEG / JPEG) | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-pixfmt yuv420\|yuv444` | Pixel format (`yuv420` / `yuv444`) | ✅ Full | ❌ No | ✅ Full | ✅ Full (with live per-codec YUV444 compatibility hints) |
| `-tune performance\|quality` | Encoder tuning profile | ✅ Full | ❌ No | ❌ No | ✅ Full |
| `-keyint <0..500>` | Keyframe interval (seconds) | ✅ Full | ❌ No | ❌ No | ✅ Full |
| `-low-power yes\|no` | Low-power encoding (allows AMD GPUs to downclock) | ✅ Full | ❌ No | ✅ Full | ✅ Full |
| `-oc yes\|no` | NVIDIA memory overclock flag | ✅ Full | ❌ No | ❌ No | 🛠️ Extra CLI |
| `-exclude-metadata yes\|no` | Exclude container metadata | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `-write-first-frame-ts yes\|no` | Write first-frame timestamp sidecar `.ts` file | ✅ Full | ❌ No | ❌ No | ✅ Full |

### 2.4. Multi-Track Audio & PipeWire Application Audio

| CLI Option (`v6.2.3`) | Description | Core CLI `v6.2.3` | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-a <input>` (repeatable) | Multiple audio tracks; combine sources per track with `\|` | ✅ Full | ✅ Full | ✅ Full | ✅ Full (dynamic track cards & source rows) |
| `device:` / `default_output` / `default_input` | Hardware audio outputs and microphones | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `app:<name>` (PipeWire) | Per-application audio capture | ✅ Full | ✅ Full | ✅ Full | ✅ Full (running apps list + custom app names) |
| `app-inverse:<name>` | Record all applications except selected ones | ✅ Full | ✅ Full | ✅ Full | ✅ Full |
| `name:<title>` | Custom container track title | ✅ Full | ✅ Full | ✅ Full | ✅ Full (auto-sanitizes `\|`) |
| `-ac aac\|opus\|flac\|mp3` | Audio codec selection | ✅ Full (`v6.2.3` still redirects FLAC to Opus) | ✅ Full | ✅ Full | ✅ Full (with FLAC redirect warning) |
| `-ab <kbps>` | Audio bitrate (0 = default, 1–50000 kbps) | ✅ Full | ❌ No | ❌ No | ✅ Full |

### 2.5. Scripts, Plugins, FFmpeg, IPC, Streaming Auth & Diagnostics

| CLI Option (`v6.2.3`) | Description | Core CLI `v6.2.3` | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-sc <script_path>` | Post-recording/replay executable script hook | ✅ Full | ❌ No | ❌ No | ✅ Full (validates file existence & `+x` permission) |
| `-p <plugin.so>` (repeatable) | Load `.so` plugins | ✅ Full | ❌ No | ✅ Full | ✅ Full (multi-plugin list) |
| `-ffmpeg-opts` | FFmpeg muxer options | ✅ Full | ❌ No | ❌ No | ✅ Full |
| `-ffmpeg-video-opts` | FFmpeg video encoder options | ✅ Full | ❌ No | ❌ No | ✅ Full |
| `-ffmpeg-audio-opts` | FFmpeg audio encoder options | ✅ Full | ❌ No | ❌ No | ✅ Full |
| `-ipc <socket_path>` | Unix domain socket JSON IPC server | ✅ Full | ❌ No | ❌ No (uses signals/daemon) | ✅ Full (`QLocalSocket` + 64 KB cap + POSIX signal fallback) |
| `-auth <token>` / `GSR_AUTH` | WHIP Bearer token authentication | ✅ Full | ❌ No | ✅ Full (`GSR_AUTH` env var) | 🛠️ Extra CLI (moved from `argv` to `GSR_AUTH` env var and redacted as `***` in preview/logs) |
| `-v yes\|no` | Verbose logging | ✅ Full | ❌ No | ✅ Full | ✅ Full (`-v no` default; overridable via Extra CLI) |
| `-gl-debug yes\|no` | OpenGL debug logging | ✅ Full | ❌ No | ❌ No | 🛠️ Extra CLI |
| `--info`, `--list-audio-devices`, `--list-application-audio` | Capability & audio enumeration | ✅ Full | ⚠️ Partial (blocking `popen`) | ✅ Full | ✅ Full (asynchronous `QProcess`, never blocks UI) |
| `--list-capture-options`, `--list-monitors`, `--list-v4l2-devices` | Dedicated enumeration commands | ✅ Full | ⚠️ Partial | ✅ Full | ⚠️ Partial (all monitor/portal/V4L2 info parsed from `--info`) |

---

## 3. Runtime Control Comparison (IPC & POSIX Signals)

| Runtime Control | Core CLI `v6.2.3` | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :---: | :---: | :---: | :---: |
| Graceful stop | ✅ Full (`-ipc` `stop` / `SIGINT`) | ✅ Full (`SIGINT`) | ✅ Full (`SIGINT`) | ✅ Full (`-ipc` `stop` + `SIGINT` → `SIGTERM` → `SIGKILL` safety net) |
| Pause / Resume recording | ✅ Full (`-ipc` `set-paused` / `SIGUSR2`) | ✅ Full (`SIGUSR2`) | ✅ Full (`SIGUSR2`) | ✅ Full (`-ipc` `set-paused` + `SIGUSR2` fallback) |
| Save full Replay Buffer | ✅ Full (`-ipc` `save-replay` / `SIGUSR1`) | ✅ Full (`SIGUSR1`) | ✅ Full (`SIGUSR1`) | ✅ Full (`-ipc` `save-replay` + `SIGUSR1` fallback) |
| Partial Replay presets (10s, 30s, 1m, 5m, 10m, 30m) | ✅ Full (`-ipc` / `SIGRTMIN+1..6`) | ❌ No | ✅ Full (`SIGRTMIN+1..6`) | ✅ Full (`-ipc` + `SIGRTMIN+1..6` fallback) |
| Custom N-second partial Replay (e.g., 45s, 73s) | ✅ Full (`-ipc` `seconds: N`) | ❌ No | ❌ No (fixed presets only) | ✅ Full (custom spinbox via `-ipc`) |
| Parallel recording (`-ro`) during Replay | ✅ Full (`-ipc` / `SIGRTMIN`) | ❌ No | ✅ Full (`SIGRTMIN`) | ✅ Full (`-ipc` `start/stop-replay-recording` + `SIGRTMIN` fallback) |
| Live IPC socket status check | ✅ Full (Unix socket) | ❌ No | ❌ No | ✅ Full (one-click *Check IPC Status* in tray menu) |
| Safe quit confirmation during active recording | ⚠️ Partial (signal handling) | ⚠️ Partial | ✅ Full (background daemon) | ✅ Full (confirmation dialog + deferred quit awaiting `recordingFinished` up to 12s) |

---

## 4. Desktop, UI & Ecosystem Comparison

| Capability | Official `-gtk` `v5.8.1` | Official `-ui` `v2.0.3` | `gsr-qt` `v1.1.3` |
| :--- | :---: | :---: | :---: |
| **Classic Desktop Window + Native Menu Bar** | ⚠️ Partial (legacy GTK3, minimal menu) | ⚠️ Partial (optional custom OpenGL windowed mode since v2.0.2; no native widgets, system theme, or menu bar) | ✅ Full (native `QMenuBar`, KDE global menu friendly) |
| **System Tray (KDE Plasma 6 SNI)** | ⚠️ Partial (`ayatana-appindicator3`) | ✅ Full (custom SNI) | ✅ Full (`QSystemTrayIcon`, vector SVG icons, delayed-tray retry timer, --minimized & XDG autostart) |
| **Live CLI Preview & Process Log Drawer** | ❌ No | ❌ No | ✅ Full (shell-quoted wrapped CLI preview, dual vertical `QSplitter`, ratio persistence) |
| **JSON Config Export / Import & Reset** | ❌ No | ❌ No | ✅ Full (versioned atomic `QSaveFile` JSON + security confirmation for executable options on import) |
| **Single-Instance Protection** | ⚠️ Partial | ✅ Full (daemon) | ✅ Full (`org.findowry.gsrqt` D-Bus `ShowWindow()` raises existing window) |
| **Global Shortcuts — XDG `GlobalShortcuts` Portal** | ⚠️ Partial (synchronous calls) | ❌ No (uses root hotkey daemon) | ✅ Full (`async PortalShortcuts, Portal v2 ConfigureShortcuts + auto-bind + KDE fallback`) |
| **Global Shortcuts — Public D-Bus Control API** | ❌ No | ❌ No (internal RPC) | ✅ Full (`org.findowry.gsrqt` `/org/findowry/gsrqt`) |
| **Global Shortcuts — Gamepad / Joystick** | ❌ No | ✅ Full | ❌ No |
| **Global Shortcuts — Direct Linux Evdev Daemon** | ❌ No | ✅ Full (`gsr-global-hotkeys`) | ❌ No (no root daemon required; relies on XDG Portal + D-Bus) |
| **Livestreaming (Twitch / YouTube / RTMP / RTMPS)** | ✅ Full | ✅ Full | ❌ No |
| **WebRTC / WHIP Livestreaming (`whip` + `GSR_AUTH`)** | ❌ No | ✅ Full | ❌ No |
| **Screenshots & Clipboard Integration** | ❌ No | ✅ Full | ❌ No |
| **Interactive Visual Region Selector** | ❌ No | ✅ Full | ❌ No (manual `WxH+X+Y` input) |
| **Built-in Recording Gallery & Thumbnails** | ❌ No | ✅ Full | ❌ No (opens output folder in system file manager) |
| **Built-in Video Trimmer / Editor & Render Queue** | ❌ No | ✅ Full | ❌ No |
| **Automatic Game-Name Folder & File Naming** | ❌ No | ✅ Full | ❌ No (supports `YYYY-MM-DD` date subfolders) |
| **Keyboard / Device LED Recording Indicator** | ❌ No | ✅ Full | ❌ No |
| **Localization** | ⚠️ Partial (English-focused) | ✅ Full (multiple languages) | ⚠️ Partial (English & Turkish built-in, 376/376 strings, auto `tr_*` detection) |
| **Modular Architecture & Automated Tests** | ❌ No (monolithic `main.cpp`, no tests) | ⚠️ Partial (modular overlay/windowed UI, hotkey daemon tests only) | ✅ Full (modular C++20/Qt6, 7/7 `Qt6::Test` suites) |

---

## 5. What `gsr-qt v1.1.3` Excels At

`gsr-qt` preserves a classic, lightweight desktop window workflow while exposing deep capabilities of `gpu-screen-recorder v6.2.3` that neither `-gtk v5.8.1` nor `-ui v2.0.3` expose:

1. **Direct Access to Advanced Core CLI Controls:**
   Neither official GUI provides dedicated controls for `-ab` (audio bitrate), `-tune`, `-keyint`, `-sc` (post-recording script hooks with existence/`+x` validation), `-ffmpeg-opts` / `-ffmpeg-video-opts` / `-ffmpeg-audio-opts`, `-write-first-frame-ts`, or validated *Extra CLI Arguments*.
2. **Native `-ipc` JSON Socket Control with POSIX Signal Fallback:**
   While `-gtk` and `-ui` rely primarily on POSIX signals, `gsr-qt` talks to `gpu-screen-recorder v6.2.3` over its `-ipc` Unix domain socket (`stop`, `set-paused`, `save-replay` with arbitrary custom second counts, `start-replay-recording`, `stop-replay-recording`) and transparently falls back to `SIGINT` / `SIGUSR1` / `SIGUSR2` / `SIGRTMIN..SIGRTMIN+6` if the socket is unavailable.
3. **Modern Replay & Encoding Features in a Classic Window:**
   Brings RAM/Disk replay storage (`-replay-storage`), buffer reset on save (`-restart-replay-on-save`), parallel recording (`-ro`), partial replay quick presets, Vulkan/HDR/10-bit codecs, YUV444 compatibility hints, `-low-power`, `-fallback-cpu-encoding`, and `-p` plugins — all missing from deprecated `-gtk v5.8.1`.
4. **Transparent, Scriptable KDE Plasma 6 Desktop Integration:**
   Live shell-quoted command preview, live `stdout`/`stderr` process logs, atomic JSON export/import, single-instance D-Bus control (`org.findowry.gsrqt`), XDG `GlobalShortcuts` Portal support, and zero root hotkey daemons.

---

## 6. What `gsr-qt v1.1.3` Does Not Do (Current Limitations)

For full transparency, the following features present in `-ui v2.0.3`, `-gtk v5.8.1`, or core CLI `v6.2.3` are **not currently implemented** in `gsr-qt v1.1.3`:

### 6.1. Features Present in Official `-ui v2.0.3` / `-gtk v5.8.1` Not in `gsr-qt`
- **Livestreaming (RTMP / RTMPS / WebRTC WHIP):** `gsr-qt` currently focuses solely on local recording and Replay Buffer; there is no livestreaming tab or `GSR_AUTH` / WHIP UI. **This feature will be added later.**
- **Screenshots & Clipboard Copy:** Image capture (`jpeg`/`png`) and Wayland/X11 clipboard copy are not implemented. This is intentional because KDE Spectacle already exists.
- **Interactive Visual Region Selector:** Region capture uses a validated `WxH+X+Y` text field (`-w region -region WxH+X+Y`) rather than drawing a selection rectangle on screen.
- **Built-in Video Gallery, Player & Trimmer/Editor:** `gsr-qt` stays lightweight by delegating playback/browsing to your desktop file manager and media player.
- **Fullscreen In-Game Overlay, Gamepad Hotkeys, Game-Name Auto-Folder & LED Indicator:** `gsr-qt` is intentionally a standard desktop window + system tray application.

### 6.2. Minor Core CLI `v6.2.3` Details Not Yet Exposed in UI
- **`-portal-session-token-filepath`:** Supported in `AppConfig` (`config.json`) and `CommandBuilder`; when set, the capture bar shows it read-only with a one-click *Clear* button (and prompts on JSON import), without a file-picker widget to configure a new path from the UI.
- **`-oc` and `-gl-debug`:** Available via *Advanced -> Extra CLI Arguments*, without dedicated checkboxes.
- **V4L2 Camera Per-Mode Picker:** `GsrInfoParser` parses V4L2 modes and lists camera devices (`/dev/video*`) as capture targets, without a dedicated camera resolution/pixel-format mode picker.
- **Wayland `xdg_foreign` Parent Window Handle:** On X11, `ConfigureShortcuts` passes `x11:<hex-winId>`; on Wayland, an empty `parent_window` string is passed to avoid private `Qt6::WaylandClient` header dependencies.
- **Languages:** Built-in English and Turkish translations only (unlike `-ui`'s broader community translations).

---


