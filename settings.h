#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>

enum class ColorMode : int {
    ClassicGreen = 0,
    WallpaperRecreation = 1,
    VistaBlue = 2,
    CustomColor = 3
};

enum class BgSource : int {
    None = 0,
    WindowsWallpaper = 1,
    CustomImage = 2
};

enum class BuiltInStyle : int {
    Original1999 = 0,
    ModernDeep = 1,
    WallpaperRecreate = 2,
    VistaBlue = 3
};

struct Settings {
    ColorMode colorMode = ColorMode::ClassicGreen;
    BgSource bgSource = BgSource::WindowsWallpaper;
    std::wstring customBgPath;
    float bgOpacity = 0.22f;       // 0.00 - 1.00 (0% - 100%)
    float density = 0.78f;         // 0.10 - 2.00 (10% - 200%)
    float speed = 1.00f;           // 0.10 - 4.00 (0.10x - 4.00x)
    int glyphSize = 20;            // 8 - 56 px
    int trailLength = 32;          // 4 - 100 glyphs
    int depthLayers = 5;           // 1 - 12 parallax depth planes
    float bloom = 0.65f;           // 0.00 - 2.00 (0% - 200%)
    float mutationRate = 1.00f;    // 0.00 - 3.00 (0% - 300% glyph flicker)
    int fpsCap = 60;               // 30, 60, 90, 120, 144
    COLORREF customColor = RGB(0, 255, 65);
    bool autoPauseFullscreen = true;
    bool runAtStartup = false;
    bool paused = false;

    static Settings MovieAccurateDefault() {
        // Tuned to the 1999 Matrix opening sequence (pure black CRT void, 25px glyphs, 3 close planes, 0.85x hypnotic speed)
        Settings d;
        d.colorMode = ColorMode::ClassicGreen;
        d.bgSource = BgSource::None;
        d.bgOpacity = 0.00f;
        d.density = 0.84f;
        d.speed = 0.85f;
        d.glyphSize = 25;
        d.trailLength = 40;
        d.depthLayers = 3;
        d.bloom = 0.80f;
        d.mutationRate = 1.00f;
        d.fpsCap = 60;
        d.customColor = RGB(0, 255, 65);
        d.autoPauseFullscreen = true;
        return d;
    }

    static Settings FromBuiltInStyle(BuiltInStyle style) {
        Settings s = MovieAccurateDefault();
        if (style == BuiltInStyle::ModernDeep) {
            s.colorMode = ColorMode::ClassicGreen;
            s.bgSource = BgSource::WindowsWallpaper;
            s.bgOpacity = 0.22f;
            s.density = 0.82f;
            s.speed = 1.00f;
            s.glyphSize = 20;
            s.trailLength = 32;
            s.depthLayers = 6;
            s.bloom = 0.68f;
        } else if (style == BuiltInStyle::WallpaperRecreate) {
            s.colorMode = ColorMode::WallpaperRecreation;
            s.bgSource = BgSource::WindowsWallpaper;
            s.bgOpacity = 0.18f;
            s.density = 0.84f;
            s.speed = 1.00f;
            s.glyphSize = 20;
            s.trailLength = 32;
            s.depthLayers = 5;
            s.bloom = 0.68f;
        } else if (style == BuiltInStyle::VistaBlue) {
            s.colorMode = ColorMode::VistaBlue;
            s.bgSource = BgSource::WindowsWallpaper;
            s.bgOpacity = 0.25f;
            s.density = 0.80f;
            s.speed = 1.00f;
            s.glyphSize = 20;
            s.trailLength = 32;
            s.depthLayers = 5;
            s.bloom = 0.72f;
        }
        return s;
    }

    void Clamp() {
        int cm = (int)colorMode;
        if (cm < 0 || cm > 3) colorMode = ColorMode::ClassicGreen;
        int bs = (int)bgSource;
        if (bs < 0 || bs > 2) bgSource = BgSource::WindowsWallpaper;
        bgOpacity = (std::max)(0.0f, (std::min)(1.0f, bgOpacity));
        density = (std::max)(0.10f, (std::min)(2.00f, density));
        speed = (std::max)(0.10f, (std::min)(4.00f, speed));
        glyphSize = (std::max)(8, (std::min)(56, glyphSize));
        trailLength = (std::max)(4, (std::min)(100, trailLength));
        depthLayers = (std::max)(1, (std::min)(12, depthLayers));
        bloom = (std::max)(0.0f, (std::min)(2.00f, bloom));
        mutationRate = (std::max)(0.0f, (std::min)(3.00f, mutationRate));
        if (fpsCap != 30 && fpsCap != 60 && fpsCap != 90 && fpsCap != 120 && fpsCap != 144) fpsCap = 60;
    }
};

inline std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf);
    auto pos = path.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : path.substr(0, pos);
}

inline std::wstring GetExePath() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::wstring(buf);
}

// Returns true if a new file can be created inside dir (i.e. the folder is writable).
inline bool IsDirectoryWritable(const std::wstring& dir) {
    wchar_t probe[MAX_PATH] = {};
    if (GetTempFileNameW(dir.c_str(), L"mrw", 0, probe) == 0) return false;
    DeleteFileW(probe);
    return true;
}

inline std::wstring GetAppDataSettingsDir() {
    wchar_t appData[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH) == 0) return L"";
    std::wstring dir = std::wstring(appData) + L"\\MatrixRainWallpaper";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

// Settings location (resolved once per process):
//  - Portable folder (settings.ini beside the binary is writable, e.g. the live wallpaper folder):
//    use <exe dir>\settings.ini, and mirror every save to %APPDATA%\MatrixRainWallpaper\settings.ini.
//  - Read-only folder (e.g. MatrixRainWallpaper.scr installed in C:\Windows\System32):
//    use %APPDATA%\MatrixRainWallpaper\settings.ini, seeding it from a settings.ini beside the
//    binary or from the live wallpaper's own settings.ini (found via its Run-at-startup entry).
//  This keeps the .exe and a system-wide .scr sharing the same configuration.
inline std::wstring g_settingsPathCache;
inline bool g_settingsPortable = false;

inline std::wstring FindInstalledWallpaperSettings() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    bool ok = RegQueryValueExW(hKey, L"MatrixRainWallpaper", nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS;
    RegCloseKey(hKey);
    if (!ok) return L"";
    std::wstring cmd(buf);
    if (!cmd.empty() && cmd[0] == L'"') {
        cmd = cmd.substr(1);
        auto q = cmd.find(L'"');
        if (q != std::wstring::npos) cmd = cmd.substr(0, q);
    }
    auto pos = cmd.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L"";
    std::wstring ini = cmd.substr(0, pos) + L"\\settings.ini";
    return (GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES) ? ini : L"";
}

inline void ResolveSettingsPath() {
    if (!g_settingsPathCache.empty()) return;
    std::wstring exeDir = GetExeDir();
    std::wstring local = exeDir + L"\\settings.ini";
    if (IsDirectoryWritable(exeDir)) {
        g_settingsPortable = true;
        g_settingsPathCache = local;
        return;
    }
    std::wstring appDir = GetAppDataSettingsDir();
    if (appDir.empty()) {
        g_settingsPathCache = local;
        return;
    }
    std::wstring appIni = appDir + L"\\settings.ini";
    if (GetFileAttributesW(appIni.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileW(local.c_str(), appIni.c_str(), TRUE);
        } else {
            std::wstring installed = FindInstalledWallpaperSettings();
            if (!installed.empty()) CopyFileW(installed.c_str(), appIni.c_str(), TRUE);
        }
    }
    g_settingsPathCache = appIni;
}

inline std::wstring GetSettingsPath() {
    ResolveSettingsPath();
    return g_settingsPathCache;
}

// Called after every save: keep the per-user copy in sync with the portable settings.ini.
inline void MirrorSettingsToAppData() {
    ResolveSettingsPath();
    if (!g_settingsPortable) return;
    std::wstring appDir = GetAppDataSettingsDir();
    if (appDir.empty()) return;
    std::wstring appIni = appDir + L"\\settings.ini";
    if (_wcsicmp(appIni.c_str(), g_settingsPathCache.c_str()) == 0) return;
    if (GetFileAttributesW(g_settingsPathCache.c_str()) != INVALID_FILE_ATTRIBUTES) {
        CopyFileW(g_settingsPathCache.c_str(), appIni.c_str(), FALSE);
    }
}

inline bool IsRunAtStartupEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    bool exists = (RegQueryValueExW(hKey, L"MatrixRainWallpaper", nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS);
    RegCloseKey(hKey);
    return exists;
}

inline void SetRunAtStartup(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS)
        return;
    if (enable) {
        std::wstring exe = GetExePath();
        // If configured from the .scr copy, register the sibling .exe when present so startup runs the wallpaper.
        if (exe.size() > 4 && _wcsicmp(exe.c_str() + exe.size() - 4, L".scr") == 0) {
            std::wstring sibling = exe.substr(0, exe.size() - 4) + L".exe";
            if (GetFileAttributesW(sibling.c_str()) != INVALID_FILE_ATTRIBUTES) exe = sibling;
        }
        std::wstring cmd = L"\"" + exe + L"\"";
        RegSetValueExW(hKey, L"MatrixRainWallpaper", 0, REG_SZ,
            (const BYTE*)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(hKey, L"MatrixRainWallpaper");
    }
    RegCloseKey(hKey);
}

inline void SaveSettingsToSection(const wchar_t* section, const Settings& s, bool includeSystemFlags) {
    std::wstring path = GetSettingsPath();
    auto writeInt = [&](const wchar_t* key, int val) {
        wchar_t buf[64];
        swprintf_s(buf, L"%d", val);
        WritePrivateProfileStringW(section, key, buf, path.c_str());
    };
    auto writeFloat = [&](const wchar_t* key, float val) {
        wchar_t buf[64];
        swprintf_s(buf, L"%.4f", val);
        WritePrivateProfileStringW(section, key, buf, path.c_str());
    };
    writeInt(L"ColorMode", (int)s.colorMode);
    writeInt(L"BgSource", (int)s.bgSource);
    WritePrivateProfileStringW(section, L"CustomBgPath", s.customBgPath.c_str(), path.c_str());
    writeFloat(L"BgOpacity", s.bgOpacity);
    writeFloat(L"Density", s.density);
    writeFloat(L"Speed", s.speed);
    writeInt(L"GlyphSize", s.glyphSize);
    writeInt(L"TrailLength", s.trailLength);
    writeInt(L"DepthLayers", s.depthLayers);
    writeFloat(L"Bloom", s.bloom);
    writeFloat(L"MutationRate", s.mutationRate);
    writeInt(L"FpsCap", s.fpsCap);
    writeInt(L"CustomColor", (int)s.customColor);
    if (includeSystemFlags) {
        writeInt(L"AutoPauseFullscreen", s.autoPauseFullscreen ? 1 : 0);
    }
    MirrorSettingsToAppData();
}

inline Settings LoadSettingsFromSection(const wchar_t* section, const Settings& base) {
    Settings s = base;
    std::wstring path = GetSettingsPath();
    auto readFloat = [&](const wchar_t* key, float defVal) {
        wchar_t buf[64] = {};
        wchar_t defBuf[64] = {};
        swprintf_s(defBuf, L"%.4f", defVal);
        GetPrivateProfileStringW(section, key, defBuf, buf, 64, path.c_str());
        return (float)_wtof(buf);
    };
    s.colorMode = (ColorMode)GetPrivateProfileIntW(section, L"ColorMode", (int)s.colorMode, path.c_str());
    s.bgSource = (BgSource)GetPrivateProfileIntW(section, L"BgSource", (int)s.bgSource, path.c_str());
    wchar_t bgBuf[MAX_PATH * 2] = {};
    GetPrivateProfileStringW(section, L"CustomBgPath", s.customBgPath.c_str(), bgBuf, MAX_PATH * 2, path.c_str());
    s.customBgPath = bgBuf;
    s.bgOpacity = readFloat(L"BgOpacity", s.bgOpacity);
    s.density = readFloat(L"Density", s.density);
    s.speed = readFloat(L"Speed", s.speed);
    s.glyphSize = (int)GetPrivateProfileIntW(section, L"GlyphSize", s.glyphSize, path.c_str());
    s.trailLength = (int)GetPrivateProfileIntW(section, L"TrailLength", s.trailLength, path.c_str());
    s.depthLayers = (int)GetPrivateProfileIntW(section, L"DepthLayers", s.depthLayers, path.c_str());
    s.bloom = readFloat(L"Bloom", s.bloom);
    s.mutationRate = readFloat(L"MutationRate", s.mutationRate);
    s.fpsCap = (int)GetPrivateProfileIntW(section, L"FpsCap", s.fpsCap, path.c_str());
    s.customColor = (COLORREF)GetPrivateProfileIntW(section, L"CustomColor", (int)s.customColor, path.c_str());
    s.Clamp();
    return s;
}

inline std::wstring UserPresetSectionName(int slot) {
    return L"UserPreset" + std::to_wstring(slot);
}

inline bool UserPresetExists(int slot) {
    if (slot < 1 || slot > 3) return false;
    std::wstring sec = UserPresetSectionName(slot);
    std::wstring path = GetSettingsPath();
    return GetPrivateProfileIntW(sec.c_str(), L"Saved", 0, path.c_str()) == 1;
}

inline void SaveUserPreset(int slot, const Settings& s) {
    if (slot < 1 || slot > 3) return;
    std::wstring sec = UserPresetSectionName(slot);
    std::wstring path = GetSettingsPath();
    WritePrivateProfileStringW(sec.c_str(), L"Saved", L"1", path.c_str());
    SaveSettingsToSection(sec.c_str(), s, false);
    MirrorSettingsToAppData();
}

inline bool LoadUserPreset(int slot, Settings& out) {
    if (!UserPresetExists(slot)) return false;
    bool keepStartup = out.runAtStartup;
    bool keepAutoPause = out.autoPauseFullscreen;
    bool keepPaused = out.paused;

    std::wstring sec = UserPresetSectionName(slot);
    out = LoadSettingsFromSection(sec.c_str(), Settings::MovieAccurateDefault());
    out.runAtStartup = keepStartup;
    out.autoPauseFullscreen = keepAutoPause;
    out.paused = keepPaused;
    return true;
}

inline void CleanupLegacyPreseededPresets() {
    std::wstring path = GetSettingsPath();
    WritePrivateProfileStringW(L"Preset1", nullptr, nullptr, path.c_str());
    WritePrivateProfileStringW(L"Preset2", nullptr, nullptr, path.c_str());
    WritePrivateProfileStringW(L"Preset3", nullptr, nullptr, path.c_str());
}

inline void SaveSettings(const Settings& s) {
    SaveSettingsToSection(L"MatrixRain", s, true);
}

inline Settings LoadSettings() {
    CleanupLegacyPreseededPresets();
    MirrorSettingsToAppData();
    Settings base = Settings::MovieAccurateDefault();
    Settings s = LoadSettingsFromSection(L"MatrixRain", base);
    std::wstring path = GetSettingsPath();
    s.autoPauseFullscreen = GetPrivateProfileIntW(L"MatrixRain", L"AutoPauseFullscreen", 1, path.c_str()) != 0;
    s.runAtStartup = IsRunAtStartupEnabled();
    s.Clamp();
    return s;
}

inline std::wstring GetCurrentWindowsWallpaperPath() {
    HKEY hKey = nullptr;
    std::wstring result;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t buf[MAX_PATH * 2] = {};
        DWORD size = sizeof(buf);
        DWORD type = 0;
        if (RegQueryValueExW(hKey, L"Wallpaper", nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && buf[0] != 0) {
            if (GetFileAttributesW(buf) != INVALID_FILE_ATTRIBUTES) {
                result = buf;
            }
        }
        RegCloseKey(hKey);
    }
    if (result.empty()) {
        wchar_t appData[MAX_PATH] = {};
        if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH) > 0) {
            std::wstring tc = std::wstring(appData) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
            if (GetFileAttributesW(tc.c_str()) != INVALID_FILE_ATTRIBUTES) {
                result = tc;
            }
        }
    }
    return result;
}
