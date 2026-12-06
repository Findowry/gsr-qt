# gsr-qt

Modern C++20 / Qt6 Widgets desktop interface for [`gpu-screen-recorder`](https://git.dec05eba.com/gpu-screen-recorder/about/).

## Features

- **Normal Recording**: Capture monitor, window, focused window, or XDG Desktop Portal sources with container, framerate, bitrate, color range, and HDR options.
- **Replay Buffer**: Configurable buffer duration, RAM/disk storage, quick partial replay saving (10s, 30s, 1m, 5m, 10m, 30m, full buffer), and parallel regular recording (`-ro`) toggling.
- **Multi-Track & Application Audio**: Configure multiple audio tracks combining system sinks/microphones, PipeWire per-application audio streams, inverted app capture, custom track names, and audio codecs/bitrates.
- **Advanced Encoding & Post-Processing**: Codec selection (including Vulkan variants parsed from `gpu-screen-recorder --info`), `yuv444`, `-bm`, `-fm`, `-tune`, `-keyint`, `-sc` post-recording script hook, `-p` plugin options, `-ffmpeg-opts`, `-df`, and extra CLI arguments.
- **Live CLI Preview & Log Drawer**: Resizable vertical `QSplitter` showing the generated `gpu-screen-recorder` command line and live process output.
- **System Tray & Menu Bar**: KDE Plasma 6 StatusNotifierItem (`QSystemTrayIcon`) integration with vector SVG status icons (`idle`, `recording`, `paused`) and a native `QMenuBar`.
- **Desktop Integration**: Unified reverse-DNS application ID `org.findowry.gsrqt` via `data/org.findowry.gsrqt.desktop` while keeping the `gsr-qt` executable and icon names.
- **Dual KDE Plasma 6 Global Shortcuts**:
  - D-Bus control service `org.findowry.gsrqt` at `/org/findowry/gsrqt` exposing `ToggleRecording()`, `SaveReplay()`, `SavePartialReplay(int seconds)`, `TogglePause()`, and `ToggleParallelRecording()`.
  - XDG Desktop Portal `GlobalShortcuts` (`org.freedesktop.portal.GlobalShortcuts`) client with in-app **BindShortcuts** configuration.
- **Localization (EN / TR)**: Clean English source strings with built-in Turkish (`Türkçe`) translations via `Qt6::LinguistTools` (`View -> Language / Dil`). Automatically selects Turkish on `tr_*` system locales when set to `System Default`.

## Dependencies

### Runtime
- `gpu-screen-recorder`
- `qt6-base`
- `qt6-svg`

### Build
- `cmake` (>= 3.20)
- `ninja`
- `qt6-tools` (`Qt6::LinguistTools`)
- C++20 compiler

## Building & Testing

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

To run the built application:

```bash
./build/gsr-qt
```

## Installing on Arch Linux (`PKGBUILD`)

A local-tree `PKGBUILD` is included at the repository root:

```bash
makepkg -si
```

## License

See repository metadata (`GPL-3.0-or-later`).
