# TPFanCtrl3 — Windows 11 Build, Test & Debugging Playbook

Use these exact commands on your Windows 11 machine. Do NOT invent flags or install third-party package managers.

---

## 1. Prerequisites Check (PowerShell)

Open **Developer PowerShell for VS 2022** (or standard PowerShell with VS 2022 Build Tools in `PATH`) and run:

```powershell
cmake --version          # Must be >= 3.25 (required for CMAKE_CXX_STANDARD 26)
cl.exe                   # Must show Microsoft C/C++ Optimizing Compiler (x64, VS 2022 17.10+ or VS 2026)
msbuild -version         # Must show MSBuild 17.10+ (or 18.x)
where.exe dumpbin        # Used to verify static /MT CRT linkage
```

Required Visual Studio 2022 (17.10+) or Visual Studio 2026 workload:
- **Desktop development with C++**
- **Windows 10 or Windows 11 SDK (10.0.19041.0 or newer)**
- **MSVC v143 (17.10+) or newer C++ x64/x86 build tools** (and optional ARM64 tools if cross-compiling for Snapdragon X)
- Build standard: **C++26** (`CMAKE_CXX_STANDARD 26` in `CMakeLists.txt`, `<LanguageStandard>stdcpplatest</LanguageStandard>` + `/Zc:__cplusplus` in `TPFanCtrl3.vcxproj`)

---

## 2. Phase 1 — Clean CMake Release Build (x64)

```powershell
cmake --preset x64-release
cmake --build --preset x64-release --clean-first
```

Expected outputs:
- `build\x64\Release\TPFanCtrl3.exe`
- `build\x64\Release\tpfanctrl3_tests.exe`

**Pass criterion**: **0 errors** and **0 warnings** under `/W4`.

Also verify Visual Studio Solution build:

```powershell
msbuild TPFanCtrl3.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m
```

Expected output:
- `bin\x64\Release\TPFanCtrl3.exe`

---

## 3. Phase 2 — Unit Tests & Zero-Dependency Verification

Run the C++26 core & HAL test suite:

```powershell
ctest --test-dir build\x64 -C Release --output-on-failure
```

Expected output:
```text
All TPFanCtrl3 C++26 core unit tests passed.
100% tests passed, 0 tests failed out of 1
```

Verify static CRT (`/MT`) linkage (MUST NOT depend on `VCRUNTIME140.dll` or `MSVCP140.dll`):

```powershell
dumpbin /dependents build\x64\Release\TPFanCtrl3.exe
```

Inspect the DLL list:
- **ALLOWED**: Standard built-in Windows 10/11 OS DLLs (`KERNEL32.dll`, `USER32.dll`, `GDI32.dll`, `ADVAPI32.dll`, `SHELL32.dll`, `COMCTL32.dll`, `COMDLG32.dll`, `OLE32.dll`, `OLEAUT32.dll`, `POWRPROF.dll`, `D2D1.dll`, `D3D11.dll`, `DXGI.dll`, `D3DCOMPILER_47.dll`, `DWRITE.dll`, `DWMAPI.dll`).
- **FORBIDDEN**: `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll`, `MSVCP140.dll`, `ucrtbase.dll` (if any of these appear, `/MT` was broken — fix immediately in `CMakeLists.txt` / `TPFanCtrl3.vcxproj`).

---

## 4. Known MSVC `/W4` & Windows SDK Pitfalls (Exact Fix Recipes)

Because the Windows translation units have not yet been compiled with MSVC, check for these exact issues first if `cmake --build` reports any error or warning:

### Pitfall A: `D2D1_PROPERTY_BINDING` / `ID2D1EffectImpl` / `d2d1effectauthor.h`
- File: `src/win/ThermalGlitchEffect.hpp` and `src/win/ThermalGlitchEffect.cpp`.
- If MSVC complains about `D2D1_INPUT_DESCRIPTION`, `D2D1_PIXEL_OPTIONS_NONE`, `ID2D1DrawTransform`, or `D2D1_PROPERTY_BINDING`:
  - Ensure `#include <d2d1_1.h>` is included BEFORE `#include <d2d1effectauthor.h>` and `#include <d2d1effecthelpers.h>` (both are standard Windows 10/11 SDK headers).
  - Verify `kClsidThermalGlitchEffect` and `kGuidThermalGlitchShader` linkage with `dxguid.lib` (already linked in `CMakeLists.txt` and `TPFanCtrl3.vcxproj`).

### Pitfall B: `GetDpiForWindow` Header / Linker
- Files: `ModernConsoleWindow.cpp`, `MiniHudWindow.cpp`, `ClassicDialogWindow.cpp`, `TrayIconHost.cpp`.
- `GetDpiForWindow` is declared in `<winuser.h>` (via `<windows.h>`) when `NTDDI_VERSION >= NTDDI_WIN10_RS1` (default on Windows 10/11 SDK) and exported by `user32.lib`.
- If an older SDK define hides it, add `target_compile_definitions(TPFanCtrl3 PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00)` in `CMakeLists.txt` and `_WIN32_WINNT=0x0A00;WINVER=0x0A00;` in `TPFanCtrl3.vcxproj`.

### Pitfall C: `d2d1.lib` / `D2D1CreateFactory` with `ID2D1Factory1`
- File: `src/win/ModernConsoleWindow.cpp` lines 86–92.
- Check overload resolution on `D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, reinterpret_cast<void**>(&d2dFactory_))`.
- If MSVC prefers `D2D1_FACTORY_OPTIONS` pointer: pass `const D2D1_FACTORY_OPTIONS opts{};` and `&opts` instead of `nullptr`.

### Pitfall D: MSVC `/W4` Warnings (`C4100`, `C4244`, `C4389`, `C4458`, `C4996`)
- `C4100` (unreferenced formal parameter): cast `(void)param;` or omit parameter name in definition.
- `C4244` / `C4267` (narrowing conversion): add explicit `static_cast<...>`.
- `C4996` (deprecated CRT): use `std::snprintf`, `swprintf_s`, `wcsncpy_s`, `wcscpy_s` (already used throughout).
- `C4458` (local variable hides class member): rename the local variable.
- **NEVER** silence warnings globally with `/W0` or `#pragma warning(disable: ...)` unless strictly unavoidable for a Windows SDK header bug.

### Pitfall E: `ThermalGlitchEffect` Pixel Shader `D3DCompile` vs HLSL Semantics
- File: `src/win/ThermalGlitchEffect.cpp`.
- Direct2D custom pixel shaders (`ID2D1DrawTransform`) expect the input signature:
  ```hlsl
  float4 main(
      float4 clipPos : SV_POSITION,
      float4 scenePos : SCENE_POSITION,
      float4 texel0 : TEXCOORD0
  ) : SV_TARGET
  ```
- **IMPORTANT RUNTIME CHECK**: When running `Stress (100%)` in Sandbox mode:
  1. If `glitchEffect_` is `nullptr` after `rt_->CreateEffect(kClsidThermalGlitchEffect, &glitchEffect_)`, log the exact `HRESULT` and `errorBlob` string from `D3DCompile` via `OutputDebugStringA` to see why HLSL compilation or `LoadPixelShader` failed.
  2. Common Direct2D shader nuance: Direct2D `D2D1Effect` pixel shaders compiled with `ps_4_0` sometimes require the `D2D_INPUT_COUNT` / standard `Texture2D InputTexture : register(t0); SamplerState InputSampler : register(s0);` layout AND `cbuffer constants : register(b0)` aligned to 16 bytes (ours is 4 floats = 16 bytes, which is exact!).
  3. Verify `texel0.xy` (UV) and `texel0.zw` (texel delta `dUV/dPixel`). If `texel0.zw` is 0 on a WARP driver, our shader already guards it with `max(abs(texel0.zw), float2(0.00025, 0.00025))` — or you can use `float2(1.0 / max(uWidth, 1.0), 1.0 / max(uHeight, 1.0))` if the offset looks too wide/narrow.

### Pitfall F: C++26 (`CMAKE_CXX_STANDARD 26` / `/std:c++latest`) on Older CMake or VS Toolsets
- `CMakeLists.txt` requires `CMake >= 3.25` (the first version supporting `CMAKE_CXX_STANDARD 26`, which automatically passes `/std:c++latest` on MSVC).
- `TPFanCtrl3.vcxproj` uses `<LanguageStandard>stdcpplatest</LanguageStandard>` + `/Zc:__cplusplus`.
- If `cmake --preset x64-release` complains about `CMAKE_CXX_STANDARD 26` not being supported: upgrade CMake to `3.25+` (bundled in Visual Studio 2022 17.6+ and VS 2026) rather than downgrading the codebase.
- If MSVC reports missing `std::to_underlying` or `std::string::contains`: verify Visual Studio 2022 is updated to `17.10+` (or VS 2026) and that `<utility>` / `<string>` are included and `/std:c++latest` is active in the compiler command line.

---

## 5. Optional Hardening: Dynamic `d3dcompiler_47.dll` Loading (Zero Missing-DLL Risk)

If `dumpbin /dependents` shows `D3DCOMPILER_47.dll` and you want `TPFanCtrl3.exe` to launch even on stripped Windows LTSC / Sandbox images that lack `d3dcompiler_47.dll`:
1. In `src/win/ThermalGlitchEffect.cpp`, remove `#pragma comment(lib, "d3dcompiler.lib")` and load `D3DCompile` dynamically:
   ```cpp
   using D3DCompileFn = HRESULT(WINAPI*)(
       LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*,
       LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
   HMODULE hCompiler = LoadLibraryW(L"d3dcompiler_47.dll");
   auto compileFn = hCompiler ? reinterpret_cast<D3DCompileFn>(GetProcAddress(hCompiler, "D3DCompile")) : nullptr;
   ```
   (Keep `hCompiler` alive in a static helper or call `FreeLibrary(hCompiler)` after `psBlob->Release()`.)
2. Remove `d3dcompiler` from `CMakeLists.txt`, `TPFanCtrl3.vcxproj`, and `ModernConsoleWindow.cpp` `#pragma comment(lib, "d3dcompiler.lib")`.
3. If `d3dcompiler_47.dll` is absent, `CreateEffect` simply returns an error, `glitchEffect_` stays `nullptr`, and the HUD runs flawlessly without the glitch pass.

---

## 6. Clean Packaging Check Before Commit

Before finishing and committing:
```powershell
# Remove any local build artifacts or test logs in repo root (keep build/ ignored via .gitignore)
Remove-Item -ErrorAction SilentlyContinue TPFanControl.log, TPFanControl_csv.txt, TPFanControl.ini
git status
```
Ensure `git status` shows NO compiled `.exe`, `.obj`, `.pdb`, `.log`, or `.github/workflows/` files tracked.
