#include "ThermalGlitchEffect.hpp"

#ifdef _WIN32
#include <d3dcompiler.h>
#include <algorithm>
#include <climits>
#include <cstring>

namespace tpfan {

namespace {

constexpr const char kThermalGlitchHlsl[] = R"HLSL(
Texture2D InputTexture : register(t0);
SamplerState InputSampler : register(s0);

cbuffer constants : register(b0) {
    float uTime;
    float uIntensity;
    float uWidth;
    float uHeight;
};

float hash12(float2 p) {
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float4 main(
    float4 clipPos : SV_POSITION,
    float4 scenePos : SCENE_POSITION,
    float4 texel0 : TEXCOORD0
) : SV_TARGET {
    float2 uv = texel0.xy;
    float2 texel = max(abs(texel0.zw), float2(0.00025, 0.00025));

    if (uIntensity <= 0.001) {
        return InputTexture.Sample(InputSampler, uv);
    }

    float yPx = scenePos.y;
    float xPx = scenePos.x;
    float timeStep = floor(uTime * 16.0);

    // Subtle horizontal scanline band displacement
    float bandLarge = floor(yPx / 18.0);
    float bandFine  = floor(yPx / 5.0);
    float nLarge = hash12(float2(bandLarge, timeStep));
    float nFine  = hash12(float2(bandFine, timeStep * 1.7 + 19.0));

    float shiftPx = 0.0;
    if (nLarge > (0.86 - 0.14 * uIntensity)) {
        shiftPx += (nLarge - 0.5) * 20.0 * uIntensity;
    }
    if (nFine > (0.91 - 0.09 * uIntensity)) {
        shiftPx += (nFine - 0.5) * 14.0 * uIntensity;
    }

    float2 minUv = texel;
    float2 maxUv = float2(1.0, 1.0) - texel;
    float2 shiftedUv = uv + float2(shiftPx * texel.x, 0.0);

    // Subtle RGB chromatic split inside displaced bands
    float chromaPx = (0.65 + abs(shiftPx) * 0.35) * uIntensity;
    float2 uvR = clamp(shiftedUv + float2(chromaPx * texel.x, 0.0), minUv, maxUv);
    float2 uvG = clamp(shiftedUv, minUv, maxUv);
    float2 uvB = clamp(shiftedUv - float2(chromaPx * texel.x, 0.0), minUv, maxUv);

    float r = InputTexture.Sample(InputSampler, uvR).r;
    float4 gSample = InputTexture.Sample(InputSampler, uvG);
    float b = InputTexture.Sample(InputSampler, uvB).b;
    float4 col = float4(r, gSample.g, b, gSample.a);

    // Rare 2px horizontal data-corruption digital bit slivers
    float bitSeed = hash12(float2(floor(yPx * 0.5), timeStep * 3.1));
    float blockSeed = hash12(float2(floor(xPx / 44.0), bandFine + timeStep));
    if (bitSeed > (0.974 - 0.024 * uIntensity) && blockSeed > 0.72) {
        float3 corruptTint = (blockSeed > 0.86)
            ? float3(1.0, 0.16, 0.24)
            : float3(0.0, 0.94, 1.0);
        col.rgb = lerp(col.rgb, corruptTint, 0.26 * uIntensity);
    }

    // Subtle CRT micro-scanline modulation during burst
    float scan = 1.0 - (0.045 * uIntensity) * step(0.5, frac(yPx * 0.5));
    col.rgb *= scan;
    return col;
}
)HLSL";

constexpr wchar_t kEffectXml[] =
    L"<?xml version='1.0'?>"
    L"<Effect>"
    L"  <Property name='DisplayName' type='string' value='TPFanCtrl3 Thermal Glitch'/>"
    L"  <Property name='Author' type='string' value='TPFanCtrl3'/>"
    L"  <Property name='Category' type='string' value='Stylize'/>"
    L"  <Property name='Description' type='string' value='Screen-space thermal data corruption glitch shader'/>"
    L"  <Inputs>"
    L"    <Input name='Source'/>"
    L"  </Inputs>"
    L"  <Property name='Time' type='float'>"
    L"    <Property name='DisplayName' type='string' value='Time'/>"
    L"    <Property name='Min' type='float' value='0.0'/>"
    L"    <Property name='Max' type='float' value='1000000.0'/>"
    L"    <Property name='Default' type='float' value='0.0'/>"
    L"  </Property>"
    L"  <Property name='Intensity' type='float'>"
    L"    <Property name='DisplayName' type='string' value='Intensity'/>"
    L"    <Property name='Min' type='float' value='0.0'/>"
    L"    <Property name='Max' type='float' value='1.0'/>"
    L"    <Property name='Default' type='float' value='0.0'/>"
    L"  </Property>"
    L"</Effect>";

class ThermalGlitchEffect final : public ID2D1EffectImpl, public ID2D1DrawTransform {
public:
    static HRESULT CALLBACK CreateEffect(IUnknown** ppEffectImpl) {
        if (!ppEffectImpl) return E_INVALIDARG;
        *ppEffectImpl = static_cast<ID2D1EffectImpl*>(new ThermalGlitchEffect());
        return (*ppEffectImpl) ? S_OK : E_OUTOFMEMORY;
    }

    // IUnknown
    IFACEMETHODIMP_(ULONG) AddRef() override {
        return static_cast<ULONG>(InterlockedIncrement(&refCount_));
    }

    IFACEMETHODIMP_(ULONG) Release() override {
        const LONG count = InterlockedDecrement(&refCount_);
        if (count == 0) {
            delete this;
            return 0;
        }
        return static_cast<ULONG>(count);
    }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppOutput) override {
        if (!ppOutput) return E_INVALIDARG;
        *ppOutput = nullptr;
        if (riid == __uuidof(ID2D1EffectImpl)) {
            *ppOutput = static_cast<ID2D1EffectImpl*>(this);
        } else if (riid == __uuidof(ID2D1DrawTransform)) {
            *ppOutput = static_cast<ID2D1DrawTransform*>(this);
        } else if (riid == __uuidof(ID2D1Transform)) {
            *ppOutput = static_cast<ID2D1Transform*>(this);
        } else if (riid == __uuidof(ID2D1TransformNode)) {
            *ppOutput = static_cast<ID2D1TransformNode*>(this);
        } else if (riid == __uuidof(IUnknown)) {
            *ppOutput = static_cast<ID2D1EffectImpl*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    // ID2D1EffectImpl
    IFACEMETHODIMP Initialize(ID2D1EffectContext* effectContext, ID2D1TransformGraph* transformGraph) override {
        if (!effectContext || !transformGraph) return E_INVALIDARG;

        if (!effectContext->IsShaderLoaded(kGuidThermalGlitchShader)) {
            using D3DCompileFn = HRESULT(WINAPI*)(
                LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*,
                LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
            HMODULE hCompiler = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!hCompiler) {
                hCompiler = LoadLibraryW(L"d3dcompiler_47.dll");
            }
            if (!hCompiler) {
                OutputDebugStringA("[TPFanCtrl3] d3dcompiler_47.dll absent; running HUD without glitch shader.\n");
                return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
            }
            auto compileFn = reinterpret_cast<D3DCompileFn>(GetProcAddress(hCompiler, "D3DCompile"));
            if (!compileFn) {
                FreeLibrary(hCompiler);
                return E_FAIL;
            }

            auto reportCompileFailure = [](const char* profile, ID3DBlob* err) {
                if (!err) return;
                OutputDebugStringA("[TPFanCtrl3] D3DCompile ");
                OutputDebugStringA(profile);
                OutputDebugStringA(" failed:\n");
                OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
            };

            ID3DBlob* psBlob = nullptr;
            ID3DBlob* errBlob = nullptr;
            HRESULT hr = compileFn(
                kThermalGlitchHlsl,
                sizeof(kThermalGlitchHlsl) - 1,
                "ThermalGlitch.hlsl",
                nullptr,
                nullptr,
                "main",
                "ps_4_0",
                D3DCOMPILE_OPTIMIZATION_LEVEL3,
                0,
                &psBlob,
                &errBlob);
            if (FAILED(hr) || !psBlob) {
                reportCompileFailure("ps_4_0", errBlob);
                if (errBlob) { errBlob->Release(); errBlob = nullptr; }
                if (psBlob) { psBlob->Release(); psBlob = nullptr; }
                hr = compileFn(
                    kThermalGlitchHlsl,
                    sizeof(kThermalGlitchHlsl) - 1,
                    "ThermalGlitch.hlsl",
                    nullptr,
                    nullptr,
                    "main",
                    "ps_4_0_level_9_3",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3,
                    0,
                    &psBlob,
                    &errBlob);
            }
            if (FAILED(hr) || !psBlob) {
                reportCompileFailure("ps_4_0_level_9_3", errBlob);
                if (errBlob) { errBlob->Release(); errBlob = nullptr; }
                if (psBlob) { psBlob->Release(); psBlob = nullptr; }
                FreeLibrary(hCompiler);
                return FAILED(hr) ? hr : E_FAIL;
            }
            if (errBlob) { errBlob->Release(); errBlob = nullptr; }

            hr = effectContext->LoadPixelShader(
                kGuidThermalGlitchShader,
                static_cast<const BYTE*>(psBlob->GetBufferPointer()),
                static_cast<UINT32>(psBlob->GetBufferSize()));
            psBlob->Release();
            FreeLibrary(hCompiler);
            if (FAILED(hr)) return hr;
        }

        return transformGraph->SetSingleTransformNode(this);
    }

    IFACEMETHODIMP PrepareForRender(D2D1_CHANGE_TYPE changeType) override {
        (void)changeType;
        if (drawInfo_) {
            return drawInfo_->SetPixelShaderConstantBuffer(
                reinterpret_cast<const BYTE*>(&constants_), sizeof(constants_));
        }
        return S_OK;
    }

    IFACEMETHODIMP SetGraph(ID2D1TransformGraph* transformGraph) override {
        (void)transformGraph;
        return E_NOTIMPL;
    }

    // ID2D1TransformNode
    IFACEMETHODIMP_(UINT32) GetInputCount() const override {
        return 1;
    }

    // ID2D1Transform
    IFACEMETHODIMP MapOutputRectToInputRects(
        const D2D1_RECT_L* pOutputRect,
        D2D1_RECT_L* pInputRects,
        UINT32 inputRectsCount) const override {
        if (!pOutputRect || !pInputRects || inputRectsCount != 1) return E_INVALIDARG;
        D2D1_RECT_L r = *pOutputRect;
        r.left = (r.left > LONG_MIN + 32) ? (r.left - 32) : LONG_MIN;
        r.right = (r.right < LONG_MAX - 32) ? (r.right + 32) : LONG_MAX;
        pInputRects[0] = r;
        return S_OK;
    }

    IFACEMETHODIMP MapInputRectsToOutputRect(
        const D2D1_RECT_L* pInputRects,
        const D2D1_RECT_L* pInputOpaqueSubRects,
        UINT32 inputRectCount,
        D2D1_RECT_L* pOutputRect,
        D2D1_RECT_L* pOutputOpaqueSubRect) override {
        (void)pInputOpaqueSubRects;
        if (!pInputRects || !pOutputRect || !pOutputOpaqueSubRect || inputRectCount != 1) {
            return E_INVALIDARG;
        }
        *pOutputRect = pInputRects[0];
        *pOutputOpaqueSubRect = D2D1::RectL(0, 0, 0, 0);
        constants_.width = static_cast<float>(std::max<LONG>(1, pInputRects[0].right - pInputRects[0].left));
        constants_.height = static_cast<float>(std::max<LONG>(1, pInputRects[0].bottom - pInputRects[0].top));
        return S_OK;
    }

    IFACEMETHODIMP MapInvalidRect(
        UINT32 inputIndex,
        D2D1_RECT_L invalidInputRect,
        D2D1_RECT_L* pInvalidOutputRect) const override {
        (void)inputIndex;
        if (!pInvalidOutputRect) return E_INVALIDARG;
        D2D1_RECT_L r = invalidInputRect;
        r.left = (r.left > LONG_MIN + 32) ? (r.left - 32) : LONG_MIN;
        r.right = (r.right < LONG_MAX - 32) ? (r.right + 32) : LONG_MAX;
        *pInvalidOutputRect = r;
        return S_OK;
    }

    // ID2D1DrawTransform
    IFACEMETHODIMP SetDrawInfo(ID2D1DrawInfo* drawInfo) override {
        if (drawInfo_) {
            drawInfo_->Release();
            drawInfo_ = nullptr;
        }
        drawInfo_ = drawInfo;
        if (drawInfo_) {
            drawInfo_->AddRef();
            const D2D1_INPUT_DESCRIPTION inputDesc{D2D1_FILTER_MIN_MAG_MIP_LINEAR, 1};
            drawInfo_->SetInputDescription(0, inputDesc);
            return drawInfo_->SetPixelShader(kGuidThermalGlitchShader, D2D1_PIXEL_OPTIONS_NONE);
        }
        return S_OK;
    }

    // Property Bindings
    static HRESULT CALLBACK SetTimeProp(IUnknown* effect, const BYTE* data, UINT32 dataSize) {
        if (!effect || !data || dataSize != sizeof(float)) return E_INVALIDARG;
        auto* self = static_cast<ThermalGlitchEffect*>(static_cast<ID2D1EffectImpl*>(effect));
        std::memcpy(&self->constants_.time, data, sizeof(float));
        return S_OK;
    }

    static HRESULT CALLBACK GetTimeProp(const IUnknown* effect, BYTE* data, UINT32 dataSize, UINT32* actualSize) {
        if (actualSize) *actualSize = sizeof(float);
        if (!data) return S_OK;
        if (!effect || dataSize < sizeof(float)) return E_INVALIDARG;
        const auto* self = static_cast<const ThermalGlitchEffect*>(static_cast<const ID2D1EffectImpl*>(effect));
        std::memcpy(data, &self->constants_.time, sizeof(float));
        return S_OK;
    }

    static HRESULT CALLBACK SetIntensityProp(IUnknown* effect, const BYTE* data, UINT32 dataSize) {
        if (!effect || !data || dataSize != sizeof(float)) return E_INVALIDARG;
        auto* self = static_cast<ThermalGlitchEffect*>(static_cast<ID2D1EffectImpl*>(effect));
        float val = 0.0f;
        std::memcpy(&val, data, sizeof(float));
        self->constants_.intensity = std::clamp(val, 0.0f, 1.0f);
        return S_OK;
    }

    static HRESULT CALLBACK GetIntensityProp(const IUnknown* effect, BYTE* data, UINT32 dataSize, UINT32* actualSize) {
        if (actualSize) *actualSize = sizeof(float);
        if (!data) return S_OK;
        if (!effect || dataSize < sizeof(float)) return E_INVALIDARG;
        const auto* self = static_cast<const ThermalGlitchEffect*>(static_cast<const ID2D1EffectImpl*>(effect));
        std::memcpy(data, &self->constants_.intensity, sizeof(float));
        return S_OK;
    }

private:
    ThermalGlitchEffect() = default;
    ~ThermalGlitchEffect() {
        if (drawInfo_) {
            drawInfo_->Release();
            drawInfo_ = nullptr;
        }
    }

    struct ShaderConstants {
        float time = 0.0f;
        float intensity = 0.0f;
        float width = 1280.0f;
        float height = 800.0f;
    };

    volatile LONG refCount_ = 1;
    ID2D1DrawInfo* drawInfo_ = nullptr;
    ShaderConstants constants_{};
};

} // namespace

HRESULT RegisterThermalGlitchEffect(ID2D1Factory1* factory) {
    if (!factory) return E_INVALIDARG;
    const D2D1_PROPERTY_BINDING bindings[] = {
        {L"Time", &ThermalGlitchEffect::SetTimeProp, &ThermalGlitchEffect::GetTimeProp},
        {L"Intensity", &ThermalGlitchEffect::SetIntensityProp, &ThermalGlitchEffect::GetIntensityProp}
    };
    return factory->RegisterEffectFromString(
        kClsidThermalGlitchEffect,
        kEffectXml,
        bindings,
        static_cast<UINT32>(sizeof(bindings) / sizeof(bindings[0])),
        &ThermalGlitchEffect::CreateEffect);
}

} // namespace tpfan
#endif
