<div align="center">
  <img src="resources/icons/gsrqt-original.svg" alt="gsr-qt" width="150" />
  <h1>gsr-qt</h1>
  <p><strong><code>The good old desktop window for GPU Screen Recorder.</code></strong></p>
  <p>A clean, modular C++20 / Qt6 Widgets desktop window for <a href="https://git.dec05eba.com/gpu-screen-recorder/about/"><code>gpu-screen-recorder</code></a> with full PipeWire multi-track audio, JSON IPC control, and first-class KDE Plasma 6 / Wayland integration.</p>
</div>

---
## Screenshots
![Recording tab with Breeze Dark](docs/screenshots/record.png)
*Recording tab with Breeze Dark*


<details>
<summary>More screenshots (Replay buffer, Audio tracks, Advanced...)</summary>

![Replay buffer tab with Oxygen Dark](docs/screenshots/replay.png)
*Replay buffer tab with Oxygen Dark*

![Advanced tab with my setup](docs/screenshots/advancedwithrice.png)
*Advanced tab with my setup*

![Audio tracks tab](docs/screenshots/audio.png)
*Audio tracks tab*

</details>

---

## Design Philosophy
**gsr-qt gives you full control over your theming.** No QSS, no QML, no restrictive theming and just pure QStyle. You should decide how apps should look on your device, not the developer. (also low ram usage thanks to that)

- **Native `QStyle` & `QPalette` (Zero-QSS):** Respects your system widget style, color scheme, fonts, and HiDPI scaling without fighting your desktop theme.
- **Classic Desktop Window First:** Built as a traditional, responsive desktop window with a native `QMenuBar` (compatible with KDE Plasma global menus) and StatusNotifierItem system tray — not a fullscreen overlay.
- **Transparent & Inspectable:** Every recording option maps directly to a live, shell-quoted `gpu-screen-recorder` command preview and real-time process log drawer.
- **Hand-Crafted Vector Icons:** Ships with clean, skeuomorphic, `QtSvg`-compatible vector SVG icons for both the application icon and system tray states which I made (`idle`, `recording`, `paused`).

---

## Features

- **Normal Record:** Capture monitors, regions (`-w region -region WxH+X+Y`), X11 windows, focused windows, V4L2 cameras, or Wayland XDG Desktop Portal sessions with resolution scaling, cursor toggle, container selection, pause/resume, and optional `YYYY-MM-DD` date subfolders.
- **Replay Buffer & Parallel Recording:** Configurable buffer duration (`-r`), RAM or disk storage (`-replay-storage`), reset-on-save (`-restart-replay-on-save`), quick partial save presets (`10s`, `30s`, `1m`, `5m`, `10m`, `30m`) plus custom N-second saves via `-ipc` (with `SIGRTMIN+1..6` fallback), and parallel regular recording (`-ro`). **It also shows you estimated RAM usage of the replay buffer.**
- **Multi-Track PipeWire Audio:** Build multiple independent audio tracks combining hardware sinks/microphones, per-application PipeWire streams (`app:`), inverted application capture (`app-inverse:`), custom track titles (`name:`), audio codecs (`-ac`), and bitrate (`-ab`).
- **Advanced Encoding & Live CLI:** Dynamically queries `gpu-screen-recorder --info` for available GPU, Vulkan, HDR, and 10-bit codecs, live YUV444 compatibility hints, bitrate/framerate modes (`-bm`, `-fm`), `-tune`, `-keyint`, `-low-power`, `-sc` post-recording scripts, `-p` plugins, FFmpeg option passthrough, extra CLI arguments, and a resizable split CLI preview + log drawer.
- **Desktop Integration:** Single-instance protection and remote automation via D-Bus (`org.findowry.gsrqt` at `/org/findowry/gsrqt`), native Wayland XDG `GlobalShortcuts` Portal (`ConfigureShortcuts`), KDE Plasma 6 system tray with delayed-startup retry and `--minimized` login autostart, JSON config export/import, and built-in English & Turkish (`Türkçe`) localization.

---

## Quick Comparison


| Capability | Core CLI (`v6.2.3`) | Legacy `-gtk` (`v5.8.1`) | Official `-ui` (`v2.0.3`) | **`gsr-qt` (`v1.1.2`)** |
| :--- | :---: | :---: | :---: | :---: |
| Classic desktop window | — | ✅ | ⚠️ | ✅ |
| Fullscreen in-game overlay, game auto-folders & LED indicator | — | ❌ | ✅ | ❌ |
| Advanced Replay (`ram`/`disk`, reset-on-save, partial presets & `-ro`) | ✅ | ❌ | ✅ | ✅ |
| JSON `-ipc` socket control & custom N-second partial replay | ✅ | ❌ | ❌ | ✅ |
| Modern codecs (Vulkan / HDR / 10-bit), `yuv444` & `-low-power` | ✅ | ⚠️ | ✅ | ✅ |
| Advanced CLI & FFmpeg flags (`-ab`, `-tune`, `-keyint`, `-sc`, `-ffmpeg-*`) | ✅ | ❌ | ❌ | ✅ |
| Live CLI preview, process log & JSON config export/import | — | ❌ | ❌ | ✅ |
| Global shortcuts: XDG Portal & public D-Bus API | — | ⚠️ | ❌ | ✅ |
| Global shortcuts: Evdev hotkey daemon & gamepad | — | ❌ | ✅ | ❌ |
| Interactive visual region selector (drag rectangle) | — | ❌ | ✅ | ❌ |
| RTMP / RTMPS Livestreaming | ✅ | ✅ | ✅ | ❌ |
| Screenshots & clipboard integration | — | ❌ | ✅ | ❌ |
| Built-in video editor, trimmer & recording gallery | — | ❌ | ✅ | ❌ |
| Multi-language localization | — | ⚠️ | ✅ | ⚠️ |

*Livestreaming will be added later.*

**For the full 40-parameter and feature-by-feature breakdown, see [`docs/COMPARISON.md`](docs/COMPARISON.md). I suggest looking into it—it lists everything.**

---

## Tested Environment

- **Distribution:** Arch Linux
- **Desktop Environment:** KDE Plasma 6.8.4
- **Tested Qt Styles / Themes:** Breeze, Oxygen, Kvantum
- **Hardware (GPU):** NVIDIA GeForce RTX 4070 Laptop
- **Screen:** HDMI 2.1 UHD and eDP QHD
- **Drivers:** NVIDIA Open 620.x.x kernel driver with proprietary nvidia-utils userspace driver

---

## Installation

### Dependencies

- **Runtime:** `gpu-screen-recorder` (`>= 6.0.0, suggested >= 6.2.1, with 6.2.3 being supported`), `qt6-base` (`>= 6.7`), `qt6-svg`
- **Build:** `cmake` (>= 3.20), `ninja`, `qt6-tools`, C++20 compiler

### Arch Linux (`packaging/arch/PKGBUILD`)

```bash
cd packaging/arch
makepkg -si
```
If this doesn't work, try this after entering the packaging/arch directory:
```bash
BUILDDIR=/tmp/gsrqt-build makepkg -si
```
This app is currently not on AUR because I don't have an AUR account, and since they temporarily stopped account creation since June-July 2026, and still didn't open it due to attacks, I can't upload it to AUR. Yes, 2026 is nearly ending yet we are still waiting.
### Build from Source (CMake + Ninja)

gsr-qt requires core `gpu-screen-recorder` (`>= 6.0.0, suggested >= 6.2.1`), a C++20 compiler (like G++ or Clang++), CMake (`>= 3.20`), Ninja, and Qt 6 (`>= 6.7`). `Qt6::Widgets`, plus `qt6-svg` at runtime for the SVG icon; Qt `>= 6.7` is used for `qt6_add_lrelease(LRELEASE_TARGET gsr_lrelease TS_FILES ... QM_FILES_OUTPUT_VARIABLE ...)`

#### Installing Dependencies on Debian 13 (Trixie)
```bash
sudo apt update
sudo apt install build-essential cmake ninja-build \
  qt6-base-dev qt6-svg-dev qt6-svg-plugins \
  qt6-tools-dev qt6-l10n-tools
```
> [!IMPORTANT]
> The `gpu-screen-recorder` package is not available in the official Debian 13 (Trixie) repositories, and Debian Sid / Forky currently only ship the older `5.13.8` release (whereas `gsr-qt` requires `>= 6.0.0`).
>
> Since `gsr-qt` invokes a native `gpu-screen-recorder` binary on your `$PATH`, the sandboxed Flatpak version on Flathub won't work with gsr-qt; Debian users will need to build and install `gpu-screen-recorder` (`>= 6.0.0`) from upstream source or use an up-to-date `.deb` package.

#### Installing Dependencies on Arch Linux
```bash
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-svg qt6-tools gpu-screen-recorder
```

#### Starting to Compile
Start the compiling process after installing the dependencies. Dependencies may change on your distro.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Install system-wide:

```bash
sudo cmake --install build --prefix /usr/local
```

Or run directly from the build directory:

```bash
./build/gsr-qt
```

---

## AI-Assisted Development Notice

This project's architecture, design constraints, feature roadmap, testing, and hand-crafted SVG icons were directed and curated by a human author, while the C++20 / Qt6 implementation was developed by LLM coding agents (Antigravity). All builds are verified under `-Wall -Wextra -Wpedantic` with automated `Qt6::Test` unit tests.

---

## Why Did I Start This Project?

gpu-screen-recorder is probably the best ever recording software in linux. 
> "This is the fastest screen recording tool for Linux."
> — **dec05eba**, *GPU Screen Recorder's git, about page*

i was actually using obs studio the whole time, even when way back while i was rocking a windows 11 (bad) or an x11 based distro(outdated). but in 2026, i started to use a 4k monitor with hybrid mode active on my laptop and the monitor was connected using HDMI (Which is also connected to my nvidia dgpu. yes igpu draws the screen and sends it to dgpu only for it to send back to the monitor) and pipewire bottlenecked sending the igpu's ui to monitor's screen to igpu and sending back to nvenc which caused extremely low fps' and stuttering in my desktop experience. but this was way better since it didn't need to ask pipewire and directly got the screen from KMS. now i'm in discrete mode, yet im still sticking to it because its not a heavy studio like obs and still blazing fast. But well here is the catch, i didnt like the new shadowplay ui, i just wanted a simple traditional screen recorder with a window. GTK version existed, but since it is now in deprecation, i just vibe-coded for a frontend. (i dont know how to code.. *yet*) specifically qt6 widgets because i use kvantum and kde. but hey, i drew the svg icons myself, isnt that a thing?? 
edit: uhh.. so apparently a windowed version just got added into gpu-screen-recorder-ui.. so maybe if i were more patient, probably this project wont be here. despite this, im continuing this project because it gives you more control with more options, live cli and native theme.

---

## License

`gsr-qt` and SVG files (which I drew!) are licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See the [LICENSE](LICENSE) file for the full license text.

---

*This project is not affiliated with the original gpu-screen-recorder project or dec05eba.*
