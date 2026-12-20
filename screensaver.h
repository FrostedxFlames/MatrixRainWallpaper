#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <chrono>
#include <string>
#include <cwctype>

#include "settings.h"
#include "matrix_engine.h"
#include "settings_ui.h"

// ---------------------------------------------------------------------------
// Native Windows screensaver support (v1.1).
// The same binary runs as MatrixRainWallpaper.exe (live wallpaper) or as
// MatrixRainWallpaper.scr (screensaver). Standard screensaver switches:
//   /s            full-screen screensaver
//   /p <HWND>     mini preview inside the Screen Saver Settings dialog
//   /c[:<HWND>]   configure (opens the Settings window)
// None of these modes take the live wallpaper's single-instance mutex, so the
// screensaver works while MatrixRainWallpaper.exe is running.
// ---------------------------------------------------------------------------

enum class AppRunMode {
    Wallpaper,
    ScreensaverFull,
    ScreensaverPreview,
    ScreensaverConfigure
};

struct ScreensaverLaunch {
    AppRunMode mode = AppRunMode::Wallpaper;
    HWND previewParent = nullptr;
};

inline bool ModuleNameEndsWithScr() {
    std::wstring path = GetExePath();
    if (path.size() < 4) return false;
    return _wcsicmp(path.c_str() + path.size() - 4, L".scr") == 0;
}

inline HWND ParseHwndValue(const std::wstring& text) {
    if (text.empty()) return nullptr;
    unsigned long long v = _wcstoui64(text.c_str(), nullptr, 10);
    return (HWND)(UINT_PTR)v;
}

inline ScreensaverLaunch ParseScreensaverArgs() {
    ScreensaverLaunch out;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool sawSwitch = false;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a.size() < 2 || (a[0] != L'/' && a[0] != L'-')) continue;
            wchar_t flag = (wchar_t)towlower(a[1]);
            std::wstring value;
            if (a.size() > 2 && a[2] == L':') value = a.substr(3);
            bool takesNext = (a.size() == 2);

            if (flag == L's' && a.size() == 2) {
                out.mode = AppRunMode::ScreensaverFull;
                sawSwitch = true;
            } else if (flag == L'p') {
                if (value.empty() && takesNext && i + 1 < argc) value = argv[++i];
                out.mode = AppRunMode::ScreensaverPreview;
                out.previewParent = ParseHwndValue(value);
                sawSwitch = true;
            } else if (flag == L'c') {
                out.mode = AppRunMode::ScreensaverConfigure;
                sawSwitch = true;
            } else if (flag == L'a') {
                // Legacy password-change switch: no password support, just open configure.
                out.mode = AppRunMode::ScreensaverConfigure;
                sawSwitch = true;
            }
            if (sawSwitch && out.mode == AppRunMode::ScreensaverFull) break;
        }
        LocalFree(argv);
    }
    if (!sawSwitch && ModuleNameEndsWithScr()) {
        out.mode = AppRunMode::ScreensaverConfigure;
    }
    return out;
}

struct ScreensaverWindowState {
    bool preview = false;
    bool quit = false;
    HWND parent = nullptr;
    POINT mouseAnchor = {};
    bool haveMouseAnchor = false;
    std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();
    MatrixEngine* engine = nullptr;
};

inline void HideCursorFully() {
    while (ShowCursor(FALSE) >= 0) {}
}

inline void RestoreCursorFully() {
    while (ShowCursor(TRUE) < 0) {}
}

inline LRESULT CALLBACK ScreensaverWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    ScreensaverWindowState* st = reinterpret_cast<ScreensaverWindowState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    switch (msg) {
    case WM_NCCREATE: {
        CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        break;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE:
        if (st && st->engine) {
            RECT rc;
            GetClientRect(h, &rc);
            st->engine->Resize(rc.right - rc.left, rc.bottom - rc.top);
        }
        return 0;
    case WM_SETCURSOR:
        if (st && !st->preview) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    }

    if (st && !st->preview) {
        switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            st->quit = true;
            return 0;
        case WM_MOUSEMOVE: {
            POINT p;
            GetCursorPos(&p);
            double sinceStart = std::chrono::duration<double>(std::chrono::steady_clock::now() - st->startTime).count();
            if (!st->haveMouseAnchor || sinceStart < 0.5) {
                st->mouseAnchor = p;
                st->haveMouseAnchor = true;
            } else if (abs(p.x - st->mouseAnchor.x) > 8 || abs(p.y - st->mouseAnchor.y) > 8) {
                st->quit = true;
            }
            return 0;
        }
        case WM_ACTIVATE:
            // Another window took focus (e.g. Ctrl+Alt+Del): end the screensaver.
            if (LOWORD(wp) == WA_INACTIVE) st->quit = true;
            return 0;
        }
    }

    if (msg == WM_CLOSE) {
        if (st) st->quit = true;
        DestroyWindow(h);
        return 0;
    }
    if (msg == WM_DESTROY) {
        if (st) st->quit = true;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

inline void RegisterScreensaverClass(HINSTANCE hInst) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ScreensaverWndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"MatrixRainScreensaverWnd";
    wc.style = CS_OWNDC;
    RegisterClassExW(&wc);
}

inline int RunScreensaverFull(HINSTANCE hInst) {
    Settings settings = LoadSettings();
    settings.paused = false;

    RegisterScreensaverClass(hInst);

    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) {
        vx = 0; vy = 0;
        vw = GetSystemMetrics(SM_CXSCREEN);
        vh = GetSystemMetrics(SM_CYSCREEN);
    }

    ScreensaverWindowState st;
    st.preview = false;
    st.startTime = std::chrono::steady_clock::now();

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"MatrixRainScreensaverWnd",
        L"Matrix Rain Screensaver",
        WS_POPUP | WS_VISIBLE,
        vx, vy, vw, vh,
        nullptr, nullptr, hInst, &st);
    if (!hwnd) return 1;

    SetWindowPos(hwnd, HWND_TOPMOST, vx, vy, vw, vh, SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    HideCursorFully();

    MatrixEngine engine;
    if (!engine.Init(hwnd, vw, vh, settings)) {
        RestoreCursorFully();
        DestroyWindow(hwnd);
        return 2;
    }
    st.engine = &engine;

    using clock = std::chrono::steady_clock;
    auto lastFrame = clock::now();
    MSG msg = {};
    while (!st.quit) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { st.quit = true; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (st.quit) break;
        if (!IsWindow(hwnd)) break;

        auto now = clock::now();
        // Screensaver ignores the fullscreen-app auto-pause: it always animates.
        double targetFrameSec = 1.0 / (double)(std::max)(15, settings.fpsCap);
        double elapsed = std::chrono::duration<double>(now - lastFrame).count();
        if (elapsed >= targetFrameSec) {
            lastFrame = now;
            engine.UpdateAndRender((float)elapsed);
        } else {
            DWORD sleepMs = (DWORD)((targetFrameSec - elapsed) * 1000.0);
            Sleep(sleepMs > 1 ? sleepMs - 1 : 1);
        }
    }

    st.engine = nullptr;
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    RestoreCursorFully();
    return 0;
}

inline int RunScreensaverPreview(HINSTANCE hInst, HWND parent) {
    if (!parent || !IsWindow(parent)) return 0;

    Settings settings = LoadSettings();
    settings.paused = false;

    RegisterScreensaverClass(hInst);

    RECT rc = {};
    GetClientRect(parent, &rc);
    int w = (std::max)(1L, rc.right - rc.left);
    int h = (std::max)(1L, rc.bottom - rc.top);

    ScreensaverWindowState st;
    st.preview = true;
    st.parent = parent;

    HWND hwnd = CreateWindowExW(
        0,
        L"MatrixRainScreensaverWnd",
        L"Matrix Rain Screensaver Preview",
        WS_CHILD | WS_VISIBLE,
        0, 0, w, h,
        parent, nullptr, hInst, &st);
    if (!hwnd) return 1;

    MatrixEngine engine;
    if (!engine.Init(hwnd, w, h, settings)) {
        DestroyWindow(hwnd);
        return 2;
    }
    st.engine = &engine;

    using clock = std::chrono::steady_clock;
    auto lastFrame = clock::now();
    const double targetFrameSec = 1.0 / 30.0;
    MSG msg = {};
    while (!st.quit) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { st.quit = true; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (st.quit) break;
        if (!IsWindow(hwnd) || !IsWindow(parent)) break;

        auto now = clock::now();
        double elapsed = std::chrono::duration<double>(now - lastFrame).count();
        if (elapsed >= targetFrameSec) {
            lastFrame = now;
            engine.UpdateAndRender((float)elapsed);
        } else {
            Sleep(2);
        }
    }

    st.engine = nullptr;
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    return 0;
}

inline int RunScreensaverConfigure(HINSTANCE hInst) {
    // If the live wallpaper is running, let it show its own Settings window so
    // changes apply to the desktop immediately.
    HWND running = FindWindowW(L"MatrixRainTrayMsgWnd", L"MatrixRainWallpaperIPC");
    if (running) {
        COPYDATASTRUCT cds = {};
        std::wstring cmd = L"open-settings";
        cds.dwData = 0x4D545258;
        cds.cbData = (DWORD)((cmd.size() + 1) * sizeof(wchar_t));
        cds.lpData = (PVOID)cmd.c_str();
        SendMessageTimeoutW(running, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 2000, nullptr);
        return 0;
    }

    Settings settings = LoadSettings();
    SettingsUI ui;
    ui.quitOnClose = true;
    if (!ui.Init(hInst, &settings, false)) return 1;
    ui.ShowSettingsWindow();

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    SaveSettings(settings);
    ui.Shutdown();
    return 0;
}
