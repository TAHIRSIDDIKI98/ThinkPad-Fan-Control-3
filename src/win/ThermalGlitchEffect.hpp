#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1_1.h>
#include <d2d1effectauthor.h>
#include <cstdint>

namespace tpfan {

inline constexpr GUID kClsidThermalGlitchEffect = {
    0x7b3e42f1, 0x9c82, 0x4b1a, {0xa4, 0x71, 0x62, 0x5c, 0x8f, 0x19, 0xd0, 0x33}
};

inline constexpr GUID kGuidThermalGlitchShader = {
    0x7b3e42f2, 0x9c82, 0x4b1a, {0xa4, 0x71, 0x62, 0x5c, 0x8f, 0x19, 0xd0, 0x33}
};

enum class ThermalGlitchProp : UINT32 {
    Time = 0,
    Intensity = 1
};

HRESULT RegisterThermalGlitchEffect(ID2D1Factory1* factory);

} // namespace tpfan
#endif
