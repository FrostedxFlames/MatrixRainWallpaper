# Matrix Rain Live Wallpaper & Screensaver (v1.2)

A free, open-source (MIT) native **C++17 / Direct3D 11** live desktop wallpaper **and Windows screensaver** for **Windows 10 & Windows 11 (x64)**, inspired by the 1999 *Matrix* opening sequence and the classic **ZMatrix** screensaver.

![Original 1999 Mode](screenshots/showcase_original_1999.png)

## What's New in v1.2

- **Per-monitor DPI scaling for the Settings window:** on high-DPI displays (for example 4K at 200% scaling) the Settings window, all of its controls, and its fonts now scale with the DPI of the monitor it is on, instead of appearing tiny. The window re-scales when moved to a monitor with different scaling.
- **Fits every screen:** if the scaled Settings window is taller than the monitor's work area (for example a 1080p laptop at 150% scaling, or 4K at 200% scaling), the window is limited to the work area and shows a vertical scrollbar, so every control, including the buttons at the bottom, stays reachable with the mouse wheel or the scrollbar.
- The live wallpaper and the screensaver still render at native physical pixels (Per-Monitor V2 DPI awareness).

## What's New in v1.1

- **Windows screensaver (.scr):** `MatrixRainWallpaper.scr` is the same program as the live wallpaper and supports the standard screensaver modes: full screen (`/s`), the mini preview in Screen Saver Settings (`/p`), and the **Settings...** button (`/c`). It runs fine while the live wallpaper is running.
- **Embedded movie font:** `fonts/Matrix-Code.ttf` is embedded in the program as a resource, so the `.scr` shows the authentic 1999 glyphs even when copied by itself into `C:\Windows\System32`.
- **Shared settings:** when the program runs from a read-only folder such as `C:\Windows\System32`, it reads and writes `%APPDATA%\MatrixRainWallpaper\settings.ini`, which is kept in sync with the portable `settings.ini` next to the `.exe`.
- **Title bar fix:** the Settings window title bar no longer shows garbled characters.

## Features

- **Renders strictly behind desktop icons & widgets:** Hooks cleanly into Windows 10/11's `Progman` desktop host (`SHELLDLL_DefView` stays on top), so icons, Rainmeter, and desktop widgets remain fully visible and clickable.
- **Authentic 1999 movie glyph font:** Uses `Matrix-Code.ttf` (MIT licensed, via [Rezmason/matrix](https://github.com/Rezmason/matrix)) with DirectWrite supersampled mipmapped atlas rendering.
- **Built-In Styles (read-only one-click presets):**
  - **Original 1999** — Pure black CRT void, 25 px glyphs, 3 close-range depth planes, CRT phosphor bloom, and ~24% incandescent white-mint leading glyphs.
  - **Modern Deep** — Classic Movie Green over your Windows wallpaper with 6 depth layers.
  - **Wallpaper Recreate** — Samples your current desktop wallpaper per glyph so the falling code recreates your wallpaper image.
  - **Vista Blue** — Longhorn / Windows Vista glassy blue rain.
- **3 Saveable User Presets:** Save and recall your own custom slider setups in `settings.ini` or right from the system tray menu.
- **Expanded Sliders & Dynamic Depth:** 1–12 parallax depth layers, rain density (`10%–200%`), fall speed (`0.10x–4.00x`), glyph size (`8–56 px`), trail length (`4–100`), phosphor bloom (`0%–200%`), glyph flicker (`0%–300%`), custom background image & opacity, and `30–144 FPS` cap.
- **Auto-Pause on Fullscreen:** Automatically pauses rendering when a fullscreen game or app is active (`0%` gaming overhead). The screensaver always animates.
- **Portable & Tiny:** Native x64 binaries, zero installer, zero telemetry.

## Screenshots

| Wallpaper Color Recreation | Settings GUI |
|---|---|
| ![Wallpaper Color Recreation](screenshots/showcase_wallpaper_recreate.png) | ![Settings GUI](screenshots/showcase_settings_gui.png) |

## Download

- **GitHub Releases:** See the [Releases](../../releases) tab for `MatrixRainWallpaper-v1.2-win64.zip` and `SHA256SUMS.txt`.
- **itch.io:** [dlsoftware-matrix.itch.io/matrix-rain-live-wallpaper-1999-movie-accurate](https://dlsoftware-matrix.itch.io/matrix-rain-live-wallpaper-1999-movie-accurate)
- **Archive.org Mirror:** [archive.org/details/matrix-rain-live-wallpaper-v1.0](https://archive.org/details/matrix-rain-live-wallpaper-v1.0)

**SHA-256 (`MatrixRainWallpaper-v1.2-win64.zip`):**
```
b3ff9b142cbe277247460f8c5291af3e669f81bf0577875882d3b070c1d2562d
```

**SHA-256 (`MatrixRainWallpaper-v1.2-source.zip`):**
```
a1454ad1be27f8e6347edade656e859ba8b21dc260303c5556eda78250d15ec5
```

## Usage: Live Wallpaper

1. Extract `MatrixRainWallpaper-v1.2-win64.zip` anywhere and run `MatrixRainWallpaper.exe`.
2. Right-click the green **Matrix Rain** tray icon (or run `MatrixRainWallpaper.exe --settings`) to open the Settings window.

## Usage: Screensaver

1. **Install:** Right-click `MatrixRainWallpaper.scr` and choose **Install** (or **Test** to try it). Alternatively, copy `MatrixRainWallpaper.scr` into `C:\Windows\System32\` (Windows asks for administrator permission). The `.scr` is standalone: the movie font is embedded, and settings are stored in `%APPDATA%\MatrixRainWallpaper\settings.ini` when the folder is read-only.
2. Open **Settings > Personalization > Lock screen > Screen saver** (or run `control desk.cpl,,1`), pick **MatrixRainWallpaper**, set the wait time, and click **OK**.
3. Click **Settings...** in that dialog to open the Matrix Rain Settings window. Changes apply to both the screensaver and the live wallpaper.
4. The screensaver covers all monitors, hides the mouse pointer, and exits on any key press, mouse click, or mouse movement.

## Building from Source (Windows x64 / MSVC)

Requires Visual Studio 2019/2022 (Desktop development with C++) and the Windows 10/11 SDK. From the source folder run:

```bat
build.bat
```

or manually from an x64 Native Tools Command Prompt:

```bat
rc.exe /nologo /fo resource.res resource.rc
cl /O2 /EHsc /MT /std:c++17 /DUNICODE /D_UNICODE /utf-8 main.cpp resource.res ^
  /Fe:MatrixRainWallpaper.exe ^
  user32.lib gdi32.lib shell32.lib comdlg32.lib comctl32.lib ole32.lib advapi32.lib ^
  d3d11.lib dxgi.lib d3dcompiler.lib d2d1.lib dwrite.lib dcomp.lib windowscodecs.lib dwmapi.lib ^
  /link /SUBSYSTEM:WINDOWS
copy /Y MatrixRainWallpaper.exe MatrixRainWallpaper.scr
```

`resource.rc` embeds `fonts/Matrix-Code.ttf`. The `/utf-8` flag keeps the non-ASCII characters in the Settings window (such as the title bar dash) correct.

## License & Credits

- Code released under the **MIT License** (see `LICENSE`).
- Movie glyph font `fonts/Matrix-Code.ttf` from [Rezmason/matrix](https://github.com/Rezmason/matrix) (MIT License, see `fonts/LICENSE-Rezmason-matrix.txt`).
