@echo off
setlocal
rem Matrix Rain Live Wallpaper v1.1 build script (MSVC x64, Visual Studio 2019/2022 + Windows SDK)

if not defined VSCMD_VER (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "%VSWHERE%" (
        for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
            call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
        )
    )
)
where cl.exe >nul 2>nul
if errorlevel 1 (
    echo Could not find the MSVC x64 compiler. Run this from an "x64 Native Tools Command Prompt for VS".
    exit /b 1
)

pushd "%~dp0"
rc.exe /nologo /fo resource.res resource.rc
if errorlevel 1 (popd & exit /b 1)

cl.exe /nologo /O2 /EHsc /MT /std:c++17 /DUNICODE /D_UNICODE /utf-8 /W3 main.cpp resource.res ^
  /Fe:MatrixRainWallpaper.exe ^
  user32.lib gdi32.lib shell32.lib comdlg32.lib comctl32.lib ole32.lib advapi32.lib ^
  d3d11.lib dxgi.lib d3dcompiler.lib d2d1.lib dwrite.lib dcomp.lib windowscodecs.lib dwmapi.lib ^
  /link /SUBSYSTEM:WINDOWS
if errorlevel 1 (popd & exit /b 1)

copy /Y MatrixRainWallpaper.exe MatrixRainWallpaper.scr >nul
echo Built MatrixRainWallpaper.exe and MatrixRainWallpaper.scr
popd
endlocal
