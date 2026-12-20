#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <chrono>
#include <string>

#include "settings.h"
#include "wallpaper_host.h"
#include "matrix_engine.h"
#include "settings_ui.h"
#include "screensaver.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")

static bool SendIpcToRunningInstance(const std::wstring& cmd) {
    HWND target = FindWindowW(L"MatrixRainTrayMsgWnd", L"MatrixRainWallpaperIPC");
    if (!target) return false;
    COPYDATASTRUCT cds = {};
    cds.dwData = 0x4D545258;
    cds.cbData = (DWORD)((cmd.size() + 1) * sizeof(wchar_t));
    cds.lpData = (PVOID)cmd.c_str();
    SendMessageTimeoutW(target, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 2000, nullptr);
    return true;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Parse optional CLI control flags (can forward to already-running instance)
    std::wstring cmdLine = lpCmdLine ? lpCmdLine : L"";
    auto parseIpcCmd = [&]() -> std::wstring {
        if (cmdLine.find(L"--open-settings") != std::wstring::npos || cmdLine.find(L"--settings") != std::wstring::npos) return L"open-settings";
        if (cmdLine.find(L"--close-settings") != std::wstring::npos) return L"close-settings";
        if (cmdLine.find(L"--exit") != std::wstring::npos) return L"exit";
        if (cmdLine.find(L"--mode-classic") != std::wstring::npos) return L"mode-classic";
        if (cmdLine.find(L"--mode-wallpaper") != std::wstring::npos) return L"mode-wallpaper";
        if (cmdLine.find(L"--mode-vista") != std::wstring::npos) return L"mode-vista";
        if (cmdLine.find(L"--bg-none") != std::wstring::npos) return L"bg-none";
        if (cmdLine.find(L"--bg-windows") != std::wstring::npos) return L"bg-windows";
        auto pos = cmdLine.find(L"--bg-opacity=");
        if (pos != std::wstring::npos) {
            return L"bg-opacity:" + cmdLine.substr(pos + 13);
        }
        return L"";
    };


    // Screensaver modes (/s, /p <HWND>, /c) - handled before the single-instance mutex.
    ScreensaverLaunch scr = ParseScreensaverArgs();
    if (scr.mode == AppRunMode::ScreensaverFull) return RunScreensaverFull(hInst);
    if (scr.mode == AppRunMode::ScreensaverPreview) return RunScreensaverPreview(hInst, scr.previewParent);
    if (scr.mode == AppRunMode::ScreensaverConfigure) return RunScreensaverConfigure(hInst);

    // Headless GPU preview renderer for zero-interruption visual verification:
    // --render-preview=classic|wallpaper|vista|<bgOpacity>|<output.png>
    auto ppos = cmdLine.find(L"--render-preview=");
    if (ppos != std::wstring::npos) {
        std::wstring spec = cmdLine.substr(ppos + 17);
        auto p1 = spec.find(L'|');
        auto p2 = (p1 != std::wstring::npos) ? spec.find(L'|', p1 + 1) : std::wstring::npos;
        if (p1 != std::wstring::npos && p2 != std::wstring::npos) {
            std::wstring modeStr = spec.substr(0, p1);
            float op = (float)_wtof(spec.substr(p1 + 1, p2 - p1 - 1).c_str());
            std::wstring outPath = spec.substr(p2 + 1);
            Settings ps = LoadSettings();
            if (modeStr == L"classic") ps.colorMode = ColorMode::ClassicGreen;
            else if (modeStr == L"wallpaper") ps.colorMode = ColorMode::WallpaperRecreation;
            else if (modeStr == L"vista") ps.colorMode = ColorMode::VistaBlue;
            ps.bgSource = BgSource::WindowsWallpaper;
            ps.bgOpacity = op;
            ps.Clamp();
            MatrixEngine eng;
            if (eng.InitOffscreen(2560, 1440, ps)) {
                for (int i = 0; i < 120; ++i) eng.UpdateAndRender(1.0f / 60.0f);
                eng.SaveOffscreenPNG(outPath);
                return 0;
            }
            return 3;
        }
    }

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\MatrixRainWallpaper_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        std::wstring ipc = parseIpcCmd();
        if (!ipc.empty()) {
            SendIpcToRunningInstance(ipc);
        } else {
            SendIpcToRunningInstance(L"open-settings");
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    Settings settings = LoadSettings();
    WallpaperHost host;
    if (!host.Attach(hInst)) {
        MessageBoxW(nullptr, L"Failed to attach Matrix Rain to Windows desktop layer.",
            L"Matrix Rain Live Wallpaper", MB_ICONERROR);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    MatrixEngine engine;
    if (!engine.Init(host.hwnd, host.width, host.height, settings)) {
        host.Detach();
        MessageBoxW(nullptr, L"Failed to initialize Direct3D 11 / DirectComposition renderer.",
            L"Matrix Rain Live Wallpaper", MB_ICONERROR);
        if (hMutex) CloseHandle(hMutex);
        return 2;
    }

    bool running = true;
    SettingsUI ui;
    ui.Init(hInst, &settings);
    ui.onSettingsChanged = [&](bool forceBgReload) {
        engine.ApplySettings(settings, forceBgReload);
        if (settings.paused) engine.RenderStaticFrame();
    };
    ui.onExitRequested = [&]() {
        running = false;
    };

    // Apply any startup CLI command
    std::wstring startupCmd = parseIpcCmd();
    if (!startupCmd.empty()) {
        ui.HandleIpcCommand(startupCmd);
    }

    using clock = std::chrono::steady_clock;
    auto lastFrame = clock::now();
    auto lastWatchdog = clock::now();
    bool fullscreenPaused = false;

    MSG msg = {};
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        auto now = clock::now();

        // Watchdog every 1.0s: keep z-order locked under SHELLDLL_DefView & check fullscreen games
        if (std::chrono::duration<double>(now - lastWatchdog).count() >= 1.0) {
            lastWatchdog = now;
            host.EnsureAttached(hInst);
            fullscreenPaused = settings.autoPauseFullscreen && WallpaperHost::IsFullscreenAppRunning();
        }

        if (settings.paused || fullscreenPaused) {
            Sleep(50);
            lastFrame = clock::now();
            continue;
        }

        double targetFrameSec = 1.0 / (double)(std::max)(15, settings.fpsCap);
        double elapsed = std::chrono::duration<double>(now - lastFrame).count();
        if (elapsed >= targetFrameSec) {
            lastFrame = now;
            engine.UpdateAndRender((float)elapsed);
        } else {
            DWORD sleepMs = (DWORD)((targetFrameSec - elapsed) * 1000.0);
            if (sleepMs > 1) Sleep(sleepMs - 1);
            else Sleep(1);
        }
    }

    ui.Shutdown();
    host.Detach();
    if (hMutex) CloseHandle(hMutex);
    return 0;
}
