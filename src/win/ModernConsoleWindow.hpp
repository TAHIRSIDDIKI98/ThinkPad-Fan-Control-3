#pragma once

#include "../core/FrameBudgetMonitor.hpp"
#include "../core/Types.hpp"
#include "ClassicDialogWindow.hpp"

#include <array>
#include <optional>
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
#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwrite.h>
#include "ThermalGlitchEffect.hpp"
#endif

namespace tpfan {

class ModernConsoleWindow {
public:
    ModernConsoleWindow() = default;
    ~ModernConsoleWindow();

#ifdef _WIN32
    bool Create(HINSTANCE hInstance, WindowCallbacks callbacks, bool stayOnTop);
    void Show(bool visible);
    void SetStayOnTop(bool stayOnTop);
    void SyncFromState(
        const TelemetrySnapshot& snap,
        const AppConfig& cfg,
        const ThinkPadModelProfile& model,
        const ValidationReport& validation,
        const std::string& iniPreview);
    HWND Hwnd() const { return hwnd_; }

private:
    static constexpr UINT_PTR kAnimTimerId = 101;

    enum class StageTab { Curves = 0, Catalog = 1, IniValidator = 2, EcDiagnostics = 3 };
    enum class DragTarget { None = 0, Fan1Slider, Fan2Slider, CurveNode, SimCpuSlider, SimGpuSlider, SimAmbSlider };

    struct HitRect {
        D2D1_RECT_F rect{};
        std::string action;
        int arg1 = 0;
        int arg2 = 0;
        std::string strArg;
        bool useSizeCursor = false;
    };

    struct CurveNodeHit {
        float cx = 0.0f;
        float cy = 0.0f;
        int fanIndex = 0;
        int pointIdx = 0;
    };

    struct ChamferGeoEntry {
        int keyW = 0;
        int keyH = 0;
        int keyCut = 0;
        ID2D1PathGeometry* geo = nullptr;
    };

    struct ArcGeoEntry {
        int keyR = 0;
        int keyDeg0 = 0;
        int keyDeg1 = 0;
        ID2D1PathGeometry* geo = nullptr;
    };

    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    bool CreateDeviceResources();
    bool CreateSwapChainBitmaps();
    void ResizeSwapChain(UINT width, UINT height);
    void DiscardDeviceResources();
    void EnsureAnimTimer();
    void StopAnimTimer();
    void StepAnimation();
    void Render();
    void RenderEmergencyProtocolOverlay(float W, float H);
    bool IsEmergencyModalOpen() const { return snap_.emergencyActive && !emergencyDismissed_; }
    void OnPointerDown(float x, float y);
    void OnPointerMove(float x, float y);
    void OnPointerUp(float x, float y);
    void OnWheel(int delta);
    void OnKeyDown(WPARAM vk);
    void TriggerHitAction(const HitRect& h);
    void ShowToast(const std::wstring& msg);
    bool MatchesFocusTarget(const HitRect& h) const;

    void UpdateSliderFromPoint(int fanIndex, float x);
    void UpdateSimSliderFromPoint(DragTarget target, float x);
    void UpdateCurveNodeFromPoint(float x, float y);
    int MapXToSliderLevel(float x, const D2D1_RECT_F& trackRect) const;

    ID2D1PathGeometry* GetOrCreateChamferGeo(float w, float h, float cut);
    ID2D1PathGeometry* GetOrCreateArcGeo(float radius, float deg0, float deg1);
    void FillChamferedPanel(
        const D2D1_RECT_F& rect,
        float cut,
        ID2D1Brush* fill,
        ID2D1Brush* border,
        ID2D1Brush* cornerAccent = nullptr,
        bool drawFocusRing = false);

    void DrawArcTachometer(
        D2D1_POINT_2F center,
        float radius,
        float animRpm,
        int peakRpm,
        int maxRpm,
        uint8_t ctrlByte,
        const std::wstring& title,
        ID2D1SolidColorBrush* accentBrush,
        bool enabled);

    void DrawFanSlider(
        const D2D1_RECT_F& cardRect,
        int fanIndex,
        int level,
        bool enabled,
        bool linkedBadge,
        const std::wstring& label,
        ID2D1SolidColorBrush* accentBrush,
        D2D1_RECT_F& outTrackRect);

    void DrawSimSlider(
        const D2D1_RECT_F& rowRect,
        const std::string& action,
        const std::wstring& label,
        const std::wstring& valLabel,
        int value,
        int minVal,
        int maxVal,
        bool enabled,
        ID2D1SolidColorBrush* accentBrush,
        D2D1_RECT_F& outTrackRect);

    void DrawTextStr(
        const std::wstring& text,
        const D2D1_RECT_F& rect,
        IDWriteTextFormat* fmt,
        ID2D1SolidColorBrush* brush,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);

    HWND hwnd_ = nullptr;
    HINSTANCE hInstance_ = nullptr;
    WindowCallbacks callbacks_;

    ID2D1Factory1* d2dFactory_ = nullptr;
    IDWriteFactory* dwFactory_ = nullptr;
    ID3D11Device* d3dDevice_ = nullptr;
    ID2D1Device* d2dDevice_ = nullptr;
    ID2D1DeviceContext* rt_ = nullptr;
    IDXGISwapChain1* swapChain_ = nullptr;
    ID2D1Bitmap1* targetBitmap_ = nullptr;
    ID2D1Bitmap1* sceneBitmap_ = nullptr;
    ID2D1Effect* glitchEffect_ = nullptr;
    ID2D1StrokeStyle* roundStroke_ = nullptr;
    ID2D1PathGeometry* cachedThumbGeo_ = nullptr;
    std::vector<ChamferGeoEntry> chamferGeoCache_;
    std::vector<ArcGeoEntry> arcGeoCache_;

    IDWriteTextFormat* fmtUi_ = nullptr;
    IDWriteTextFormat* fmtUiBold_ = nullptr;
    IDWriteTextFormat* fmtTitle_ = nullptr;
    IDWriteTextFormat* fmtMono_ = nullptr;
    IDWriteTextFormat* fmtMonoSmall_ = nullptr;
    IDWriteTextFormat* fmtMetric_ = nullptr;

    ID2D1SolidColorBrush* brBg_ = nullptr;
    ID2D1SolidColorBrush* brWell_ = nullptr;
    ID2D1SolidColorBrush* brSurface_ = nullptr;
    ID2D1SolidColorBrush* brSubtle_ = nullptr;
    ID2D1SolidColorBrush* brHover_ = nullptr;
    ID2D1SolidColorBrush* brBorder_ = nullptr;
    ID2D1SolidColorBrush* brGrid_ = nullptr;
    ID2D1SolidColorBrush* brText_ = nullptr;
    ID2D1SolidColorBrush* brMuted_ = nullptr;
    ID2D1SolidColorBrush* brCrimson_ = nullptr;
    ID2D1SolidColorBrush* brCrimsonGlow_ = nullptr;
    ID2D1SolidColorBrush* brScrim_ = nullptr;
    ID2D1SolidColorBrush* brCyan_ = nullptr;
    ID2D1SolidColorBrush* brCyanGlow_ = nullptr;
    ID2D1SolidColorBrush* brYellow_ = nullptr;
    ID2D1SolidColorBrush* brYellowGlow_ = nullptr;
    ID2D1SolidColorBrush* brAmber_ = nullptr;
    ID2D1SolidColorBrush* brMint_ = nullptr;
    ID2D1LinearGradientBrush* brSpectrumGrad_ = nullptr;

    TelemetrySnapshot snap_;
    AppConfig cfg_;
    ThinkPadModelProfile model_;
    ValidationReport validation_;
    std::string iniPreview_;

    struct CachedIssueText {
        std::wstring title;
        std::wstring suggestion;
        std::string field;
        std::string message;
    };

    std::wstring wModelName_;
    std::wstring wTransportLabel_;
    std::wstring wStatusLine_;
    std::wstring wLastHwDetail_;
    std::wstring wEcLayoutLabel_;
    std::wstring wPawnioVer_;
    std::wstring wControlOwner_;
    std::wstring wConflictWarn_;
    std::wstring wEmergencyReason_;
    std::vector<std::wstring> wLogs_;
    std::vector<std::wstring> wEmergencyLogs_;
    std::vector<std::wstring> wIniLines_;
    std::vector<CachedIssueText> wValidationIssues_;
    std::array<std::wstring, 12> wSensorTags_;

    StageTab activeTab_ = StageTab::Curves;
    int selectedCurveFan_ = 0; // 0 = Fan 1, 1 = Fan 2
    std::optional<ThinkPadSeries> filterSeries_;
    std::optional<CpuArchitecture> filterArch_;
    int catalogScroll_ = 0;
    int iniScroll_ = 0;
    bool historyZoom30m_ = false;

    std::vector<HitRect> hitRects_;
    std::vector<CurveNodeHit> curveNodes_;
    D2D1_RECT_F fan1TrackRect_{};
    D2D1_RECT_F fan2TrackRect_{};
    D2D1_RECT_F simCpuTrackRect_{};
    D2D1_RECT_F simGpuTrackRect_{};
    D2D1_RECT_F simAmbTrackRect_{};
    D2D1_RECT_F chartRect_{};
    D2D1_RECT_F sparklineRect_{};

    float animFan1Rpm_ = 0.0f;
    float animFan2Rpm_ = 0.0f;
    std::array<float, 12> animSensorTemps_{};
    float pulsePhase_ = 0.0f;
    float glitchClockSec_ = 0.0f;
    float glitchBurstIntensity_ = 0.0f;
    float emergencyScrollPx_ = 0.0f;
    bool emergencyDismissed_ = false;
    bool lastEmergencyState_ = false;
    bool lastEmergencyFault_ = false;
    bool animRunning_ = false;

    std::wstring toastMessage_;
    int toastFramesRemaining_ = 0;

    bool keyboardFocusVisible_ = false;
    std::string focusAction_;
    int focusArg1_ = 0;
    int focusArg2_ = 0;
    std::string focusStrArg_;
    int hoverSparklineIdx_ = -1;

    DragTarget dragTarget_ = DragTarget::None;
    int dragNodeFan_ = 0;
    int dragNodeIdx_ = -1;
    int hoverHitIdx_ = -1;
    int hoverNodeIdx_ = -1;
    bool mouseTracked_ = false;
    bool isMinimized_ = false;

    FrameBudgetMonitor frameBudget_;
    LARGE_INTEGER qpcFreq_{};
#endif
};

} // namespace tpfan
