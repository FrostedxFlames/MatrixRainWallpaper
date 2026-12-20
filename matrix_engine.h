#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dwrite_3.h>
#include <dcomp.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <vector>
#include <array>
#include <string>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstring>

#include "settings.h"

using Microsoft::WRL::ComPtr;

struct GlyphInstance {
    float x, y, w, h;
    float u0, v0, u1, v1;
    float r, g, b, a;
};

struct alignas(16) ScreenCB {
    float screenW, screenH;
    float bgScaleX, bgScaleY;
    float bgOffsetX, bgOffsetY;
    float bgOpacity;
    float bloomStrength;
    int hasBg;
    int blurHorizontal;
    float texelX, texelY;
};

static const char* kShadersHLSL = R"HLSL(
cbuffer ScreenCB : register(b0) {
    float screenW;
    float screenH;
    float bgScaleX;
    float bgScaleY;
    float bgOffsetX;
    float bgOffsetY;
    float bgOpacity;
    float bloomStrength;
    int hasBg;
    int blurHorizontal;
    float texelX;
    float texelY;
};

Texture2D gAtlas : register(t0);
Texture2D gBg    : register(t1);
Texture2D gRain  : register(t2);
Texture2D gBloom : register(t3);
SamplerState gLinear       : register(s0);
SamplerState gGlyphSampler : register(s1);

// ---------- Glyph Instanced Pass ----------
struct GlyphVSIn {
    uint vertexId : SV_VertexID;
    float4 rect   : INST_RECT;   // x, y, w, h in pixels
    float4 uv     : INST_UV;     // u0, v0, u1, v1
    float4 color  : INST_COLOR;  // r, g, b, a (HDR)
};

struct GlyphPSIn {
    float4 pos   : SV_Position;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

GlyphPSIn GlyphVS(GlyphVSIn input) {
    float2 corner = float2((input.vertexId & 1) ? 1.0 : 0.0, (input.vertexId & 2) ? 1.0 : 0.0);
    float2 snappedPos = floor(input.rect.xy + 0.5);
    float2 snappedSize = max(float2(5.0, 5.0), floor(input.rect.zw + 0.5));
    float2 px = snappedPos + corner * snappedSize;
    float2 ndc = float2((px.x / screenW) * 2.0 - 1.0, 1.0 - (px.y / screenH) * 2.0);

    GlyphPSIn o;
    o.pos = float4(ndc, 0.0, 1.0);
    o.uv = lerp(input.uv.xy, input.uv.zw, corner);
    o.color = input.color;
    return o;
}

float4 GlyphPS(GlyphPSIn input) : SV_Target {
    float mask = gAtlas.Sample(gGlyphSampler, input.uv).a;
    // Sleek, laser-etched CRT stroke weight: trims outer edge bloat for delicate, crisp strokes
    mask = pow(smoothstep(0.34, 0.86, mask), 1.15);
    float a = mask * input.color.a;
    return float4(input.color.rgb * a, a);
}

// ---------- Fullscreen Triangle ----------
struct FullVSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

FullVSOut FullscreenVS(uint vid : SV_VertexID) {
    FullVSOut o;
    float2 p = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? -3.0 : 1.0);
    o.pos = float4(p, 0.0, 1.0);
    o.uv = float2((p.x + 1.0) * 0.5, (1.0 - p.y) * 0.5);
    return o;
}

// ---------- Bloom Downsample ----------
float4 DownsamplePS(FullVSOut input) : SV_Target {
    float2 d = float2(texelX, texelY);
    float3 c = 0.0;
    c += gRain.Sample(gLinear, input.uv + float2(-d.x, -d.y)).rgb;
    c += gRain.Sample(gLinear, input.uv + float2( d.x, -d.y)).rgb;
    c += gRain.Sample(gLinear, input.uv + float2(-d.x,  d.y)).rgb;
    c += gRain.Sample(gLinear, input.uv + float2( d.x,  d.y)).rgb;
    c *= 0.25;
    float luma = dot(c, float3(0.299, 0.587, 0.114));
    float boost = smoothstep(0.32, 1.35, luma) * 1.05;
    return float4(c * boost, 1.0);
}

// ---------- Separable 13-tap Gaussian Blur ----------
float4 BlurPS(FullVSOut input) : SV_Target {
    static const float weights[7] = {
        0.19648255, 0.17466632, 0.12098536, 0.06475880, 0.02699548, 0.00876415, 0.00221592
    };
    float2 dir = (blurHorizontal != 0) ? float2(texelX, 0.0) : float2(0.0, texelY);
    float3 sum = gBloom.Sample(gLinear, input.uv).rgb * weights[0];
    [unroll]
    for (int i = 1; i < 7; ++i) {
        float2 off = dir * (float(i) * 1.15);
        sum += gBloom.Sample(gLinear, input.uv + off).rgb * weights[i];
        sum += gBloom.Sample(gLinear, input.uv - off).rgb * weights[i];
    }
    return float4(sum, 1.0);
}

// ---------- Final Composite ----------
float4 CompositePS(FullVSOut input) : SV_Target {
    float3 bg = float3(0.0, 0.0, 0.0);
    if (hasBg != 0 && bgOpacity > 0.001) {
        float2 bgUV = input.uv * float2(bgScaleX, bgScaleY) + float2(bgOffsetX, bgOffsetY);
        bg = gBg.Sample(gLinear, bgUV).rgb * bgOpacity;
    }

    float4 rain = gRain.Sample(gLinear, input.uv);
    float3 glow = gBloom.Sample(gLinear, input.uv).rgb * (bloomStrength * 1.15);

    float rainAlpha = saturate(rain.a);
    float3 color = bg * (1.0 - rainAlpha * 0.50) + rain.rgb + glow;

    // Smooth filmic shoulder so HDR foreground heads gleam without harsh clipping
    color = color / (1.0 + color * 0.24);
    return float4(saturate(color), 1.0);
}
)HLSL";

// Loads the Matrix-Code.ttf embedded as an RCDATA resource (see resource.rc) and
// creates a DirectWrite font face from it. Used when fonts\Matrix-Code.ttf is not
// beside the binary (e.g. the .scr copied alone into C:\Windows\System32).
inline bool CreateFontFaceFromEmbeddedResource(IDWriteFactory* dwrite, ComPtr<IDWriteFontFile>& fontFile, ComPtr<IDWriteFontFace>& fontFace) {
    HMODULE hMod = GetModuleHandleW(nullptr);
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!hRes) return false;
    HGLOBAL hData = LoadResource(hMod, hRes);
    if (!hData) return false;
    const void* data = LockResource(hData);
    DWORD size = SizeofResource(hMod, hRes);
    if (!data || size == 0) return false;

    // Register privately with GDI as well (harmless; keeps the embedded font available process-wide)
    DWORD numFonts = 0;
    AddFontMemResourceEx(const_cast<void*>(data), size, nullptr, &numFonts);

    ComPtr<IDWriteFactory5> dw5;
    if (FAILED(dwrite->QueryInterface(__uuidof(IDWriteFactory5), reinterpret_cast<void**>(dw5.GetAddressOf()))) || !dw5) return false;
    ComPtr<IDWriteInMemoryFontFileLoader> loader;
    if (FAILED(dw5->CreateInMemoryFontFileLoader(&loader))) return false;
    if (FAILED(dw5->RegisterFontFileLoader(loader.Get()))) return false;
    if (FAILED(loader->CreateInMemoryFontFileReference(dw5.Get(), data, size, nullptr, &fontFile))) return false;
    IDWriteFontFile* files[1] = { fontFile.Get() };
    return SUCCEEDED(dwrite->CreateFontFace(
        DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, files, 0, DWRITE_FONT_SIMULATIONS_NONE, &fontFace));
}

class MatrixEngine {
public:
    static constexpr int kMaxDepthLayers = 12;

    bool Init(HWND hwnd, int w, int h, const Settings& s) {
        hwnd_ = hwnd;
        width_ = w;
        height_ = h;
        settings_ = s;

        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        if (!InitD3DAndDComp()) return false;
        if (!InitShadersAndStates()) return false;
        if (!InitRenderTargets()) return false;
        if (!BuildGlyphAtlas(settings_.glyphSize)) return false;

        RebuildSimulation();
        ReloadBackground();
        return true;
    }

    bool InitOffscreen(int w, int h, const Settings& s) {
        hwnd_ = nullptr;
        width_ = w;
        height_ = h;
        settings_ = s;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL outLevel;
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, _countof(levels), D3D11_SDK_VERSION, &device_, &outLevel, &ctx_)))
            return false;

        if (!InitShadersAndStates()) return false;

        if (!CreateRT(width_, height_, DXGI_FORMAT_B8G8R8A8_UNORM, offscreenTex_, backbufferRTV_, offscreenSRV_))
            return false;
        if (!CreateRT(width_, height_, DXGI_FORMAT_R16G16B16A16_FLOAT, rainTex_, rainRTV_, rainSRV_))
            return false;
        bloomW_ = (std::max)(160, width_ / 4);
        bloomH_ = (std::max)(90, height_ / 4);
        if (!CreateRT(bloomW_, bloomH_, DXGI_FORMAT_R16G16B16A16_FLOAT, bloomTexA_, bloomRTVA_, bloomSRVA_))
            return false;
        if (!CreateRT(bloomW_, bloomH_, DXGI_FORMAT_R16G16B16A16_FLOAT, bloomTexB_, bloomRTVB_, bloomSRVB_))
            return false;

        if (!BuildGlyphAtlas(settings_.glyphSize)) return false;
        RebuildSimulation();
        ReloadBackground();
        return true;
    }

    bool SaveOffscreenPNG(const std::wstring& outPath) {
        if (!offscreenTex_) return false;
        D3D11_TEXTURE2D_DESC sd = {};
        sd.Width = width_;
        sd.Height = height_;
        sd.MipLevels = 1;
        sd.ArraySize = 1;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.Usage = D3D11_USAGE_STAGING;
        sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

        ComPtr<ID3D11Texture2D> staging;
        if (FAILED(device_->CreateTexture2D(&sd, nullptr, &staging))) return false;
        ctx_->CopyResource(staging.Get(), offscreenTex_.Get());

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (FAILED(ctx_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;

        ComPtr<IWICImagingFactory> wic;
        bool ok = false;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
            ComPtr<IWICStream> stream;
            ComPtr<IWICBitmapEncoder> enc;
            ComPtr<IWICBitmapFrameEncode> frame;
            if (SUCCEEDED(wic->CreateStream(&stream)) &&
                SUCCEEDED(stream->InitializeFromFilename(outPath.c_str(), GENERIC_WRITE)) &&
                SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
                SUCCEEDED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
                SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) &&
                SUCCEEDED(frame->Initialize(nullptr)) &&
                SUCCEEDED(frame->SetSize(width_, height_))) {
                WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
                frame->SetPixelFormat(&pf);
                if (SUCCEEDED(frame->WritePixels(height_, mapped.RowPitch, mapped.RowPitch * height_, (BYTE*)mapped.pData)) &&
                    SUCCEEDED(frame->Commit()) &&
                    SUCCEEDED(enc->Commit())) {
                    ok = true;
                }
            }
        }
        ctx_->Unmap(staging.Get(), 0);
        return ok;
    }

    void ApplySettings(const Settings& newSettings, bool forceBgReload = false) {
        bool glyphChanged = (newSettings.glyphSize != settings_.glyphSize);
        bool depthChanged = (newSettings.depthLayers != settings_.depthLayers);
        bool bgChanged = forceBgReload ||
            (newSettings.bgSource != settings_.bgSource) ||
            (newSettings.customBgPath != settings_.customBgPath) ||
            (newSettings.colorMode == ColorMode::WallpaperRecreation && !hasBg_);

        settings_ = newSettings;

        if (glyphChanged) {
            BuildGlyphAtlas(settings_.glyphSize);
        }
        if (glyphChanged || depthChanged) {
            RebuildSimulation();
            SampleBackgroundToAllLayers();
        }
        if (bgChanged) {
            ReloadBackground();
        }
    }

    void ReloadBackground() {
        bgSRV_.Reset();
        bgPixels_.clear();
        bgImgW_ = 0;
        bgImgH_ = 0;
        hasBg_ = false;

        std::wstring path;
        if (settings_.bgSource == BgSource::WindowsWallpaper) {
            path = GetCurrentWindowsWallpaperPath();
        } else if (settings_.bgSource == BgSource::CustomImage) {
            path = settings_.customBgPath;
            if (path.empty()) path = GetCurrentWindowsWallpaperPath();
        } else {
            if (settings_.colorMode == ColorMode::WallpaperRecreation) {
                path = GetCurrentWindowsWallpaperPath();
            }
        }

        if (!path.empty()) {
            LoadImageWIC(path);
        }
        SampleBackgroundToAllLayers();
    }

    void UpdateAndRender(float dt) {
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.0f) dt = 0.0f;

        UpdateSimulation(dt);
        RenderFrame();
    }

    void RenderStaticFrame() {
        RenderFrame();
    }

    void Resize(int w, int h) {
        if (w <= 0 || h <= 0 || (w == width_ && h == height_)) return;
        width_ = w;
        height_ = h;
        backbufferRTV_.Reset();
        if (swapChain_) {
            swapChain_->ResizeBuffers(2, width_, height_, DXGI_FORMAT_B8G8R8A8_UNORM, 0);
        }
        InitRenderTargets();
        RebuildSimulation();
        SampleBackgroundToAllLayers();
    }

    ~MatrixEngine() {
        dcompVisual_.Reset();
        dcompTarget_.Reset();
        dcompDevice_.Reset();
        swapChain_.Reset();
    }

private:
    struct LayerSpec {
        float sizeScale;      // Perspective-scaled glyph size
        float speedScale;     // Parallax fall speed
        float lumScale;       // Depth brightness/luminance
        float densityMult;    // Column occupancy multiplier
        float xPhase;         // Horizontal stagger so planes never align on a flat grid
        float trailMult;      // Trail length multiplier
        float headGlow;       // Specular incandescent head intensity
        float alphaScale;     // Soft-focus alpha for distant curtains vs crisp hero foreground
        int streamsPerCol;    // Concurrent stream slots per column
    };

    static LayerSpec ComputeLayerSpec(int layerIdx, int totalLayers) {
        int n = (std::max)(1, (std::min)(kMaxDepthLayers, totalLayers));
        float t = (n == 1) ? 0.78f : ((float)layerIdx / (float)(n - 1));
        LayerSpec sp = {};
        sp.sizeScale   = 0.38f + 0.80f * powf(t, 1.15f);   // 0.38x (deepest) -> 1.18x (hero)
        sp.speedScale  = 0.35f + 1.05f * powf(t, 1.10f);   // 0.35x -> 1.40x parallax speed
        sp.lumScale    = 0.20f + 1.02f * powf(t, 1.25f);   // 0.20x -> 1.22x HDR hero
        // Smoothly balance per-layer density when stacking 6-12 planes so it looks lush without turning solid white
        float stackScale = (n <= 5) ? 1.0f : powf(5.0f / (float)n, 0.45f);
        sp.densityMult = (1.30f - 0.86f * powf(t, 1.15f)) * stackScale;
        sp.xPhase      = fmodf((float)layerIdx * 0.6180339887f, 1.0f); // Golden-ratio stagger across all 12 planes
        sp.trailMult   = 1.30f - 0.46f * t;
        sp.headGlow    = 0.38f + 1.08f * powf(t, 1.20f);
        sp.alphaScale  = 0.64f + 0.36f * powf(t, 0.75f);
        sp.streamsPerCol = (t < 0.88f) ? 2 : 1;
        return sp;
    }

    struct Stream {
        float headY = 0.0f;
        float baseSpeed = 10.0f;
        float length = 24.0f;
        float depthJitter = 1.0f; // Per-stream variation within its depth plane
        float cooldown = 0.0f;
        int lastHeadRow = -999;
        bool active = false;
        bool whiteHead = false;
    };

    struct RGBf {
        float r = 0.0f, g = 0.85f, b = 0.25f;
    };

    struct DepthLayer {
        int index = 0;
        float depthT = 0.0f;
        LayerSpec spec = {};
        int cols = 0;
        int rows = 0;
        float cellW = 20.0f;
        float cellH = 20.0f;
        float xOffset = 0.0f;
        std::vector<Stream> streams;
        std::vector<uint16_t> cellGlyph;
        std::vector<float> cellMutateTimer;
        std::vector<RGBf> cellBgColors;
    };

    HWND hwnd_ = nullptr;
    int width_ = 2560;
    int height_ = 1440;
    Settings settings_;

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> ctx_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<IDCompositionDevice> dcompDevice_;
    ComPtr<IDCompositionTarget> dcompTarget_;
    ComPtr<IDCompositionVisual> dcompVisual_;

    ComPtr<ID3D11RenderTargetView> backbufferRTV_;
    ComPtr<ID3D11Texture2D> offscreenTex_;
    ComPtr<ID3D11ShaderResourceView> offscreenSRV_;
    ComPtr<ID3D11Texture2D> rainTex_;
    ComPtr<ID3D11RenderTargetView> rainRTV_;
    ComPtr<ID3D11ShaderResourceView> rainSRV_;

    int bloomW_ = 640;
    int bloomH_ = 360;
    ComPtr<ID3D11Texture2D> bloomTexA_, bloomTexB_;
    ComPtr<ID3D11RenderTargetView> bloomRTVA_, bloomRTVB_;
    ComPtr<ID3D11ShaderResourceView> bloomSRVA_, bloomSRVB_;

    ComPtr<ID3D11ShaderResourceView> atlasSRV_;
    int atlasCols_ = 16;
    int atlasRows_ = 5;
    int glyphCount_ = 0;

    ComPtr<ID3D11ShaderResourceView> bgSRV_;
    std::vector<uint8_t> bgPixels_; // BGRA
    int bgImgW_ = 0;
    int bgImgH_ = 0;
    bool hasBg_ = false;
    float bgScaleX_ = 1.0f, bgScaleY_ = 1.0f;
    float bgOffsetX_ = 0.0f, bgOffsetY_ = 0.0f;

    ComPtr<ID3D11VertexShader> glyphVS_, fullVS_;
    ComPtr<ID3D11PixelShader> glyphPS_, downsamplePS_, blurPS_, compositePS_;
    ComPtr<ID3D11InputLayout> glyphLayout_;
    ComPtr<ID3D11Buffer> instanceVB_;
    ComPtr<ID3D11Buffer> screenCB_;
    ComPtr<ID3D11SamplerState> linearSampler_;
    ComPtr<ID3D11SamplerState> glyphSampler_;
    ComPtr<ID3D11BlendState> alphaBlendState_;
    size_t maxInstances_ = 65536;

    std::array<DepthLayer, kMaxDepthLayers> layers_;
    std::vector<GlyphInstance> instances_;
    std::mt19937 rng_{ std::random_device{}() };

    float RandF(float lo, float hi) {
        std::uniform_real_distribution<float> d(lo, hi);
        return d(rng_);
    }

    int RandI(int lo, int hi) {
        std::uniform_int_distribution<int> d(lo, hi);
        return d(rng_);
    }

    bool IsLayerEnabled(int layerIdx) const {
        return layerIdx >= 0 && layerIdx < settings_.depthLayers && layerIdx < kMaxDepthLayers;
    }

    bool EnsureInstanceBuffer(size_t needed) {
        if (needed <= maxInstances_ && instanceVB_) return true;
        while (maxInstances_ < needed) maxInstances_ *= 2;
        instanceVB_.Reset();
        D3D11_BUFFER_DESC vbd = {};
        vbd.ByteWidth = (UINT)(maxInstances_ * sizeof(GlyphInstance));
        vbd.Usage = D3D11_USAGE_DYNAMIC;
        vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        return SUCCEEDED(device_->CreateBuffer(&vbd, nullptr, &instanceVB_));
    }

    bool InitD3DAndDComp() {
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL outLevel;

        HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, _countof(levels), D3D11_SDK_VERSION,
            &device_, &outLevel, &ctx_);
        if (FAILED(hr)) return false;

        ComPtr<IDXGIDevice> dxgiDevice;
        hr = device_.As(&dxgiDevice);
        if (FAILED(hr)) return false;

        ComPtr<IDXGIAdapter> adapter;
        dxgiDevice->GetAdapter(&adapter);
        ComPtr<IDXGIFactory2> factory;
        hr = adapter->GetParent(IID_PPV_ARGS(&factory));
        if (FAILED(hr)) return false;

        DXGI_SWAP_CHAIN_DESC1 scd = {};
        scd.Width = width_;
        scd.Height = height_;
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.Scaling = DXGI_SCALING_STRETCH;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        scd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

        hr = factory->CreateSwapChainForComposition(dxgiDevice.Get(), &scd, nullptr, &swapChain_);
        if (FAILED(hr)) return false;

        hr = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&dcompDevice_));
        if (FAILED(hr)) return false;

        hr = dcompDevice_->CreateTargetForHwnd(hwnd_, TRUE, &dcompTarget_);
        if (FAILED(hr)) return false;

        hr = dcompDevice_->CreateVisual(&dcompVisual_);
        if (FAILED(hr)) return false;

        hr = dcompVisual_->SetContent(swapChain_.Get());
        if (FAILED(hr)) return false;

        hr = dcompTarget_->SetRoot(dcompVisual_.Get());
        if (FAILED(hr)) return false;

        hr = dcompDevice_->Commit();
        return SUCCEEDED(hr);
    }

    bool CompileShader(const char* entry, const char* target, ComPtr<ID3DBlob>& outBlob) {
        ComPtr<ID3DBlob> err;
        HRESULT hr = D3DCompile(
            kShadersHLSL, strlen(kShadersHLSL), "MatrixShaders.hlsl",
            nullptr, nullptr, entry, target,
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &outBlob, &err);
        return SUCCEEDED(hr);
    }

    bool InitShadersAndStates() {
        ComPtr<ID3DBlob> bGlyphVS, bGlyphPS, bFullVS, bDownPS, bBlurPS, bCompPS;
        if (!CompileShader("GlyphVS", "vs_5_0", bGlyphVS)) return false;
        if (!CompileShader("GlyphPS", "ps_5_0", bGlyphPS)) return false;
        if (!CompileShader("FullscreenVS", "vs_5_0", bFullVS)) return false;
        if (!CompileShader("DownsamplePS", "ps_5_0", bDownPS)) return false;
        if (!CompileShader("BlurPS", "ps_5_0", bBlurPS)) return false;
        if (!CompileShader("CompositePS", "ps_5_0", bCompPS)) return false;

        if (FAILED(device_->CreateVertexShader(bGlyphVS->GetBufferPointer(), bGlyphVS->GetBufferSize(), nullptr, &glyphVS_))) return false;
        if (FAILED(device_->CreatePixelShader(bGlyphPS->GetBufferPointer(), bGlyphPS->GetBufferSize(), nullptr, &glyphPS_))) return false;
        if (FAILED(device_->CreateVertexShader(bFullVS->GetBufferPointer(), bFullVS->GetBufferSize(), nullptr, &fullVS_))) return false;
        if (FAILED(device_->CreatePixelShader(bDownPS->GetBufferPointer(), bDownPS->GetBufferSize(), nullptr, &downsamplePS_))) return false;
        if (FAILED(device_->CreatePixelShader(bBlurPS->GetBufferPointer(), bBlurPS->GetBufferSize(), nullptr, &blurPS_))) return false;
        if (FAILED(device_->CreatePixelShader(bCompPS->GetBufferPointer(), bCompPS->GetBufferSize(), nullptr, &compositePS_))) return false;

        D3D11_INPUT_ELEMENT_DESC layout[] = {
            { "INST_RECT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "INST_UV",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "INST_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        };
        if (FAILED(device_->CreateInputLayout(layout, _countof(layout), bGlyphVS->GetBufferPointer(), bGlyphVS->GetBufferSize(), &glyphLayout_)))
            return false;

        if (!EnsureInstanceBuffer(maxInstances_)) return false;

        D3D11_BUFFER_DESC cbd = {};
        cbd.ByteWidth = sizeof(ScreenCB);
        cbd.Usage = D3D11_USAGE_DYNAMIC;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateBuffer(&cbd, nullptr, &screenCB_))) return false;

        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MinLOD = 0.0f;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(device_->CreateSamplerState(&sd, &linearSampler_))) return false;

        D3D11_SAMPLER_DESC gsd = {};
        gsd.Filter = D3D11_FILTER_ANISOTROPIC;
        gsd.MaxAnisotropy = 4;
        gsd.AddressU = gsd.AddressV = gsd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        gsd.MipLODBias = -0.85f;
        gsd.MinLOD = 0.0f;
        gsd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(device_->CreateSamplerState(&gsd, &glyphSampler_))) return false;

        // Painter's-order premultiplied alpha-over so foreground planes cleanly occlude deeper curtains
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(device_->CreateBlendState(&bd, &alphaBlendState_))) return false;

        return true;
    }

    bool CreateRT(int w, int h, DXGI_FORMAT fmt, ComPtr<ID3D11Texture2D>& tex, ComPtr<ID3D11RenderTargetView>& rtv, ComPtr<ID3D11ShaderResourceView>& srv) {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = fmt;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device_->CreateTexture2D(&td, nullptr, &tex))) return false;
        if (FAILED(device_->CreateRenderTargetView(tex.Get(), nullptr, &rtv))) return false;
        if (FAILED(device_->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return false;
        return true;
    }

    bool InitRenderTargets() {
        ComPtr<ID3D11Texture2D> bb;
        if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&bb)))) return false;
        if (FAILED(device_->CreateRenderTargetView(bb.Get(), nullptr, &backbufferRTV_))) return false;

        if (!CreateRT(width_, height_, DXGI_FORMAT_R16G16B16A16_FLOAT, rainTex_, rainRTV_, rainSRV_))
            return false;

        bloomW_ = (std::max)(160, width_ / 4);
        bloomH_ = (std::max)(90, height_ / 4);
        if (!CreateRT(bloomW_, bloomH_, DXGI_FORMAT_R16G16B16A16_FLOAT, bloomTexA_, bloomRTVA_, bloomSRVA_))
            return false;
        if (!CreateRT(bloomW_, bloomH_, DXGI_FORMAT_R16G16B16A16_FLOAT, bloomTexB_, bloomRTVB_, bloomSRVB_))
            return false;

        return true;
    }

    bool BuildGlyphAtlas(int glyphPx) {
        // Authentic 56-glyph 1999 Matrix movie codepoints in Rezmason's Matrix-Code.ttf
        // (Already horizontally mirrored in the TTF; excludes space/control and U+00A9 Megacity)
        static const uint32_t kMatrixTtfCodepoints[] = {
            0x0022, 0x002A, 0x002B, 0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0037,
            0x0038, 0x0039, 0x003A, 0x003C, 0x003E, 0x007A, 0x007C, 0x00A6, 0x254C, 0x25AA,
            0x30A2, 0x30A6, 0x30A8, 0x30AA, 0x30AB, 0x30AD, 0x30B1, 0x30B3, 0x30B5, 0x30B7,
            0x30B9, 0x30BB, 0x30BD, 0x30BF, 0x30C4, 0x30C6, 0x30CA, 0x30CB, 0x30CC, 0x30CD,
            0x30CF, 0x30D2, 0x30DB, 0x30DE, 0x30DF, 0x30E0, 0x30E1, 0x30E2, 0x30E4, 0x30E8,
            0x30E9, 0x30EA, 0x30EF, 0x30FC, 0xA78A, 0xE937
        };

        ComPtr<IDWriteFactory> dwrite;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), &dwrite))) return false;

        // Try loading private bundled authentic 1999 Matrix-Code.ttf first (no system font install needed)
        std::wstring ttfPath = GetExeDir() + L"\\fonts\\Matrix-Code.ttf";
        ComPtr<IDWriteFontFile> fontFile;
        ComPtr<IDWriteFontFace> fontFace;
        bool useMatrixTtf = false;
        if (GetFileAttributesW(ttfPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (SUCCEEDED(dwrite->CreateFontFileReference(ttfPath.c_str(), nullptr, &fontFile))) {
                IDWriteFontFile* files[1] = { fontFile.Get() };
                if (SUCCEEDED(dwrite->CreateFontFace(
                    DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, files, 0, DWRITE_FONT_SIMULATIONS_NONE, &fontFace))) {
                    useMatrixTtf = true;
                }
            }
        }

        if (!useMatrixTtf) {
            // Standalone fallback: embedded Matrix-Code.ttf resource
            fontFile.Reset();
            fontFace.Reset();
            if (CreateFontFaceFromEmbeddedResource(dwrite.Get(), fontFile, fontFace)) {
                useMatrixTtf = true;
            }
        }

        // Fallback character set if Matrix-Code.ttf is missing
        std::wstring fallbackChars = L"\x65E5\xFF8A\xFF8B\xFF7C\xFF82\xFF73\xFF70\xFF85\xFF90\xFF93\xFF86\xFF7B\xFF9C\xFF75\xFF98\xFF8E\xFF8F\xFF74\xFF77\xFF91\xFF83\xFF79\xFF92\xFF76\xFF95\xFF97\xFF7E\xFF88\xFF7D\xFF80\xFF87"
                                     L"012345789Z*+:=.<>\"|\x00A6_";

        glyphCount_ = useMatrixTtf ? (int)_countof(kMatrixTtfCodepoints) : (int)fallbackChars.size();
        atlasCols_ = 16;
        atlasRows_ = (glyphCount_ + atlasCols_ - 1) / atlasCols_;

        // 4x supersampled padded atlas for razor-sharp mipmapped rendering across all 5 depth planes
        int cellPx = (std::max)(96, glyphPx * 4);
        int texW = atlasCols_ * cellPx;
        int texH = atlasRows_ * cellPx;

        D3D11_TEXTURE2D_DESC d2dDesc = {};
        d2dDesc.Width = texW;
        d2dDesc.Height = texH;
        d2dDesc.MipLevels = 1;
        d2dDesc.ArraySize = 1;
        d2dDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d2dDesc.SampleDesc.Count = 1;
        d2dDesc.Usage = D3D11_USAGE_DEFAULT;
        d2dDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        ComPtr<ID3D11Texture2D> d2dTex;
        if (FAILED(device_->CreateTexture2D(&d2dDesc, nullptr, &d2dTex))) return false;

        D3D11_TEXTURE2D_DESC mipDesc = d2dDesc;
        mipDesc.MipLevels = 0;
        mipDesc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

        ComPtr<ID3D11Texture2D> atlasTex;
        if (FAILED(device_->CreateTexture2D(&mipDesc, nullptr, &atlasTex))) return false;

        ComPtr<ID2D1Factory1> d2dFactory;
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&d2dFactory)))) return false;

        ComPtr<IDXGIDevice> dxgiDev;
        device_.As(&dxgiDev);
        ComPtr<ID2D1Device> d2dDev;
        if (FAILED(d2dFactory->CreateDevice(dxgiDev.Get(), &d2dDev))) return false;

        ComPtr<ID2D1DeviceContext> d2dCtx;
        if (FAILED(d2dDev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2dCtx))) return false;

        ComPtr<IDXGISurface> surf;
        d2dTex.As(&surf);
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ComPtr<ID2D1Bitmap1> targetBmp;
        if (FAILED(d2dCtx->CreateBitmapFromDxgiSurface(surf.Get(), &bp, &targetBmp))) return false;
        d2dCtx->SetTarget(targetBmp.Get());

        ComPtr<ID2D1SolidColorBrush> whiteBrush;
        d2dCtx->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &whiteBrush);

        d2dCtx->BeginDraw();
        d2dCtx->Clear(D2D1::ColorF(0, 0, 0, 0));
        d2dCtx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        if (useMatrixTtf) {
            DWRITE_FONT_METRICS fm = {};
            fontFace->GetMetrics(&fm);
            float emSize = cellPx * 0.64f;
            float scale = emSize / (float)(std::max)((UINT16)1, fm.designUnitsPerEm);

            for (int i = 0; i < glyphCount_; ++i) {
                UINT16 gid = 0;
                uint32_t cp = kMatrixTtfCodepoints[i];
                fontFace->GetGlyphIndices(&cp, 1, &gid);

                DWRITE_GLYPH_METRICS gm = {};
                fontFace->GetDesignGlyphMetrics(&gid, 1, &gm, FALSE);

                // Compute exact glyph visual bounding box in pixels and center inside the atlas cell
                float inkW = (float)((int)gm.advanceWidth - gm.leftSideBearing - gm.rightSideBearing) * scale;
                float inkH = (float)((int)gm.advanceHeight - gm.topSideBearing - gm.bottomSideBearing) * scale;
                float lsbPx = (float)gm.leftSideBearing * scale;
                float topFromOrigin = (float)(gm.verticalOriginY - gm.topSideBearing) * scale;

                int gx = i % atlasCols_;
                int gy = i / atlasCols_;
                float cellX = (float)(gx * cellPx);
                float cellY = (float)(gy * cellPx);

                // Center glyph horizontally & vertically inside the padded cell (no mirroring: TTF is already mirrored!)
                float drawX = cellX + (cellPx - inkW) * 0.5f - lsbPx;
                float drawY = cellY + (cellPx - inkH) * 0.5f + topFromOrigin;

                FLOAT adv = 0.0f;
                DWRITE_GLYPH_RUN run = {};
                run.fontFace = fontFace.Get();
                run.fontEmSize = emSize;
                run.glyphCount = 1;
                run.glyphIndices = &gid;
                run.glyphAdvances = &adv;

                float cx = cellX + cellPx * 0.5f;
                float cy = cellY + cellPx * 0.5f;
                // Sleek 1999 vertical proportions (0.72x horizontal slimming; already mirrored in TTF)
                d2dCtx->SetTransform(D2D1::Matrix3x2F::Scale(0.72f, 1.0f, D2D1::Point2F(cx, cy)));
                d2dCtx->DrawGlyphRun(D2D1::Point2F(drawX, drawY), &run, whiteBrush.Get(), DWRITE_MEASURING_MODE_NATURAL);
            }
        } else {
            ComPtr<IDWriteTextFormat> fmt;
            float fontSize = cellPx * 0.76f;
            HRESULT hr = dwrite->CreateTextFormat(
                L"MS Gothic", nullptr,
                DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                fontSize, L"ja-JP", &fmt);
            if (FAILED(hr)) {
                dwrite->CreateTextFormat(
                    L"Yu Gothic", nullptr,
                    DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                    fontSize, L"ja-JP", &fmt);
            }
            fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            for (int i = 0; i < glyphCount_; ++i) {
                int gx = i % atlasCols_;
                int gy = i / atlasCols_;
                float x0 = (float)(gx * cellPx);
                float y0 = (float)(gy * cellPx);
                float cx = x0 + cellPx * 0.5f;
                float cy = y0 + cellPx * 0.5f;

                wchar_t ch = fallbackChars[i];
                bool mirror = (ch >= 0xFF66 && ch <= 0xFF9D) || (ch >= L'0' && ch <= L'9');
                if (mirror) {
                    d2dCtx->SetTransform(D2D1::Matrix3x2F::Scale(-1.0f, 1.0f, D2D1::Point2F(cx, cy)));
                } else {
                    d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
                }
                D2D1_RECT_F rc = D2D1::RectF(x0, y0, x0 + cellPx, y0 + cellPx);
                d2dCtx->DrawTextW(&ch, 1, fmt.Get(), &rc, whiteBrush.Get());
            }
        }

        d2dCtx->SetTransform(D2D1::Matrix3x2F::Identity());
        d2dCtx->EndDraw();

        ctx_->CopySubresourceRegion(atlasTex.Get(), 0, 0, 0, 0, d2dTex.Get(), 0, nullptr);
        atlasSRV_.Reset();
        D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
        srvd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvd.Texture2D.MostDetailedMip = 0;
        srvd.Texture2D.MipLevels = (UINT)-1;
        if (FAILED(device_->CreateShaderResourceView(atlasTex.Get(), &srvd, &atlasSRV_))) return false;
        ctx_->GenerateMips(atlasSRV_.Get());
        return true;
    }

    bool LoadImageWIC(const std::wstring& path) {
        ComPtr<IWICImagingFactory> wic;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))))
            return false;

        ComPtr<IWICBitmapDecoder> decoder;
        if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder)))
            return false;

        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, &frame))) return false;

        ComPtr<IWICFormatConverter> conv;
        if (FAILED(wic->CreateFormatConverter(&conv))) return false;
        if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return false;

        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        if (w == 0 || h == 0) return false;

        std::vector<uint8_t> pixels(w * h * 4);
        if (FAILED(conv->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data())))
            return false;

        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA initData = {};
        initData.pSysMem = pixels.data();
        initData.SysMemPitch = w * 4;

        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(device_->CreateTexture2D(&td, &initData, &tex))) return false;
        if (FAILED(device_->CreateShaderResourceView(tex.Get(), nullptr, &bgSRV_))) return false;

        bgPixels_ = std::move(pixels);
        bgImgW_ = (int)w;
        bgImgH_ = (int)h;
        hasBg_ = true;

        float screenAspect = (float)width_ / (float)height_;
        float imgAspect = (float)bgImgW_ / (float)bgImgH_;
        if (imgAspect > screenAspect) {
            bgScaleX_ = screenAspect / imgAspect;
            bgScaleY_ = 1.0f;
            bgOffsetX_ = (1.0f - bgScaleX_) * 0.5f;
            bgOffsetY_ = 0.0f;
        } else {
            bgScaleX_ = 1.0f;
            bgScaleY_ = imgAspect / screenAspect;
            bgOffsetX_ = 0.0f;
            bgOffsetY_ = (1.0f - bgScaleY_) * 0.5f;
        }
        return true;
    }

    void SampleBackgroundToAllLayers() {
        int activeN = (std::max)(1, (std::min)(kMaxDepthLayers, settings_.depthLayers));
        for (int li = 0; li < activeN; ++li) {
            DepthLayer& L = layers_[li];
            L.cellBgColors.assign((size_t)L.cols * L.rows, RGBf{ 0.0f, 0.85f, 0.25f });
            if (!hasBg_ || bgImgW_ <= 0 || bgImgH_ <= 0 || bgPixels_.empty()) continue;

            for (int r = 0; r < L.rows; ++r) {
                float sy = ((r + 0.5f) * L.cellH) / (float)height_;
                float v = sy * bgScaleY_ + bgOffsetY_;
                int py = (std::max)(0, (std::min)(bgImgH_ - 1, (int)(v * bgImgH_)));
                for (int c = 0; c < L.cols; ++c) {
                    float sx = (L.xOffset + (c + 0.5f) * L.cellW) / (float)width_;
                    float u = sx * bgScaleX_ + bgOffsetX_;
                    int px = (std::max)(0, (std::min)(bgImgW_ - 1, (int)(u * bgImgW_)));

                    float sr = 0, sg = 0, sb = 0;
                    int count = 0;
                    for (int dy = -1; dy <= 1; ++dy) {
                        int yy = (std::max)(0, (std::min)(bgImgH_ - 1, py + dy));
                        for (int dx = -1; dx <= 1; ++dx) {
                            int xx = (std::max)(0, (std::min)(bgImgW_ - 1, px + dx));
                            size_t idx = ((size_t)yy * bgImgW_ + xx) * 4;
                            sb += bgPixels_[idx + 0] / 255.0f;
                            sg += bgPixels_[idx + 1] / 255.0f;
                            sr += bgPixels_[idx + 2] / 255.0f;
                            ++count;
                        }
                    }
                    sr /= count; sg /= count; sb /= count;

                    float luma = 0.299f * sr + 0.587f * sg + 0.114f * sb;
                    float satBoost = 1.48f;
                    float br = luma + (sr - luma) * satBoost;
                    float bgc = luma + (sg - luma) * satBoost;
                    float bb = luma + (sb - luma) * satBoost;

                    auto lift = [](float x) {
                        x = (std::max)(0.0f, (std::min)(1.0f, x));
                        return powf(x, 0.72f) * 0.94f + 0.06f;
                    };
                    L.cellBgColors[(size_t)r * L.cols + c] = RGBf{ lift(br), lift(bgc), lift(bb) };
                }
            }
        }
    }

    void SpawnStream(DepthLayer& L, Stream& st, bool initialSpread) {
        const LayerSpec& sp = L.spec;
        st.active = true;
        st.whiteHead = (RandF(0.0f, 1.0f) < 0.24f);
        st.length = settings_.trailLength * sp.trailMult * RandF(0.60f, 1.42f);
        st.baseSpeed = (7.5f + RandF(0.0f, 11.5f)) * sp.speedScale;
        st.depthJitter = RandF(0.78f, 1.15f);
        st.cooldown = 0.0f;
        if (initialSpread) {
            st.headY = RandF(-st.length * 0.45f, (float)L.rows + st.length * 0.45f);
        } else {
            st.headY = RandF(-4.0f, -0.5f);
        }
        st.lastHeadRow = (int)floorf(st.headY);
    }

    void RebuildSimulation() {
        int activeN = (std::max)(1, (std::min)(kMaxDepthLayers, settings_.depthLayers));
        for (int li = 0; li < activeN; ++li) {
            DepthLayer& L = layers_[li];
            L.index = li;
            L.depthT = (activeN == 1) ? 0.78f : ((float)li / (float)(activeN - 1));
            L.spec = ComputeLayerSpec(li, activeN);
            const LayerSpec& sp = L.spec;
            L.cellH = (std::max)(7.0f, settings_.glyphSize * sp.sizeScale);
            // Tight authentic Matrix vertical column spacing
            L.cellW = L.cellH * 0.78f;
            L.xOffset = -sp.xPhase * L.cellW;
            L.cols = (std::max)(12, (int)ceilf((width_ + L.cellW) / L.cellW));
            L.rows = (std::max)(12, (int)ceilf(height_ / L.cellH));

            size_t totalCells = (size_t)L.cols * L.rows;
            L.cellGlyph.resize(totalCells);
            L.cellMutateTimer.resize(totalCells);
            for (size_t i = 0; i < totalCells; ++i) {
                L.cellGlyph[i] = (uint16_t)RandI(0, (std::max)(0, glyphCount_ - 1));
                L.cellMutateTimer[i] = RandF(0.15f, 3.8f);
            }

            L.streams.resize((size_t)L.cols * sp.streamsPerCol);
            float occ = (std::min)(0.98f, settings_.density * sp.densityMult);
            for (int c = 0; c < L.cols; ++c) {
                for (int slot = 0; slot < sp.streamsPerCol; ++slot) {
                    Stream& st = L.streams[c * sp.streamsPerCol + slot];
                    float slotProb = (slot == 0) ? occ : (occ * 0.78f);
                    if (RandF(0.0f, 1.0f) < slotProb) {
                        SpawnStream(L, st, true);
                        if (slot == 1) st.depthJitter *= 0.85f;
                    } else {
                        st.active = false;
                        st.cooldown = RandF(0.05f, 1.4f) / (std::max)(0.25f, occ);
                    }
                }
            }
        }
    }

    void UpdateSimulation(float dt) {
        for (int li = 0; li < kMaxDepthLayers; ++li) {
            if (!IsLayerEnabled(li)) continue;
            const LayerSpec& sp = layers_[li].spec;
            DepthLayer& L = layers_[li];

            // Organic in-place glyph shimmer (deeper layers shimmer slightly slower)
            size_t totalCells = L.cellGlyph.size();
            float mutRate = (0.65f + 0.35f * sp.speedScale) * settings_.mutationRate;
            if (mutRate > 0.001f) {
            for (size_t i = 0; i < totalCells; ++i) {
                L.cellMutateTimer[i] -= dt * mutRate;
                if (L.cellMutateTimer[i] <= 0.0f) {
                    L.cellGlyph[i] = (uint16_t)RandI(0, (std::max)(0, glyphCount_ - 1));
                    L.cellMutateTimer[i] = RandF(0.35f, 4.5f);
                }
            }
            }

            float occ = (std::min)(0.98f, settings_.density * sp.densityMult);
            for (int c = 0; c < L.cols; ++c) {
                for (int slot = 0; slot < sp.streamsPerCol; ++slot) {
                    Stream& st = L.streams[c * sp.streamsPerCol + slot];
                    if (!st.active) {
                        st.cooldown -= dt;
                        if (st.cooldown <= 0.0f) {
                            float prob = (slot == 0) ? occ : (occ * 0.78f);
                            if (RandF(0.0f, 1.0f) < prob) {
                                SpawnStream(L, st, false);
                                if (slot == 1) st.depthJitter *= 0.85f;
                            } else {
                                st.cooldown = RandF(0.08f, 0.90f) / (std::max)(0.25f, occ);
                            }
                        }
                        continue;
                    }

                    st.headY += st.baseSpeed * settings_.speed * dt;
                    int curRow = (int)floorf(st.headY);
                    if (curRow != st.lastHeadRow) {
                        if (curRow >= 0 && curRow < L.rows) {
                            L.cellGlyph[(size_t)curRow * L.cols + c] = (uint16_t)RandI(0, (std::max)(0, glyphCount_ - 1));
                        }
                        st.lastHeadRow = curRow;
                    }

                    if (st.headY - st.length > (float)L.rows + 2.0f) {
                        st.active = false;
                        st.cooldown = RandF(0.01f, 0.85f) / (std::max)(0.15f, settings_.density * sp.densityMult);
                    }
                }
            }
        }
    }

    void ComputeGlyphColor(const DepthLayer& L, int col, int row, int distFromHead, float trailT, float jitter, bool whiteHead,
                           float& r, float& g, float& b, float& a) {
        const LayerSpec& sp = L.spec;
        float depthLum = sp.lumScale * jitter;
        float fade = powf((std::max)(0.0f, 1.0f - trailT), 1.38f);
        float intensity = fade * depthLum;
        a = (std::min)(1.0f, fade * 1.18f * sp.alphaScale);

        if (settings_.colorMode == ColorMode::ClassicGreen) {
            if (distFromHead == 0) {
                float hg = sp.headGlow * jitter;
                if (whiteHead) {
                    // ~24% of streams have the iconic 1999 incandescent white-mint leading glyph
                    float whiteMix = (0.50f + 0.50f * L.depthT);
                    r = (0.42f + 0.86f * whiteMix) * hg;
                    g = (1.22f + 0.38f * whiteMix) * hg;
                    b = (0.54f + 0.80f * whiteMix) * hg;
                } else {
                    // Remaining ~76% have bright mint-emerald heads like the 1999 film opening
                    r = 0.24f * hg;
                    g = 1.24f * hg;
                    b = 0.48f * hg;
                }
                a = sp.alphaScale;
            } else if (distFromHead == 1) {
                r = 0.32f * depthLum;
                g = 1.28f * depthLum;
                b = 0.46f * depthLum;
                a = 0.96f * sp.alphaScale;
            } else {
                // Classic 1999 CRT phosphor emerald (deeper planes slightly cooler/darker teal-green)
                float gVal = (0.24f + 1.08f * fade) * depthLum;
                r = 0.03f * intensity;
                g = gVal;
                b = (0.20f + (L.depthT < 0.35f ? 0.07f : 0.0f)) * intensity;
            }
            return;
        }

        if (settings_.colorMode == ColorMode::VistaBlue) {
            if (distFromHead == 0) {
                float hg = sp.headGlow * jitter;
                float whiteMix = (0.42f + 0.58f * L.depthT);
                r = (0.35f + 0.80f * whiteMix) * hg;
                g = (0.95f + 0.48f * whiteMix) * hg;
                b = (1.20f + 0.42f * whiteMix) * hg;
                a = sp.alphaScale;
            } else if (distFromHead == 1) {
                r = 0.30f * depthLum;
                g = 0.98f * depthLum;
                b = 1.36f * depthLum;
                a = 0.96f * sp.alphaScale;
            } else {
                r = 0.04f * intensity;
                g = (0.38f + 0.56f * fade) * depthLum;
                b = (0.68f + 0.52f * fade) * depthLum;
            }
            return;
        }

        if (settings_.colorMode == ColorMode::WallpaperRecreation) {
            size_t cidx = (size_t)row * L.cols + col;
            RGBf wc = (cidx < L.cellBgColors.size()) ? L.cellBgColors[cidx] : RGBf{ 0.0f, 0.85f, 0.25f };
            // Depth-stratified wallpaper luminance: deep layers fill shadows/midtones, foreground planes sparkle on highlights
            float layerBoost = (1.20f + 0.42f * L.depthT);
            if (distFromHead == 0) {
                float hg = sp.headGlow * jitter;
                float spec = (0.24f + 0.34f * L.depthT);
                r = (spec + 0.95f * wc.r) * hg;
                g = (spec + 0.95f * wc.g) * hg;
                b = (spec + 0.95f * wc.b) * hg;
                a = sp.alphaScale;
            } else if (distFromHead == 1) {
                r = (0.16f + 1.15f * wc.r) * depthLum * layerBoost * 0.85f;
                g = (0.16f + 1.15f * wc.g) * depthLum * layerBoost * 0.85f;
                b = (0.16f + 1.15f * wc.b) * depthLum * layerBoost * 0.85f;
                a = 0.96f * sp.alphaScale;
            } else {
                float mult = (0.36f + 1.05f * fade) * depthLum * layerBoost;
                r = wc.r * mult;
                g = wc.g * mult;
                b = wc.b * mult;
            }
            return;
        }

        // CustomColor
        float cr = GetRValue(settings_.customColor) / 255.0f;
        float cg = GetGValue(settings_.customColor) / 255.0f;
        float cb = GetBValue(settings_.customColor) / 255.0f;
        if (distFromHead == 0) {
            float hg = sp.headGlow * jitter;
            float spec = (0.28f + 0.38f * L.depthT);
            r = (spec + 0.80f * cr) * hg;
            g = (spec + 0.80f * cg) * hg;
            b = (spec + 0.80f * cb) * hg;
            a = sp.alphaScale;
        } else if (distFromHead == 1) {
            r = (0.20f + 1.05f * cr) * depthLum;
            g = (0.20f + 1.05f * cg) * depthLum;
            b = (0.20f + 1.05f * cb) * depthLum;
            a = 0.96f * sp.alphaScale;
        } else {
            float mult = (0.30f + 1.05f * fade) * depthLum;
            r = cr * mult;
            g = cg * mult;
            b = cb * mult;
        }
    }

    void RenderFrame() {
        // Emit all enabled depth layers strictly back-to-front (Layer 0 -> Layer 4)
        instances_.clear();
        float invCols = 1.0f / (float)atlasCols_;
        float invRows = 1.0f / (float)atlasRows_;

        for (int li = 0; li < kMaxDepthLayers; ++li) {
            if (!IsLayerEnabled(li)) continue;
            const LayerSpec& sp = layers_[li].spec;
            const DepthLayer& L = layers_[li];

            for (int c = 0; c < L.cols; ++c) {
                float x = L.xOffset + c * L.cellW;
                for (int slot = 0; slot < sp.streamsPerCol; ++slot) {
                    const Stream& st = L.streams[c * sp.streamsPerCol + slot];
                    if (!st.active) continue;

                    int headRow = (int)floorf(st.headY);
                    int tailRow = (int)floorf(st.headY - st.length);
                    int rStart = (std::max)(0, tailRow);
                    int rEnd = (std::min)(L.rows - 1, headRow);

                    for (int r = rStart; r <= rEnd; ++r) {
                        int dist = headRow - r;
                        float trailT = (float)dist / (std::max)(1.0f, st.length);
                        if (trailT >= 1.0f) continue;

                        uint16_t gi = L.cellGlyph[(size_t)r * L.cols + c];
                        int gx = gi % atlasCols_;
                        int gy = gi / atlasCols_;

                        GlyphInstance inst;
                        inst.x = x;
                        inst.y = r * L.cellH;
                        inst.w = L.cellW * 1.00f;
                        inst.h = L.cellH * 0.96f;
                        float padU = invCols * 0.05f;
                        float padV = invRows * 0.05f;
                        inst.u0 = gx * invCols + padU;
                        inst.v0 = gy * invRows + padV;
                        inst.u1 = (gx + 1) * invCols - padU;
                        inst.v1 = (gy + 1) * invRows - padV;
                        ComputeGlyphColor(L, c, r, dist, trailT, st.depthJitter, st.whiteHead, inst.r, inst.g, inst.b, inst.a);
                        instances_.push_back(inst);
                    }
                }
            }
        }

        if (!instances_.empty()) {
            if (EnsureInstanceBuffer(instances_.size())) {
                D3D11_MAPPED_SUBRESOURCE mapped = {};
                if (SUCCEEDED(ctx_->Map(instanceVB_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
                    memcpy(mapped.pData, instances_.data(), instances_.size() * sizeof(GlyphInstance));
                    ctx_->Unmap(instanceVB_.Get(), 0);
                }
            }
        }

        auto updateCB = [&](int blurHoriz, float texelX, float texelY) {
            D3D11_MAPPED_SUBRESOURCE m = {};
            if (SUCCEEDED(ctx_->Map(screenCB_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
                ScreenCB cb = {};
                cb.screenW = (float)width_;
                cb.screenH = (float)height_;
                cb.bgScaleX = bgScaleX_;
                cb.bgScaleY = bgScaleY_;
                cb.bgOffsetX = bgOffsetX_;
                cb.bgOffsetY = bgOffsetY_;
                cb.bgOpacity = (settings_.bgSource == BgSource::None) ? 0.0f : settings_.bgOpacity;
                cb.bloomStrength = settings_.bloom;
                cb.hasBg = (hasBg_ && settings_.bgSource != BgSource::None) ? 1 : 0;
                cb.blurHorizontal = blurHoriz;
                cb.texelX = texelX;
                cb.texelY = texelY;
                memcpy(m.pData, &cb, sizeof(cb));
                ctx_->Unmap(screenCB_.Get(), 0);
            }
        };

        ID3D11ShaderResourceView* nullSRVs[4] = { nullptr, nullptr, nullptr, nullptr };
        ID3D11SamplerState* samplers[2] = { linearSampler_.Get(), glyphSampler_.Get() };
        ctx_->PSSetSamplers(0, 2, samplers);

        // --- PASS 1: Render All Depth Planes Back-to-Front into HDR rainRT ---
        D3D11_VIEWPORT vpFull = { 0, 0, (float)width_, (float)height_, 0.0f, 1.0f };
        ctx_->RSSetViewports(1, &vpFull);
        float clearZero[4] = { 0, 0, 0, 0 };
        ctx_->ClearRenderTargetView(rainRTV_.Get(), clearZero);
        ID3D11RenderTargetView* rtvRain = rainRTV_.Get();
        ctx_->OMSetRenderTargets(1, &rtvRain, nullptr);

        float blendFactor[4] = { 0, 0, 0, 0 };
        ctx_->OMSetBlendState(alphaBlendState_.Get(), blendFactor, 0xFFFFFFFF);
        updateCB(0, 1.0f / width_, 1.0f / height_);
        ID3D11Buffer* cbs[1] = { screenCB_.Get() };
        ctx_->VSSetConstantBuffers(0, 1, cbs);
        ctx_->PSSetConstantBuffers(0, 1, cbs);

        if (!instances_.empty()) {
            ctx_->IASetInputLayout(glyphLayout_.Get());
            UINT stride = sizeof(GlyphInstance), offset = 0;
            ID3D11Buffer* vb = instanceVB_.Get();
            ctx_->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
            ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            ctx_->VSSetShader(glyphVS_.Get(), nullptr, 0);
            ctx_->PSSetShader(glyphPS_.Get(), nullptr, 0);
            ID3D11ShaderResourceView* srvs[1] = { atlasSRV_.Get() };
            ctx_->PSSetShaderResources(0, 1, srvs);
            ctx_->DrawInstanced(4, (UINT)instances_.size(), 0, 0);
        }

        // Disable blending for fullscreen post-processing
        ctx_->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFF);
        ctx_->IASetInputLayout(nullptr);
        ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx_->VSSetShader(fullVS_.Get(), nullptr, 0);

        // --- PASS 2-4: Separable 13-tap Gaussian Bloom ---
        if (settings_.bloom > 0.01f) {
            D3D11_VIEWPORT vpBloom = { 0, 0, (float)bloomW_, (float)bloomH_, 0.0f, 1.0f };
            ctx_->RSSetViewports(1, &vpBloom);
            ctx_->PSSetShaderResources(0, 4, nullSRVs);

            ID3D11RenderTargetView* rtvA = bloomRTVA_.Get();
            ctx_->OMSetRenderTargets(1, &rtvA, nullptr);
            updateCB(0, 1.0f / width_, 1.0f / height_);
            ctx_->PSSetShader(downsamplePS_.Get(), nullptr, 0);
            ID3D11ShaderResourceView* rainSrv = rainSRV_.Get();
            ctx_->PSSetShaderResources(2, 1, &rainSrv);
            ctx_->Draw(3, 0);

            ctx_->PSSetShaderResources(0, 4, nullSRVs);
            ID3D11RenderTargetView* rtvB = bloomRTVB_.Get();
            ctx_->OMSetRenderTargets(1, &rtvB, nullptr);
            updateCB(1, 1.0f / bloomW_, 1.0f / bloomH_);
            ctx_->PSSetShader(blurPS_.Get(), nullptr, 0);
            ID3D11ShaderResourceView* srvA = bloomSRVA_.Get();
            ctx_->PSSetShaderResources(3, 1, &srvA);
            ctx_->Draw(3, 0);

            ctx_->PSSetShaderResources(0, 4, nullSRVs);
            ctx_->OMSetRenderTargets(1, &rtvA, nullptr);
            updateCB(0, 1.0f / bloomW_, 1.0f / bloomH_);
            ID3D11ShaderResourceView* srvB = bloomSRVB_.Get();
            ctx_->PSSetShaderResources(3, 1, &srvB);
            ctx_->Draw(3, 0);
        }

        // --- PASS 5: Final Composite ---
        ctx_->PSSetShaderResources(0, 4, nullSRVs);
        ctx_->RSSetViewports(1, &vpFull);
        ID3D11RenderTargetView* bbRTV = backbufferRTV_.Get();
        ctx_->OMSetRenderTargets(1, &bbRTV, nullptr);
        updateCB(0, 1.0f / width_, 1.0f / height_);
        ctx_->PSSetShader(compositePS_.Get(), nullptr, 0);

        ID3D11ShaderResourceView* compSRVs[4] = {
            atlasSRV_.Get(),
            bgSRV_.Get(),
            rainSRV_.Get(),
            bloomSRVA_.Get()
        };
        ctx_->PSSetShaderResources(0, 4, compSRVs);
        ctx_->Draw(3, 0);
        ctx_->PSSetShaderResources(0, 4, nullSRVs);

        if (swapChain_) { swapChain_->Present(0, 0); }
        if (dcompDevice_) { dcompDevice_->Commit(); }
    }
};
