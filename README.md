# GSR Qt (`gsr-qt`)

A native **C++20 / Qt6 Widgets** desktop frontend for [`gpu-screen-recorder`](https://git.dec05eba.com/gpu-screen-recorder/about/), built specifically for Linux desktop users (with first-class **KDE Plasma 6 / Wayland** integration).

![GSR Qt Main Window](docs/screenshot.png)

## Why `gsr-qt`?

`gpu-screen-recorder` is one of the fastest low-overhead hardware screen recorders on Linux, but its official GUIs serve different use cases:

| Capability | `gpu-screen-recorder-gtk` (Deprecated) | `gpu-screen-recorder-ui` (Official Overlay) | **`gsr-qt` (This Project)** |
| :--- | :---: | :---: | :---: |
| Interface style | Legacy GTK3 window | Fullscreen ShadowPlay-style overlay | **Native Qt6 Widgets desktop window + QMenuBar** |
| Process control | POSIX signals only | Internal daemon / overlay | **JSON Unix IPC socket (`-ipc`) with automatic POSIX signal fallback** |
| PipeWire multi-track & app audio (`app:`, `app-inverse:`, `name:`) | Partial / legacy | Supported in overlay | **Full visual track builder (devices, apps, inverted apps, track names, `-ab`)** |
| KDE Plasma 6 Global Shortcuts | X11-oriented | Overlay hotkey engine | **Dual safety: XDG `GlobalShortcuts` Portal (`BindShortcuts`) + `org.findowry.gsrqt` D-Bus** |
| Live CLI inspection & logs | None | Hidden | **Horizontal-scrollable CLI preview + resizable split log drawer** |
| Localization | Community / legacy | Overlay translations | **Built-in English & Turkish (`Türkçe`) via `Qt6::LinguistTools`** |

## Key Features

- **Normal Recording**: Capture monitors, regions (`WxH+X+Y`), X11 windows, focused windows, V4L2 cameras, or Wayland XDG Desktop Portal sessions with scaling, cursor toggle, container selection, and date-organized folders.
- **Replay Buffer & Parallel Recording**:
  - Configurable duration (`-r`), RAM or disk storage (`-replay-storage`), and buffer reset on save (`-restart-replay-on-save`).
  - One-click partial replay presets (**Full Buffer**, **10s**, **30s**, **1m**, **5m**, **10m**, **30m**, or custom duration) over `-ipc` with `SIGRTMIN+1..6` fallback.
  - Optional parallel regular recording (`-ro`) while the replay buffer stays active.
- **Multi-Track PipeWire Audio Routing**: Combine multiple hardware outputs/inputs and per-application PipeWire audio streams into separate tracks with custom titles (`name:`), inverted application capture (`app-inverse:`), codec (`-ac`), and bitrate (`-ab`) control.
- **Advanced Encoding & Post-Processing**: Dynamically queries `gpu-screen-recorder --info` to expose available GPU/Vulkan/HDR codecs, YUV444 compatibility hints, bitrate modes (`auto`, `qp`, `vbr`, `cbr`), framerate modes (`vfr`, `cfr`, `content`), `-tune`, `-keyint`, `-low-power`, `-sc` post-recording scripts, `-p` plugins, FFmpeg option passthrough, and extra CLI flags.
- **Resizable Live CLI Preview & Log Drawer**: Inspect the exact `gpu-screen-recorder` command line with horizontal scrolling (no line-wrap clutter) and freely adjust both the main vertical split and the inner CLI/Log split. Layout ratios and settings are persisted in `~/.config/gsr-qt/config.json`.
- **System Tray & Native Menu Bar**: KDE Plasma 6 StatusNotifierItem (`QSystemTrayIcon`) integration with vector SVG status icons (`idle`, `recording`, `paused`), plus a standard `QMenuBar` supporting JSON config export/import and reset.
- **Unified Desktop Identity**: Uses `org.findowry.gsrqt` across `data/org.findowry.gsrqt.desktop`, `QGuiApplication::setDesktopFileName`, and D-Bus (`/org/findowry/gsrqt`), while keeping the `gsr-qt` executable and icon theme name.
- **English & Turkish Localization**: Switch between `System Default`, `Türkçe`, and `English` from `View -> Language / Dil` (automatically selects Turkish on `tr_*` locales).

## Dependencies

### Runtime
- `gpu-screen-recorder` (v6.x recommended; tested against v6.2.1)
- `qt6-base` (Widgets, Network, DBus)
- `qt6-svg`

### Build
- `cmake` (>= 3.20)
- `ninja`
- `qt6-tools` (`Qt6::LinguistTools` / `lrelease`)
- C++20 compiler (GCC or Clang)

## Installation

### Arch Linux (`packaging/arch/PKGBUILD`)

Build and install directly from the repository using `makepkg`:

```bash
cd packaging/arch
makepkg -si
```

### Generic CMake / Ninja Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Run locally:

```bash
./build/gsr-qt
```

Or install system-wide:

```bash
sudo cmake --install build --prefix /usr/local
```

## Global Shortcuts & D-Bus Control (KDE Plasma 6)

1. **Wayland (Recommended)**: Open **4. Advanced -> Global Shortcuts -> Configure System Shortcuts (BindShortcuts)** to bind shortcuts natively via KDE Plasma's XDG Desktop Portal dialog.
2. **D-Bus Automation (Wayland & X11)**: Bind custom desktop shortcuts or scripts directly to `org.findowry.gsrqt` at `/org/findowry/gsrqt`:

```bash
qdbus6 org.findowry.gsrqt /org/findowry/gsrqt org.findowry.gsrqt.ToggleRecording
qdbus6 org.findowry.gsrqt /org/findowry/gsrqt org.findowry.gsrqt.TogglePause
qdbus6 org.findowry.gsrqt /org/findowry/gsrqt org.findowry.gsrqt.SaveReplay
qdbus6 org.findowry.gsrqt /org/findowry/gsrqt org.findowry.gsrqt.SavePartialReplay 30
qdbus6 org.findowry.gsrqt /org/findowry/gsrqt org.findowry.gsrqt.ToggleParallelRecording
```

## License

This project is licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)** — see the [LICENSE](LICENSE) file for full details.
