#pragma once

#include "../core/Types.hpp"
#include "ClassicDialogWindow.hpp"

#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#endif

namespace tpfan {

class MiniHudWindow {
public:
    MiniHudWindow() = default;
    ~MiniHudWindow();

#ifdef _WIN32
    bool Create(HINSTANCE hInstance, WindowCallbacks callbacks, bool stayOnTop);
    void Show(bool visible);
    void SetStayOnTop(bool stayOnTop);
    void SyncFromState(
        const TelemetrySnapshot& snap,
        const AppConfig& cfg,
        const ThinkPadModelProfile& model);
    HWND Hwnd() const { return hwnd_; }

private:
    static constexpr UINT_PTR kAnimTimerId = 102;

    struct HitRect {
        D2D1_RECT_F rect{};
        std::string action;
        int arg1 = 0;
    };

    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    bool CreateDeviceResources();
    void DiscardDeviceResources();
    void EnsureAnimTimer();
    void StopAnimTimer();
    void ClampToWorkArea();
    void StepAnimation();
    void Render();
    void DrawMiniArc(
        D2D1_POINT_2F center,
        float radius,
        float rpm,
        int maxRpm,
        const std::wstring& label,
        ID2D1SolidColorBrush* accent,
        bool enabled);

    struct ArcGeoEntry {
        int keyR = 0;
        int keyDeg0 = 0;
        int keyDeg1 = 0;
        ID2D1PathGeometry* geo = nullptr;
    };

    ID2D1PathGeometry* GetOrCreateArcGeo(float radius, float deg0, float deg1);

    HWND hwnd_ = nullptr;
    HINSTANCE hInstance_ = nullptr;
    WindowCallbacks callbacks_;

    ID2D1Factory* d2dFactory_ = nullptr;
    IDWriteFactory* dwFactory_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    ID2D1StrokeStyle* roundStroke_ = nullptr;
    ID2D1PathGeometry* cachedFrameGeo_ = nullptr;
    std::vector<ArcGeoEntry> arcGeoCache_;
    float cachedFrameW_ = 0.0f;
    float cachedFrameH_ = 0.0f;

    IDWriteTextFormat* fmtUiBold_ = nullptr;
    IDWriteTextFormat* fmtMono_ = nullptr;
    IDWriteTextFormat* fmtMonoSmall_ = nullptr;
    IDWriteTextFormat* fmtTemp_ = nullptr;

    ID2D1SolidColorBrush* brBg_ = nullptr;
    ID2D1SolidColorBrush* brSurface_ = nullptr;
    ID2D1SolidColorBrush* brSubtle_ = nullptr;
    ID2D1SolidColorBrush* brHover_ = nullptr;
    ID2D1SolidColorBrush* brBorder_ = nullptr;
    ID2D1SolidColorBrush* brText_ = nullptr;
    ID2D1SolidColorBrush* brMuted_ = nullptr;
    ID2D1SolidColorBrush* brCyan_ = nullptr;
    ID2D1SolidColorBrush* brCyanGlow_ = nullptr;
    ID2D1SolidColorBrush* brYellow_ = nullptr;
    ID2D1SolidColorBrush* brYellowGlow_ = nullptr;
    ID2D1SolidColorBrush* brCrimson_ = nullptr;
    ID2D1SolidColorBrush* brCrimsonGlow_ = nullptr;
    ID2D1SolidColorBrush* brMint_ = nullptr;

    TelemetrySnapshot snap_;
    AppConfig cfg_;
    ThinkPadModelProfile model_;
    std::vector<HitRect> hitRects_;

    float animFan1Rpm_ = 0.0f;
    float animFan2Rpm_ = 0.0f;
    float pulsePhase_ = 0.0f;
    int hoverHitIdx_ = -1;
    bool mouseTracked_ = false;
    bool animRunning_ = false;
#endif
};

} // namespace tpfan
