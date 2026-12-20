#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <functional>
#include <string>
#include <vector>
#include <algorithm>

#include "settings.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

constexpr UINT WM_TRAYICON = WM_APP + 101;
constexpr UINT_PTR ID_TRAY_ICON = 1;

enum MenuIds : UINT {
    IDM_SETTINGS = 1001,
    IDM_PAUSE = 1002,
    IDM_MODE_CLASSIC = 1003,
    IDM_MODE_WALLPAPER = 1004,
    IDM_MODE_VISTA = 1005,
    IDM_MODE_CUSTOM = 1006,
    IDM_RELOAD_WP = 1007,
    IDM_EXIT = 1008,
    IDM_STYLE_DEFAULT = 1009,
    IDM_STYLE_MODERN_DEEP = 1010,
    IDM_STYLE_WALLPAPER = 1011,
    IDM_STYLE_VISTA = 1012,
    IDM_USER_PRESET_1 = 1013,
    IDM_USER_PRESET_2 = 1014,
    IDM_USER_PRESET_3 = 1015
};

enum CtrlIds : int {
    IDC_COLOR_MODE = 2001,
    IDC_CUSTOM_COLOR_BTN = 2002,
    IDC_BG_SOURCE = 2003,
    IDC_BROWSE_BG = 2004,
    IDC_BG_PATH_LBL = 2005,
    IDC_SLIDER_BG_OPACITY = 2006,
    IDC_VAL_BG_OPACITY = 2007,
    IDC_SLIDER_DENSITY = 2008,
    IDC_VAL_DENSITY = 2009,
    IDC_SLIDER_SPEED = 2010,
    IDC_VAL_SPEED = 2011,
    IDC_SLIDER_GLYPH = 2012,
    IDC_VAL_GLYPH = 2013,
    IDC_SLIDER_TRAIL = 2014,
    IDC_VAL_TRAIL = 2015,
    IDC_SLIDER_BLOOM = 2016,
    IDC_VAL_BLOOM = 2017,
    IDC_FPS_CAP = 2018,
    IDC_CHK_AUTOPAUSE = 2019,
    IDC_CHK_STARTUP = 2020,
    IDC_BTN_RELOAD_WP = 2021,
    IDC_BTN_RESET = 2022,
    IDC_BTN_CLOSE = 2023,
    IDC_COLOR_SWATCH = 2024,
    IDC_SLIDER_DEPTH = 2025,
    IDC_VAL_DEPTH = 2026,
    IDC_SLIDER_FLICKER = 2027,
    IDC_VAL_FLICKER = 2028,
    // Built-In Styles (read-only)
    IDC_BTN_STYLE_DEFAULT = 2030,
    IDC_BTN_STYLE_MODERN_DEEP = 2031,
    IDC_BTN_STYLE_WALLPAPER = 2032,
    IDC_BTN_STYLE_VISTA = 2033,
    // User Presets (user-saved slots 1-3)
    IDC_BTN_USER_1 = 2034,
    IDC_BTN_USER_2 = 2035,
    IDC_BTN_USER_3 = 2036,
    IDC_BTN_SAVE_1 = 2037,
    IDC_BTN_SAVE_2 = 2038,
    IDC_BTN_SAVE_3 = 2039,
    IDC_PRESET_STATUS = 2040
};

class SettingsUI {
public:
    HWND msgHwnd = nullptr;
    HWND settingsHwnd = nullptr;
    Settings* settings = nullptr;
    std::function<void(bool forceBgReload)> onSettingsChanged;
    std::function<void()> onExitRequested;

    HICON trayIcon = nullptr;
    HFONT fontNormal = nullptr;
    HFONT fontBold = nullptr;
    HFONT fontTitle = nullptr;
    HFONT fontDesc = nullptr;
    HBRUSH darkBgBrush = nullptr;
    HBRUSH darkCtrlBrush = nullptr;
    HBRUSH swatchBrush = nullptr;

    static SettingsUI* instance;

    // createTray = false: settings-only mode used by the screensaver /c configure dialog (no tray icon, no IPC window).
    // quitOnClose = true: closing the Settings window ends the message loop (standalone configure mode).
    bool createTray = true;
    bool quitOnClose = false;

    bool Init(HINSTANCE hInst, Settings* s, bool withTray = true) {
        createTray = withTray;
        hInst_ = hInst;
        settings = s;
        instance = this;

        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
        InitCommonControlsEx(&icc);

        darkBgBrush = CreateSolidBrush(RGB(18, 22, 25));
        darkCtrlBrush = CreateSolidBrush(RGB(28, 34, 39));
        swatchBrush = CreateSolidBrush(settings->customColor);

        dpi_ = QuerySystemDpi();
        CreateFonts();

        trayIcon = CreateMatrixIcon();

        if (createTray) {
        WNDCLASSEXW mwc = {};
        mwc.cbSize = sizeof(mwc);
        mwc.lpfnWndProc = MsgWndProc;
        mwc.hInstance = hInst;
        mwc.lpszClassName = L"MatrixRainTrayMsgWnd";
        RegisterClassExW(&mwc);

        msgHwnd = CreateWindowExW(0, L"MatrixRainTrayMsgWnd", L"MatrixRainWallpaperIPC",
            0, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
        if (!msgHwnd) return false;

        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = msgHwnd;
        nid.uID = ID_TRAY_ICON;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = trayIcon;
        wcscpy_s(nid.szTip, L"Matrix Rain Live Wallpaper");
        Shell_NotifyIconW(NIM_ADD, &nid);
        }

        WNDCLASSEXW swc = {};
        swc.cbSize = sizeof(swc);
        swc.lpfnWndProc = SettingsWndProc;
        swc.hInstance = hInst;
        swc.hIcon = trayIcon;
        swc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        swc.hbrBackground = darkBgBrush;
        swc.lpszClassName = L"MatrixRainSettingsWnd";
        RegisterClassExW(&swc);

        return true;
    }

    void Shutdown() {
        if (settingsHwnd && IsWindow(settingsHwnd)) {
            DestroyWindow(settingsHwnd);
            settingsHwnd = nullptr;
        }
        if (createTray && msgHwnd && IsWindow(msgHwnd)) {
            NOTIFYICONDATAW nid = {};
            nid.cbSize = sizeof(nid);
            nid.hWnd = msgHwnd;
            nid.uID = ID_TRAY_ICON;
            Shell_NotifyIconW(NIM_DELETE, &nid);
            DestroyWindow(msgHwnd);
            msgHwnd = nullptr;
        }
        if (trayIcon) DestroyIcon(trayIcon);
        if (fontNormal) DeleteObject(fontNormal);
        if (fontBold) DeleteObject(fontBold);
        if (fontTitle) DeleteObject(fontTitle);
        if (fontDesc) DeleteObject(fontDesc);
        if (darkBgBrush) DeleteObject(darkBgBrush);
        if (darkCtrlBrush) DeleteObject(darkCtrlBrush);
        if (swatchBrush) DeleteObject(swatchBrush);
    }

    void ShowSettingsWindow() {
        if (!settingsHwnd || !IsWindow(settingsHwnd)) {
            CreateSettingsWindow();
        } else {
            UINT dpi = QueryWindowDpi(settingsHwnd);
            if (dpi != dpi_) {
                dpi_ = dpi;
                RebuildForDpi(nullptr);
            } else {
                LayoutWindow(nullptr);
            }
        }
        SyncControlsFromSettings();
        ShowWindow(settingsHwnd, SW_SHOW);
        SetForegroundWindow(settingsHwnd);
    }

    void HideSettingsWindow() {
        if (settingsHwnd && IsWindow(settingsHwnd)) {
            ShowWindow(settingsHwnd, SW_HIDE);
        }
    }

    void HandleIpcCommand(const std::wstring& cmd) {
        if (cmd == L"open-settings") {
            ShowSettingsWindow();
        } else if (cmd == L"close-settings") {
            HideSettingsWindow();
        } else if (cmd == L"exit") {
            if (onExitRequested) onExitRequested();
        } else if (cmd == L"mode-classic") {
            settings->colorMode = ColorMode::ClassicGreen;
            SaveAndNotify(false);
        } else if (cmd == L"mode-wallpaper") {
            settings->colorMode = ColorMode::WallpaperRecreation;
            SaveAndNotify(true);
        } else if (cmd == L"mode-vista") {
            settings->colorMode = ColorMode::VistaBlue;
            SaveAndNotify(false);
        } else if (cmd.rfind(L"bg-opacity:", 0) == 0) {
            settings->bgOpacity = (float)_wtof(cmd.substr(11).c_str());
            settings->Clamp();
            SaveAndNotify(false);
        } else if (cmd == L"bg-none") {
            settings->bgSource = BgSource::None;
            SaveAndNotify(true);
        } else if (cmd == L"bg-windows") {
            settings->bgSource = BgSource::WindowsWallpaper;
            SaveAndNotify(true);
        }
    }

private:
    HINSTANCE hInst_ = nullptr;
    bool syncing_ = false;

    // ---- Per-monitor DPI scaling (v1.2) ----
    // Layout coordinates are written in 96-DPI (100%) design pixels and converted
    // to physical pixels for the monitor the Settings window is on.
    UINT dpi_ = 96;
    int scrollPos_ = 0;         // current vertical scroll offset (physical px)
    int contentHeight_ = 0;     // scaled height of all content (physical px)
    bool scrollActive_ = false; // true while the vertical scrollbar is shown
    struct ChildLayout { HWND hwnd; RECT base; };
    std::vector<ChildLayout> layout_;

    static constexpr int kDesignClientW = 584;   // 600 px outer window at 96 DPI
    static constexpr int kDesignClientH = 921;   // 960 px outer window at 96 DPI
    static constexpr int kDesignContentH = 800;  // bottom of the Close button (783) + margin
    static constexpr DWORD kSettingsStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    static constexpr DWORD kSettingsExStyle = WS_EX_APPWINDOW;

    int S(int px) const { return MulDiv(px, (int)dpi_, 96); }

    static UINT QuerySystemDpi() {
        UINT d = GetDpiForSystem();
        return d ? d : 96;
    }

    static UINT QueryWindowDpi(HWND h) {
        UINT d = h ? GetDpiForWindow(h) : 0;
        if (!d) d = GetDpiForSystem();
        return d ? d : 96;
    }

    void CreateFonts() {
        if (fontNormal) DeleteObject(fontNormal);
        if (fontBold) DeleteObject(fontBold);
        if (fontTitle) DeleteObject(fontTitle);
        if (fontDesc) DeleteObject(fontDesc);
        fontNormal = CreateFontW(-MulDiv(13, (int)dpi_, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        fontBold = CreateFontW(-MulDiv(13, (int)dpi_, 96), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        fontTitle = CreateFontW(-MulDiv(20, (int)dpi_, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        fontDesc = CreateFontW(-MulDiv(11, (int)dpi_, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    }

    // While the Settings window is scrollable, wheel input over child controls scrolls the window.
    static LRESULT CALLBACK WheelForwardProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
        if (msg == WM_MOUSEWHEEL && instance && instance->scrollActive_ && instance->settingsHwnd) {
            return SendMessageW(instance->settingsHwnd, WM_MOUSEWHEEL, wp, lp);
        }
        if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, WheelForwardProc, 1);
        return DefSubclassProc(h, msg, wp, lp);
    }

    void CaptureLayout() {
        layout_.clear();
        for (HWND c = GetWindow(settingsHwnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            RECT r;
            GetWindowRect(c, &r);
            MapWindowPoints(nullptr, settingsHwnd, (POINT*)&r, 2);
            OffsetRect(&r, 0, scrollPos_);
            layout_.push_back({ c, r });
            SetWindowSubclass(c, WheelForwardProc, 1, 0);
        }
    }

    void DestroyControls() {
        HWND c = GetWindow(settingsHwnd, GW_CHILD);
        while (c) {
            HWND next = GetWindow(c, GW_HWNDNEXT);
            DestroyWindow(c);
            c = next;
        }
        layout_.clear();
        scrollPos_ = 0;
    }

    void ApplyChildPositions() {
        HDWP dwp = BeginDeferWindowPos((int)layout_.size());
        for (const auto& c : layout_) {
            if (!dwp) break;
            dwp = DeferWindowPos(dwp, c.hwnd, nullptr, c.base.left, c.base.top - scrollPos_, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        }
        if (dwp) EndDeferWindowPos(dwp);
        RedrawWindow(settingsHwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }

    void ScrollTo(int pos) {
        RECT cr;
        GetClientRect(settingsHwnd, &cr);
        int page = cr.bottom - cr.top;
        int maxPos = (std::max)(0, contentHeight_ - page);
        if (!scrollActive_) maxPos = 0;
        pos = (std::max)(0, (std::min)(pos, maxPos));
        if (pos != scrollPos_) {
            scrollPos_ = pos;
            ApplyChildPositions();
        }
        SCROLLINFO si = { sizeof(si) };
        si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin = 0;
        si.nMax = (std::max)(contentHeight_, page) - 1;
        si.nPage = (UINT)page;
        si.nPos = scrollPos_;
        SetScrollInfo(settingsHwnd, SB_VERT, &si, TRUE);
    }

    void OnVScroll(int code) {
        SCROLLINFO si = { sizeof(si) };
        si.fMask = SIF_ALL;
        GetScrollInfo(settingsHwnd, SB_VERT, &si);
        int line = S(40);
        int pos = scrollPos_;
        switch (code) {
        case SB_LINEUP: pos -= line; break;
        case SB_LINEDOWN: pos += line; break;
        case SB_PAGEUP: pos -= (int)si.nPage; break;
        case SB_PAGEDOWN: pos += (int)si.nPage; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: pos = si.nTrackPos; break;
        case SB_TOP: pos = 0; break;
        case SB_BOTTOM: pos = contentHeight_; break;
        default: return;
        }
        ScrollTo(pos);
    }

    void OnMouseWheel(int delta) {
        if (!scrollActive_) return;
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        if (lines == 0) return;
        int step = (lines == WHEEL_PAGESCROLL) ? S(300) : (int)lines * S(40);
        ScrollTo(scrollPos_ - MulDiv(delta, step, WHEEL_DELTA));
    }

    // Sizes the Settings window for the current DPI and clamps it to the monitor work area.
    // If the scaled content does not fit, a vertical scrollbar is enabled so every control stays reachable.
    void LayoutWindow(const RECT* suggested) {
        HMONITOR mon = MonitorFromWindow(settingsHwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoW(mon, &mi);
        const RECT& work = mi.rcWork;
        int workW = work.right - work.left;
        int workH = work.bottom - work.top;

        contentHeight_ = S(kDesignContentH);

        RECT wr = { 0, 0, S(kDesignClientW), S(kDesignClientH) };
        AdjustWindowRectExForDpi(&wr, kSettingsStyle, FALSE, kSettingsExStyle, dpi_);
        int wantW = wr.right - wr.left;
        int wantH = wr.bottom - wr.top;
        int nonClientH = wantH - S(kDesignClientH);

        bool needScroll = (wantH > workH) || (contentHeight_ + nonClientH > workH);
        DWORD style = kSettingsStyle | (needScroll ? WS_VSCROLL : 0);

        RECT wr2 = { 0, 0, S(kDesignClientW) + (needScroll ? GetSystemMetricsForDpi(SM_CXVSCROLL, dpi_) : 0), S(kDesignClientH) };
        AdjustWindowRectExForDpi(&wr2, style, FALSE, kSettingsExStyle, dpi_);
        int outerW = (std::min)((int)(wr2.right - wr2.left), workW);
        int outerH = (std::min)(wantH, workH);

        int x, y;
        if (suggested) {
            x = suggested->left;
            y = suggested->top;
        } else {
            RECT cur;
            GetWindowRect(settingsHwnd, &cur);
            if (IsWindowVisible(settingsHwnd)) {
                x = (cur.left + cur.right) / 2 - outerW / 2;
                y = (cur.top + cur.bottom) / 2 - outerH / 2;
            } else {
                x = work.left + (workW - outerW) / 2;
                y = work.top + (workH - outerH) / 2;
            }
        }
        if (x + outerW > work.right) x = work.right - outerW;
        if (y + outerH > work.bottom) y = work.bottom - outerH;
        if (x < work.left) x = work.left;
        if (y < work.top) y = work.top;

        scrollActive_ = needScroll;
        SetWindowLongPtrW(settingsHwnd, GWL_STYLE, (LONG_PTR)style);
        SetWindowPos(settingsHwnd, nullptr, x, y, outerW, outerH,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        ShowScrollBar(settingsHwnd, SB_VERT, needScroll ? TRUE : FALSE);

        // Re-check with the real client height (covers rounding / frame differences).
        RECT cr;
        GetClientRect(settingsHwnd, &cr);
        if (!needScroll && contentHeight_ > cr.bottom - cr.top) {
            needScroll = true;
            scrollActive_ = true;
            style |= WS_VSCROLL;
            SetWindowLongPtrW(settingsHwnd, GWL_STYLE, (LONG_PTR)style);
            int sbw = GetSystemMetricsForDpi(SM_CXVSCROLL, dpi_);
            outerW = (std::min)(outerW + sbw, workW);
            if (x + outerW > work.right) x = work.right - outerW;
            SetWindowPos(settingsHwnd, nullptr, x, y, outerW, outerH,
                SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            ShowScrollBar(settingsHwnd, SB_VERT, TRUE);
        }
        if (!scrollActive_) scrollPos_ = 0;
        ApplyChildPositions();
        ScrollTo(scrollPos_);
    }

    // Rebuilds fonts + controls for the current dpi_ and re-lays out the window.
    void RebuildForDpi(const RECT* suggested) {
        SendMessageW(settingsHwnd, WM_SETREDRAW, FALSE, 0);
        DestroyControls();
        CreateFonts();
        scrollPos_ = 0;
        BuildControls();
        CaptureLayout();
        LayoutWindow(suggested);
        SyncControlsFromSettings();
        SendMessageW(settingsHwnd, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(settingsHwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
    }

    static HICON CreateMatrixIcon() {
        const int sz = 32;
        BITMAPV5HEADER bi = {};
        bi.bV5Size = sizeof(bi);
        bi.bV5Width = sz;
        bi.bV5Height = -sz;
        bi.bV5Planes = 1;
        bi.bV5BitCount = 32;
        bi.bV5Compression = BI_BITFIELDS;
        bi.bV5RedMask = 0x00FF0000;
        bi.bV5GreenMask = 0x0000FF00;
        bi.bV5BlueMask = 0x000000FF;
        bi.bV5AlphaMask = 0xFF000000;

        void* bits = nullptr;
        HDC hdc = GetDC(nullptr);
        HBITMAP colorBmp = CreateDIBSection(hdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HBITMAP maskBmp = CreateBitmap(sz, sz, 1, 1, nullptr);
        ReleaseDC(nullptr, hdc);

        if (bits) {
            uint32_t* px = (uint32_t*)bits;
            for (int y = 0; y < sz; ++y) {
                for (int x = 0; x < sz; ++x) {
                    bool corner = (x < 3 && y < 3) || (x >= sz - 3 && y < 3) || (x < 3 && y >= sz - 3) || (x >= sz - 3 && y >= sz - 3);
                    if (corner) { px[y * sz + x] = 0x00000000; continue; }
                    uint32_t col = 0xFF08120B;
                    if (x == 0 || y == 0 || x == sz - 1 || y == sz - 1) col = 0xFF00AA33;
                    int cols[4] = { 6, 12, 19, 25 };
                    int heads[4] = { 22, 14, 26, 18 };
                    for (int i = 0; i < 4; ++i) {
                        if (abs(x - cols[i]) <= 1 && y <= heads[i] && y >= heads[i] - 14) {
                            int d = heads[i] - y;
                            if (d <= 1) col = 0xFFE8FFF0;
                            else {
                                int g = 255 - d * 15;
                                if (g < 40) g = 40;
                                col = 0xFF000000 | ((uint32_t)(g / 5) << 16) | ((uint32_t)g << 8) | (uint32_t)(g / 4);
                            }
                        }
                    }
                    px[y * sz + x] = col;
                }
            }
        }
        ICONINFO ii = {};
        ii.fIcon = TRUE;
        ii.hbmMask = maskBmp;
        ii.hbmColor = colorBmp;
        HICON icon = CreateIconIndirect(&ii);
        DeleteObject(colorBmp);
        DeleteObject(maskBmp);
        return icon;
    }

    void ApplyBuiltInStyle(BuiltInStyle style, const wchar_t* label) {
        bool keepStart = settings->runAtStartup;
        bool keepAuto = settings->autoPauseFullscreen;
        bool keepPause = settings->paused;
        *settings = Settings::FromBuiltInStyle(style);
        settings->runAtStartup = keepStart;
        settings->autoPauseFullscreen = keepAuto;
        settings->paused = keepPause;
        SaveAndNotify(true);
        if (settingsHwnd) {
            std::wstring msg = std::wstring(L"Loaded Built-In Style: ") + label;
            SetDlgItemTextW(settingsHwnd, IDC_PRESET_STATUS, msg.c_str());
        }
    }

    void SaveAndNotify(bool forceBgReload) {
        SaveSettings(*settings);
        if (onSettingsChanged) onSettingsChanged(forceBgReload);
        if (settingsHwnd && IsWindowVisible(settingsHwnd)) {
            SyncControlsFromSettings();
        }
    }

    void RefreshUserPresetButtonLabels() {
        if (!settingsHwnd) return;
        int ids[3] = { IDC_BTN_USER_1, IDC_BTN_USER_2, IDC_BTN_USER_3 };
        for (int slot = 1; slot <= 3; ++slot) {
            wchar_t lbl[64];
            if (UserPresetExists(slot)) {
                swprintf_s(lbl, L"User %d", slot);
            } else {
                swprintf_s(lbl, L"User %d (Empty)", slot);
            }
            SetDlgItemTextW(settingsHwnd, ids[slot - 1], lbl);
        }
    }

    void PickCustomColor(HWND owner) {
        static COLORREF custColors[16] = {
            RGB(0,255,65), RGB(0,180,255), RGB(255,60,60), RGB(255,190,0),
            RGB(190,80,255), RGB(0,255,210), RGB(255,255,255), RGB(80,255,130)
        };
        CHOOSECOLORW cc = {};
        cc.lStructSize = sizeof(cc);
        cc.hwndOwner = owner;
        cc.rgbResult = settings->customColor;
        cc.lpCustColors = custColors;
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (ChooseColorW(&cc)) {
            settings->customColor = cc.rgbResult;
            settings->colorMode = ColorMode::CustomColor;
            if (swatchBrush) DeleteObject(swatchBrush);
            swatchBrush = CreateSolidBrush(settings->customColor);
            SaveAndNotify(false);
            if (settingsHwnd) InvalidateRect(GetDlgItem(settingsHwnd, IDC_COLOR_SWATCH), nullptr, TRUE);
        }
    }

    void PickCustomBackground(HWND owner) {
        wchar_t file[MAX_PATH * 2] = {};
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.webp)\0*.png;*.jpg;*.jpeg;*.bmp;*.webp\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = _countof(file);
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            settings->customBgPath = file;
            settings->bgSource = BgSource::CustomImage;
            SaveAndNotify(true);
        }
    }

    void ShowTrayMenu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"Settings...");
        AppendMenuW(menu, MF_STRING, IDM_PAUSE, settings->paused ? L"Resume Rain" : L"Pause Rain");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (settings->colorMode == ColorMode::ClassicGreen ? MF_CHECKED : 0),
            IDM_MODE_CLASSIC, L"Color: Classic Movie Green");
        AppendMenuW(menu, MF_STRING | (settings->colorMode == ColorMode::WallpaperRecreation ? MF_CHECKED : 0),
            IDM_MODE_WALLPAPER, L"Color: Wallpaper Recreation");
        AppendMenuW(menu, MF_STRING | (settings->colorMode == ColorMode::VistaBlue ? MF_CHECKED : 0),
            IDM_MODE_VISTA, L"Color: Longhorn / Vista Blue");
        AppendMenuW(menu, MF_STRING | (settings->colorMode == ColorMode::CustomColor ? MF_CHECKED : 0),
            IDM_MODE_CUSTOM, L"Color: Custom...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_STYLE_DEFAULT, L"Built-In: Original 1999");
        AppendMenuW(menu, MF_STRING, IDM_STYLE_MODERN_DEEP, L"Built-In: Modern Deep");
        AppendMenuW(menu, MF_STRING, IDM_STYLE_WALLPAPER, L"Built-In: Wallpaper Recreate");
        AppendMenuW(menu, MF_STRING, IDM_STYLE_VISTA, L"Built-In: Vista Blue");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        for (int slot = 1; slot <= 3; ++slot) {
            bool saved = UserPresetExists(slot);
            wchar_t itemTxt[64];
            swprintf_s(itemTxt, saved ? L"User Preset %d" : L"User Preset %d (Empty)", slot);
            AppendMenuW(menu, MF_STRING | (saved ? 0 : MF_GRAYED), IDM_USER_PRESET_1 + (slot - 1), itemTxt);
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_RELOAD_WP, L"Reload Windows Wallpaper");
        AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Exit");

        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(msgHwnd);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, msgHwnd, nullptr);
        DestroyMenu(menu);
    }

    void CreateSettingsWindowFrame() {
        settingsHwnd = CreateWindowExW(
            kSettingsExStyle,
            L"MatrixRainSettingsWnd",
            L"Matrix Rain Live Wallpaper v1.2 — Settings",
            kSettingsStyle,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
            nullptr, nullptr, hInst_, nullptr);

        dpi_ = QueryWindowDpi(settingsHwnd);
        CreateFonts();
        scrollPos_ = 0;

        BOOL dark = TRUE;
        DwmSetWindowAttribute(settingsHwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    }

    void BuildControls() {

        auto addLabel = [&](const wchar_t* text, int x, int y, int w, int h, int id = -1, HFONT f = nullptr) {
            HWND hw = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
                S(x), S(y), S(w), S(h), settingsHwnd, (HMENU)(INT_PTR)id, hInst_, nullptr);
            SendMessageW(hw, WM_SETFONT, (WPARAM)(f ? f : fontNormal), TRUE);
            return hw;
        };

        auto addBtn = [&](const wchar_t* txt, int x, int by, int bw, int bh, int id, HFONT f = nullptr) {
            HWND b = CreateWindowExW(0, L"BUTTON", txt, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                S(x), S(by), S(bw), S(bh), settingsHwnd, (HMENU)(INT_PTR)id, hInst_, nullptr);
            SendMessageW(b, WM_SETFONT, (WPARAM)(f ? f : fontNormal), TRUE);
            return b;
        };

        auto addSlider = [&](int id, int valId, const wchar_t* label, const wchar_t* desc, int y, int minV, int maxV) {
            addLabel(label, 20, y + 2, 138, 19);
            HWND sl = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                S(162), S(y), S(326), S(22), settingsHwnd, (HMENU)(INT_PTR)id, hInst_, nullptr);
            SendMessageW(sl, TBM_SETRANGE, TRUE, MAKELPARAM(minV, maxV));
            HWND vl = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_RIGHT,
                S(492), S(y + 2), S(76), S(19), settingsHwnd, (HMENU)(INT_PTR)valId, hInst_, nullptr);
            SendMessageW(vl, WM_SETFONT, (WPARAM)fontBold, TRUE);
            addLabel(desc, 162, y + 23, 410, 15, 9100, fontDesc);
        };

        // Header
        addLabel(L"MATRIX RAIN", 22, 14, 260, 28, 9001, fontTitle);
        addLabel(L"1999 Movie-Accurate Live Desktop Wallpaper", 22, 42, 380, 18);

        int y = 66;
        // Built-In Styles (read-only)
        addLabel(L"Built-In Styles", 20, y + 4, 138, 19, -1, fontBold);
        addBtn(L"Original 1999", 162, y, 98, 25, IDC_BTN_STYLE_DEFAULT, fontBold);
        addBtn(L"Modern Deep", 264, y, 96, 25, IDC_BTN_STYLE_MODERN_DEEP);
        addBtn(L"Wallpaper Recreate", 364, y, 122, 25, IDC_BTN_STYLE_WALLPAPER);
        addBtn(L"Vista Blue", 490, y, 78, 25, IDC_BTN_STYLE_VISTA);
        y += 27;
        addLabel(L"One-click built-in looks (read-only; never overwritten by your saves)", 162, y, 410, 15, 9100, fontDesc);

        y += 22;
        // User Presets (user-saved slots 1-3)
        addLabel(L"User Presets", 20, y + 4, 138, 19, -1, fontBold);
        addBtn(L"User 1 (Empty)", 162, y, 132, 25, IDC_BTN_USER_1);
        addBtn(L"User 2 (Empty)", 298, y, 132, 25, IDC_BTN_USER_2);
        addBtn(L"User 3 (Empty)", 434, y, 134, 25, IDC_BTN_USER_3);

        y += 28;
        addLabel(L"Save Current To", 20, y + 3, 138, 19);
        addBtn(L"Save 1", 162, y, 132, 23, IDC_BTN_SAVE_1);
        addBtn(L"Save 2", 298, y, 132, 23, IDC_BTN_SAVE_2);
        addBtn(L"Save 3", 434, y, 134, 23, IDC_BTN_SAVE_3);

        y += 26;
        addLabel(L"Your own custom slots. Adjust sliders below and click Save 1–3.", 162, y, 410, 16, IDC_PRESET_STATUS);

        y += 24;
        // Color Mode
        addLabel(L"Color Mode", 20, y + 3, 138, 19);
        HWND cbMode = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, S(162), S(y), S(286), S(160), settingsHwnd, (HMENU)(INT_PTR)IDC_COLOR_MODE, hInst_, nullptr);
        SendMessageW(cbMode, WM_SETFONT, (WPARAM)fontNormal, TRUE);
        SendMessageW(cbMode, CB_ADDSTRING, 0, (LPARAM)L"Classic Movie Green");
        SendMessageW(cbMode, CB_ADDSTRING, 0, (LPARAM)L"Wallpaper Color Recreation");
        SendMessageW(cbMode, CB_ADDSTRING, 0, (LPARAM)L"Longhorn / Vista Blue");
        SendMessageW(cbMode, CB_ADDSTRING, 0, (LPARAM)L"Custom Color");

        addBtn(L"Pick...", 454, y, 80, 24, IDC_CUSTOM_COLOR_BTN);
        CreateWindowExW(WS_EX_CLIENTEDGE, L"STATIC", L"", WS_CHILD | WS_VISIBLE, S(540), S(y + 1), S(28), S(22), settingsHwnd, (HMENU)(INT_PTR)IDC_COLOR_SWATCH, hInst_, nullptr);
        y += 26;
        addLabel(L"Choose classic green, live wallpaper-color painting, Vista blue, or any color", 162, y, 410, 15, 9100, fontDesc);

        y += 22;
        // Background Source
        addLabel(L"Background", 20, y + 3, 138, 19);
        HWND cbBg = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, S(162), S(y), S(286), S(140), settingsHwnd, (HMENU)(INT_PTR)IDC_BG_SOURCE, hInst_, nullptr);
        SendMessageW(cbBg, WM_SETFONT, (WPARAM)fontNormal, TRUE);
        SendMessageW(cbBg, CB_ADDSTRING, 0, (LPARAM)L"None (Pure Black)");
        SendMessageW(cbBg, CB_ADDSTRING, 0, (LPARAM)L"Current Windows Wallpaper");
        SendMessageW(cbBg, CB_ADDSTRING, 0, (LPARAM)L"Custom Image");

        addBtn(L"Browse...", 454, y, 114, 24, IDC_BROWSE_BG);
        y += 26;
        addLabel(L"Image: (Current Windows Wallpaper) — pick None, Windows wallpaper, or any image", 162, y, 410, 15, IDC_BG_PATH_LBL, fontDesc);

        y += 24;
        // Expanded Sliders with concise 1-line descriptions
        addSlider(IDC_SLIDER_BG_OPACITY, IDC_VAL_BG_OPACITY, L"Background Opacity", L"How visible your wallpaper or custom image is behind the falling code", y, 0, 100);
        y += 42;
        addSlider(IDC_SLIDER_DENSITY, IDC_VAL_DENSITY, L"Rain Density", L"How many columns fall across the screen (over 100% adds dense overlap)", y, 10, 200);
        y += 42;
        addSlider(IDC_SLIDER_SPEED, IDC_VAL_SPEED, L"Fall Speed", L"How fast code streams drop (0.10x ultra-slow to 4.00x blazing fast)", y, 10, 400);
        y += 42;
        addSlider(IDC_SLIDER_GLYPH, IDC_VAL_GLYPH, L"Glyph Size", L"Base character height in pixels (8px micro-code to 56px giant katakana)", y, 8, 56);
        y += 42;
        addSlider(IDC_SLIDER_TRAIL, IDC_VAL_TRAIL, L"Trail Length", L"How many glowing characters trail behind each falling leading glyph", y, 4, 100);
        y += 42;
        addSlider(IDC_SLIDER_DEPTH, IDC_VAL_DEPTH, L"Depth Layers", L"Number of parallax 3D planes from distant background to close foreground", y, 1, 12);
        y += 42;
        addSlider(IDC_SLIDER_BLOOM, IDC_VAL_BLOOM, L"Phosphor Bloom", L"CRT phosphor glow halo around bright heads and upper trails", y, 0, 200);
        y += 42;
        addSlider(IDC_SLIDER_FLICKER, IDC_VAL_FLICKER, L"Glyph Flicker", L"How often characters shimmer and mutate in place (0% freezes glyphs)", y, 0, 300);

        y += 46;
        addLabel(L"FPS Cap", 20, y + 3, 138, 19);
        HWND cbFps = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, S(162), S(y), S(118), S(160), settingsHwnd, (HMENU)(INT_PTR)IDC_FPS_CAP, hInst_, nullptr);
        SendMessageW(cbFps, WM_SETFONT, (WPARAM)fontNormal, TRUE);
        SendMessageW(cbFps, CB_ADDSTRING, 0, (LPARAM)L"30 FPS");
        SendMessageW(cbFps, CB_ADDSTRING, 0, (LPARAM)L"60 FPS");
        SendMessageW(cbFps, CB_ADDSTRING, 0, (LPARAM)L"90 FPS");
        SendMessageW(cbFps, CB_ADDSTRING, 0, (LPARAM)L"120 FPS");
        SendMessageW(cbFps, CB_ADDSTRING, 0, (LPARAM)L"144 FPS");
        addLabel(L"Frame rate limit (60 FPS is ideal; 120/144 for high-Hz)", 288, y + 5, 286, 15, 9100, fontDesc);

        y += 34;
        HWND chkAuto = CreateWindowExW(0, L"BUTTON", L"Auto-pause when fullscreen app or game is running", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, S(20), S(y), S(420), S(20), settingsHwnd, (HMENU)(INT_PTR)IDC_CHK_AUTOPAUSE, hInst_, nullptr);
        SendMessageW(chkAuto, WM_SETFONT, (WPARAM)fontNormal, TRUE);
        y += 20;
        addLabel(L"Pauses rendering at 0% GPU/CPU during fullscreen games or videos", 40, y, 460, 15, 9100, fontDesc);

        y += 22;
        HWND chkStart = CreateWindowExW(0, L"BUTTON", L"Run automatically at Windows startup", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, S(20), S(y), S(360), S(20), settingsHwnd, (HMENU)(INT_PTR)IDC_CHK_STARTUP, hInst_, nullptr);
        SendMessageW(chkStart, WM_SETFONT, (WPARAM)fontNormal, TRUE);
        y += 20;
        addLabel(L"Starts silently in the system tray when you sign in to Windows", 40, y, 460, 15, 9100, fontDesc);

        y += 28;
        addBtn(L"Reload Wallpaper", 20, y, 136, 28, IDC_BTN_RELOAD_WP);
        addBtn(L"Reset Original 1999", 164, y, 148, 28, IDC_BTN_RESET);
        addBtn(L"Close", 473, y, 95, 28, IDC_BTN_CLOSE, fontBold);
    }

    void CreateSettingsWindow() {
        CreateSettingsWindowFrame();
        BuildControls();
        CaptureLayout();
        LayoutWindow(nullptr);
    }

    void SyncControlsFromSettings() {
        if (!settingsHwnd) return;
        syncing_ = true;

        RefreshUserPresetButtonLabels();

        SendDlgItemMessageW(settingsHwnd, IDC_COLOR_MODE, CB_SETCURSEL, (WPARAM)settings->colorMode, 0);
        SendDlgItemMessageW(settingsHwnd, IDC_BG_SOURCE, CB_SETCURSEL, (WPARAM)settings->bgSource, 0);

        std::wstring bgText = L"Image: None";
        if (settings->bgSource == BgSource::WindowsWallpaper) {
            bgText = L"Image: Current Windows Wallpaper";
        } else if (settings->bgSource == BgSource::CustomImage) {
            auto pos = settings->customBgPath.find_last_of(L"\\/");
            std::wstring name = (pos == std::wstring::npos) ? settings->customBgPath : settings->customBgPath.substr(pos + 1);
            bgText = name.empty() ? L"Image: (Click Browse to choose)" : (L"Image: " + name);
        }
        SetDlgItemTextW(settingsHwnd, IDC_BG_PATH_LBL, bgText.c_str());

        auto setSl = [&](int slId, int valId, int pos, const wchar_t* fmt) {
            SendDlgItemMessageW(settingsHwnd, slId, TBM_SETPOS, TRUE, pos);
            SetDlgItemTextW(settingsHwnd, valId, fmt);
        };
        wchar_t buf[64];
        swprintf_s(buf, L"%d%%", (int)roundf(settings->bgOpacity * 100.0f));
        setSl(IDC_SLIDER_BG_OPACITY, IDC_VAL_BG_OPACITY, (int)roundf(settings->bgOpacity * 100.0f), buf);

        swprintf_s(buf, L"%d%%", (int)roundf(settings->density * 100.0f));
        setSl(IDC_SLIDER_DENSITY, IDC_VAL_DENSITY, (int)roundf(settings->density * 100.0f), buf);

        swprintf_s(buf, L"%.2fx", settings->speed);
        setSl(IDC_SLIDER_SPEED, IDC_VAL_SPEED, (int)roundf(settings->speed * 100.0f), buf);

        swprintf_s(buf, L"%d px", settings->glyphSize);
        setSl(IDC_SLIDER_GLYPH, IDC_VAL_GLYPH, settings->glyphSize, buf);

        swprintf_s(buf, L"%d", settings->trailLength);
        setSl(IDC_SLIDER_TRAIL, IDC_VAL_TRAIL, settings->trailLength, buf);

        swprintf_s(buf, L"%d %s", settings->depthLayers, settings->depthLayers == 1 ? L"layer" : L"layers");
        setSl(IDC_SLIDER_DEPTH, IDC_VAL_DEPTH, settings->depthLayers, buf);

        swprintf_s(buf, L"%d%%", (int)roundf(settings->bloom * 100.0f));
        setSl(IDC_SLIDER_BLOOM, IDC_VAL_BLOOM, (int)roundf(settings->bloom * 100.0f), buf);

        swprintf_s(buf, L"%d%%", (int)roundf(settings->mutationRate * 100.0f));
        setSl(IDC_SLIDER_FLICKER, IDC_VAL_FLICKER, (int)roundf(settings->mutationRate * 100.0f), buf);

        int fpsIdx = 1;
        if (settings->fpsCap == 30) fpsIdx = 0;
        else if (settings->fpsCap == 60) fpsIdx = 1;
        else if (settings->fpsCap == 90) fpsIdx = 2;
        else if (settings->fpsCap == 120) fpsIdx = 3;
        else if (settings->fpsCap == 144) fpsIdx = 4;
        SendDlgItemMessageW(settingsHwnd, IDC_FPS_CAP, CB_SETCURSEL, fpsIdx, 0);

        CheckDlgButton(settingsHwnd, IDC_CHK_AUTOPAUSE, settings->autoPauseFullscreen ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, IDC_CHK_STARTUP, settings->runAtStartup ? BST_CHECKED : BST_UNCHECKED);

        if (swatchBrush) DeleteObject(swatchBrush);
        swatchBrush = CreateSolidBrush(settings->customColor);
        InvalidateRect(GetDlgItem(settingsHwnd, IDC_COLOR_SWATCH), nullptr, TRUE);

        syncing_ = false;
    }

    static LRESULT CALLBACK MsgWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_TRAYICON && instance) {
            if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                instance->ShowTrayMenu();
            } else if (lp == WM_LBUTTONDBLCLK || lp == WM_LBUTTONUP) {
                instance->ShowSettingsWindow();
            }
            return 0;
        }
        if (msg == WM_COMMAND && instance) {
            switch (LOWORD(wp)) {
            case IDM_SETTINGS: instance->ShowSettingsWindow(); break;
            case IDM_PAUSE: instance->settings->paused = !instance->settings->paused; break;
            case IDM_MODE_CLASSIC:
                instance->settings->colorMode = ColorMode::ClassicGreen;
                instance->SaveAndNotify(false);
                break;
            case IDM_MODE_WALLPAPER:
                instance->settings->colorMode = ColorMode::WallpaperRecreation;
                instance->SaveAndNotify(true);
                break;
            case IDM_MODE_VISTA:
                instance->settings->colorMode = ColorMode::VistaBlue;
                instance->SaveAndNotify(false);
                break;
            case IDM_MODE_CUSTOM:
                instance->PickCustomColor(instance->settingsHwnd ? instance->settingsHwnd : h);
                break;
            case IDM_STYLE_DEFAULT:
                instance->ApplyBuiltInStyle(BuiltInStyle::Original1999, L"Original 1999");
                break;
            case IDM_STYLE_MODERN_DEEP:
                instance->ApplyBuiltInStyle(BuiltInStyle::ModernDeep, L"Modern Deep");
                break;
            case IDM_STYLE_WALLPAPER:
                instance->ApplyBuiltInStyle(BuiltInStyle::WallpaperRecreate, L"Wallpaper Recreate");
                break;
            case IDM_STYLE_VISTA:
                instance->ApplyBuiltInStyle(BuiltInStyle::VistaBlue, L"Vista Blue");
                break;
            case IDM_USER_PRESET_1:
            case IDM_USER_PRESET_2:
            case IDM_USER_PRESET_3: {
                int slot = (LOWORD(wp) - IDM_USER_PRESET_1) + 1;
                if (LoadUserPreset(slot, *instance->settings)) {
                    instance->SaveAndNotify(true);
                    if (instance->settingsHwnd) {
                        wchar_t stBuf[64];
                        swprintf_s(stBuf, L"Loaded User Preset %d", slot);
                        SetDlgItemTextW(instance->settingsHwnd, IDC_PRESET_STATUS, stBuf);
                    }
                }
                break;
            }
            case IDM_RELOAD_WP:
                instance->SaveAndNotify(true);
                break;
            case IDM_EXIT:
                if (instance->onExitRequested) instance->onExitRequested();
                break;
            }
            return 0;
        }
        if (msg == WM_COPYDATA && instance) {
            auto* cds = reinterpret_cast<COPYDATASTRUCT*>(lp);
            if (cds && cds->dwData == 0x4D545258 && cds->lpData && cds->cbData >= 2) {
                std::wstring cmd(reinterpret_cast<const wchar_t*>(cds->lpData), cds->cbData / sizeof(wchar_t));
                while (!cmd.empty() && cmd.back() == L'\0') cmd.pop_back();
                instance->HandleIpcCommand(cmd);
                return 1;
            }
        }
        return DefWindowProcW(h, msg, wp, lp);
    }

    static LRESULT CALLBACK SettingsWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        if (!instance) return DefWindowProcW(h, msg, wp, lp);
        switch (msg) {
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            HWND ctrl = (HWND)lp;
            if (GetDlgCtrlID(ctrl) == IDC_COLOR_SWATCH) {
                return (LRESULT)instance->swatchBrush;
            }
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, RGB(18, 22, 25));
            if (GetDlgCtrlID(ctrl) == 9001) {
                SetTextColor(hdc, RGB(50, 255, 115));
            } else if (GetDlgCtrlID(ctrl) == IDC_PRESET_STATUS) {
                SetTextColor(hdc, RGB(120, 235, 155));
            } else if (GetDlgCtrlID(ctrl) == 9100 || GetDlgCtrlID(ctrl) == IDC_BG_PATH_LBL) {
                SetTextColor(hdc, RGB(132, 148, 158));
            } else {
                SetTextColor(hdc, RGB(224, 232, 236));
            }
            return (LRESULT)instance->darkBgBrush;
        }
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, RGB(18, 22, 25));
            SetTextColor(hdc, RGB(224, 232, 236));
            return (LRESULT)instance->darkBgBrush;
        }
        case WM_HSCROLL: {
            if (instance->syncing_) return 0;
            HWND sl = (HWND)lp;
            int id = GetDlgCtrlID(sl);
            int pos = (int)SendMessageW(sl, TBM_GETPOS, 0, 0);
            wchar_t buf[64];
            if (id == IDC_SLIDER_BG_OPACITY) {
                instance->settings->bgOpacity = pos / 100.0f;
                swprintf_s(buf, L"%d%%", pos);
                SetDlgItemTextW(h, IDC_VAL_BG_OPACITY, buf);
            } else if (id == IDC_SLIDER_DENSITY) {
                instance->settings->density = pos / 100.0f;
                swprintf_s(buf, L"%d%%", pos);
                SetDlgItemTextW(h, IDC_VAL_DENSITY, buf);
            } else if (id == IDC_SLIDER_SPEED) {
                instance->settings->speed = pos / 100.0f;
                swprintf_s(buf, L"%.2fx", instance->settings->speed);
                SetDlgItemTextW(h, IDC_VAL_SPEED, buf);
            } else if (id == IDC_SLIDER_GLYPH) {
                instance->settings->glyphSize = pos;
                swprintf_s(buf, L"%d px", pos);
                SetDlgItemTextW(h, IDC_VAL_GLYPH, buf);
            } else if (id == IDC_SLIDER_TRAIL) {
                instance->settings->trailLength = pos;
                swprintf_s(buf, L"%d", pos);
                SetDlgItemTextW(h, IDC_VAL_TRAIL, buf);
            } else if (id == IDC_SLIDER_DEPTH) {
                instance->settings->depthLayers = pos;
                swprintf_s(buf, L"%d %s", pos, pos == 1 ? L"layer" : L"layers");
                SetDlgItemTextW(h, IDC_VAL_DEPTH, buf);
            } else if (id == IDC_SLIDER_BLOOM) {
                instance->settings->bloom = pos / 100.0f;
                swprintf_s(buf, L"%d%%", pos);
                SetDlgItemTextW(h, IDC_VAL_BLOOM, buf);
            } else if (id == IDC_SLIDER_FLICKER) {
                instance->settings->mutationRate = pos / 100.0f;
                swprintf_s(buf, L"%d%%", pos);
                SetDlgItemTextW(h, IDC_VAL_FLICKER, buf);
            }
            instance->settings->Clamp();
            SaveSettings(*instance->settings);
            if (instance->onSettingsChanged) instance->onSettingsChanged(false);
            return 0;
        }
        case WM_COMMAND: {
            if (instance->syncing_) return 0;
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == IDC_COLOR_MODE && code == CBN_SELCHANGE) {
                int sel = (int)SendDlgItemMessageW(h, IDC_COLOR_MODE, CB_GETCURSEL, 0, 0);
                instance->settings->colorMode = (ColorMode)sel;
                instance->SaveAndNotify(sel == (int)ColorMode::WallpaperRecreation);
            } else if (id == IDC_CUSTOM_COLOR_BTN) {
                instance->PickCustomColor(h);
            } else if (id == IDC_BG_SOURCE && code == CBN_SELCHANGE) {
                int sel = (int)SendDlgItemMessageW(h, IDC_BG_SOURCE, CB_GETCURSEL, 0, 0);
                instance->settings->bgSource = (BgSource)sel;
                instance->SaveAndNotify(true);
            } else if (id == IDC_BROWSE_BG) {
                instance->PickCustomBackground(h);
            } else if (id == IDC_FPS_CAP && code == CBN_SELCHANGE) {
                int sel = (int)SendDlgItemMessageW(h, IDC_FPS_CAP, CB_GETCURSEL, 0, 0);
                int caps[5] = { 30, 60, 90, 120, 144 };
                if (sel >= 0 && sel < 5) instance->settings->fpsCap = caps[sel];
                instance->SaveAndNotify(false);
            } else if (id == IDC_CHK_AUTOPAUSE) {
                instance->settings->autoPauseFullscreen = (IsDlgButtonChecked(h, IDC_CHK_AUTOPAUSE) == BST_CHECKED);
                instance->SaveAndNotify(false);
            } else if (id == IDC_CHK_STARTUP) {
                bool on = (IsDlgButtonChecked(h, IDC_CHK_STARTUP) == BST_CHECKED);
                instance->settings->runAtStartup = on;
                SetRunAtStartup(on);
            } else if (id == IDC_BTN_RELOAD_WP) {
                instance->SaveAndNotify(true);
            } else if (id == IDC_BTN_STYLE_DEFAULT || id == IDC_BTN_RESET) {
                instance->ApplyBuiltInStyle(BuiltInStyle::Original1999, L"Original 1999");
            } else if (id == IDC_BTN_STYLE_MODERN_DEEP) {
                instance->ApplyBuiltInStyle(BuiltInStyle::ModernDeep, L"Modern Deep");
            } else if (id == IDC_BTN_STYLE_WALLPAPER) {
                instance->ApplyBuiltInStyle(BuiltInStyle::WallpaperRecreate, L"Wallpaper Recreate");
            } else if (id == IDC_BTN_STYLE_VISTA) {
                instance->ApplyBuiltInStyle(BuiltInStyle::VistaBlue, L"Vista Blue");
            } else if (id == IDC_BTN_USER_1 || id == IDC_BTN_USER_2 || id == IDC_BTN_USER_3) {
                int slot = (id - IDC_BTN_USER_1) + 1;
                if (LoadUserPreset(slot, *instance->settings)) {
                    instance->SaveAndNotify(true);
                    wchar_t stBuf[96];
                    swprintf_s(stBuf, L"Loaded User Preset %d", slot);
                    SetDlgItemTextW(h, IDC_PRESET_STATUS, stBuf);
                } else {
                    wchar_t stBuf[96];
                    swprintf_s(stBuf, L"User Preset %d is empty — adjust sliders and click Save %d.", slot, slot);
                    SetDlgItemTextW(h, IDC_PRESET_STATUS, stBuf);
                }
            } else if (id == IDC_BTN_SAVE_1 || id == IDC_BTN_SAVE_2 || id == IDC_BTN_SAVE_3) {
                int slot = (id - IDC_BTN_SAVE_1) + 1;
                SaveUserPreset(slot, *instance->settings);
                instance->RefreshUserPresetButtonLabels();
                wchar_t stBuf[96];
                swprintf_s(stBuf, L"Saved current settings to User Preset %d!", slot);
                SetDlgItemTextW(h, IDC_PRESET_STATUS, stBuf);
            } else if (id == IDC_BTN_CLOSE) {
                if (instance->quitOnClose) DestroyWindow(h);
                else ShowWindow(h, SW_HIDE);
            }
            return 0;
        }
        case WM_DPICHANGED: {
            instance->dpi_ = LOWORD(wp) ? LOWORD(wp) : QueryWindowDpi(h);
            instance->RebuildForDpi(reinterpret_cast<const RECT*>(lp));
            return 0;
        }
        case WM_VSCROLL:
            // Trackbars (sliders) are horizontal and send WM_HSCROLL; WM_VSCROLL comes from the window scrollbar.
            if (lp == 0) instance->OnVScroll(LOWORD(wp));
            return 0;
        case WM_MOUSEWHEEL:
            instance->OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wp));
            return 0;
        case WM_CLOSE:
            if (instance && instance->quitOnClose) DestroyWindow(h);
            else ShowWindow(h, SW_HIDE);
            return 0;
        case WM_DESTROY:
            if (instance && instance->quitOnClose) {
                instance->settingsHwnd = nullptr;
                PostQuitMessage(0);
            }
            return 0;
        }
        return DefWindowProcW(h, msg, wp, lp);
    }
};

inline SettingsUI* SettingsUI::instance = nullptr;
