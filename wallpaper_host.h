#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>

#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif

class WallpaperHost {
public:
    enum class Topology {
        None,
        Win11RaisedDesktop,
        ClassicWorkerW
    };

    HWND hwnd = nullptr;
    HWND progman = nullptr;
    HWND defView = nullptr;
    HWND shellWorkerW = nullptr;
    Topology topology = Topology::None;
    int width = 0;
    int height = 0;

    static LRESULT CALLBACK HostWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ERASEBKGND:
            return 1;
        }
        return DefWindowProcW(h, msg, wp, lp);
    }

    bool Attach(HINSTANCE hInst) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = HostWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"MatrixRainWallpaperHost";
        RegisterClassExW(&wc);

        width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        if (width <= 0 || height <= 0) {
            width = GetSystemMetrics(SM_CXSCREEN);
            height = GetSystemMetrics(SM_CYSCREEN);
            vx = 0;
            vy = 0;
        }

        progman = FindWindowW(L"Progman", nullptr);
        if (!progman) return false;

        // Check for Windows 11 24H2 / 25H2 / 26H2 Raised Desktop (WS_EX_NOREDIRECTIONBITMAP on Progman)
        LONG_PTR progmanEx = GetWindowLongPtrW(progman, GWL_EXSTYLE);
        defView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);

        if ((progmanEx & WS_EX_NOREDIRECTIONBITMAP) && defView) {
            topology = Topology::Win11RaisedDesktop;
            shellWorkerW = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);

            // Create directly as a child of Progman with WS_EX_NOREDIRECTIONBITMAP (required for DirectComposition)
            // and WS_EX_TRANSPARENT | WS_EX_NOACTIVATE so clicks pass through to SHELLDLL_DefView.
            DWORD exStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
            DWORD style = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;

            hwnd = CreateWindowExW(
                exStyle,
                L"MatrixRainWallpaperHost",
                L"MatrixRainCanvas",
                style,
                0, 0, width, height,
                progman, nullptr, hInst, nullptr);

            if (!hwnd) return false;

            // Place strictly below SHELLDLL_DefView (desktop icons) and above shell's WorkerW
            SetWindowPos(hwnd, defView, 0, 0, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            if (shellWorkerW) {
                SetWindowPos(shellWorkerW, HWND_BOTTOM, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            return true;
        }

        // Classic Win10 / Win11 <= 23H2 fallback: spawn WorkerW via 0x052C
        DWORD_PTR res = 0;
        SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &res);

        struct FindCtx { HWND workerW = nullptr; } ctx;
        EnumWindows([](HWND top, LPARAM lp) -> BOOL {
            HWND dv = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
            if (dv) {
                auto* c = reinterpret_cast<FindCtx*>(lp);
                c->workerW = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));

        HWND parent = ctx.workerW ? ctx.workerW : progman;
        topology = Topology::ClassicWorkerW;
        shellWorkerW = ctx.workerW;

        hwnd = CreateWindowExW(
            WS_EX_NOREDIRECTIONBITMAP | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
            L"MatrixRainWallpaperHost",
            L"MatrixRainCanvas",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            vx, vy, width, height,
            parent, nullptr, hInst, nullptr);

        return hwnd != nullptr;
    }

    bool EnsureAttached(HINSTANCE hInst) {
        if (!hwnd || !IsWindow(hwnd) || !progman || !IsWindow(progman)) {
            Detach();
            return Attach(hInst);
        }
        if (topology == Topology::Win11RaisedDesktop) {
            defView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
            shellWorkerW = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
            if (defView) {
                // Ensure our window is still directly beneath SHELLDLL_DefView
                HWND next = GetWindow(defView, GW_HWNDNEXT);
                if (next != hwnd) {
                    SetWindowPos(hwnd, defView, 0, 0, width, height,
                        SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
                }
            }
            if (shellWorkerW) {
                SetWindowPos(shellWorkerW, HWND_BOTTOM, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
        return true;
    }

    void Detach() {
        if (hwnd && IsWindow(hwnd)) {
            ShowWindow(hwnd, SW_HIDE);
            SetParent(hwnd, nullptr);
            DestroyWindow(hwnd);
        }
        hwnd = nullptr;
        if (progman && IsWindow(progman)) {
            InvalidateRect(progman, nullptr, TRUE);
            RedrawWindow(progman, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
    }

    static bool IsFullscreenAppRunning() {
        QUERY_USER_NOTIFICATION_STATE quns = QUNS_ACCEPTS_NOTIFICATIONS;
        if (SUCCEEDED(SHQueryUserNotificationState(&quns))) {
            if (quns == QUNS_RUNNING_D3D_FULL_SCREEN || quns == QUNS_PRESENTATION_MODE) {
                return true;
            }
        }
        HWND fg = GetForegroundWindow();
        if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) return false;

        wchar_t cls[128] = {};
        GetClassNameW(fg, cls, 128);
        if (wcscmp(cls, L"Progman") == 0 ||
            wcscmp(cls, L"WorkerW") == 0 ||
            wcscmp(cls, L"Shell_TrayWnd") == 0 ||
            wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
            wcscmp(cls, L"RainmeterMeterWindow") == 0 ||
            wcscmp(cls, L"SideBar_HTMLHostWindow") == 0 ||
            wcscmp(cls, L"MatrixRainSettingsWnd") == 0) {
            return false;
        }

        RECT r = {};
        if (!GetWindowRect(fg, &r)) return false;
        HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi = { sizeof(mi) };
        if (!GetMonitorInfoW(mon, &mi)) return false;

        const RECT& m = mi.rcMonitor;
        // Fullscreen window covering entire monitor (borderless fullscreen or exclusive fullscreen)
        if (r.left <= m.left + 2 && r.top <= m.top + 2 &&
            r.right >= m.right - 2 && r.bottom >= m.bottom - 2) {
            LONG style = GetWindowLongW(fg, GWL_STYLE);
            // Ignore normal maximized desktop windows with caption/thickframe unless they cover the taskbar too
            bool hasCaption = (style & WS_CAPTION) == WS_CAPTION;
            if (!hasCaption || (r.bottom >= m.bottom - 2)) {
                return true;
            }
        }
        return false;
    }
};
