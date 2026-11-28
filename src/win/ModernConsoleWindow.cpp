#include "ModernConsoleWindow.hpp"
#include "../core/EcMemoryMap.hpp"
#include "../core/ModelDatabase.hpp"
#include "../../res/resource.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <utility>

#ifdef _WIN32
#include <dwmapi.h>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")
#endif

// d2d1.h declares ID2D1RenderTarget::DrawText, which winuser.h's DrawText macro renames to
// DrawTextW while UNICODE is defined (always the case for this project), so call it as such.

namespace tpfan {

ModernConsoleWindow::~ModernConsoleWindow() {
#ifdef _WIN32
    StopAnimTimer();
    DiscardDeviceResources();
    if (roundStroke_) roundStroke_->Release();
    if (fmtUi_) fmtUi_->Release();
    if (fmtUiBold_) fmtUiBold_->Release();
    if (fmtTitle_) fmtTitle_->Release();
    if (fmtMono_) fmtMono_->Release();
    if (fmtMonoSmall_) fmtMonoSmall_->Release();
    if (fmtMetric_) fmtMetric_->Release();
    if (dwFactory_) dwFactory_->Release();
    if (d2dFactory_) d2dFactory_->Release();
    if (hwnd_) DestroyWindow(hwnd_);
#endif
}

#ifdef _WIN32

namespace {

constexpr float kPi = 3.14159265358979323846f;

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(0, len - 1)), L'\0');
    if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

D2D1_COLOR_F HexColor(uint32_t rgb, float alpha = 1.0f) {
    return D2D1::ColorF(
        ((rgb >> 16) & 0xFF) / 255.0f,
        ((rgb >> 8) & 0xFF) / 255.0f,
        (rgb & 0xFF) / 255.0f,
        alpha);
}

D2D1_POINT_2F PolarPoint(D2D1_POINT_2F c, float r, float degClockwiseFromTop) {
    const float rad = (degClockwiseFromTop - 90.0f) * kPi / 180.0f;
    return D2D1::Point2F(c.x + r * std::cos(rad), c.y + r * std::sin(rad));
}

int SliderIndexFromLevel(int level) {
    const int snapped = SnapToDiscreteFanStop(level);
    for (size_t i = 0; i < kDiscreteFanStops.size(); ++i) {
        if (kDiscreteFanStops[i] == snapped) return static_cast<int>(i);
    }
    return 0;
}

} // namespace

bool ModernConsoleWindow::Create(HINSTANCE hInstance, WindowCallbacks callbacks, bool stayOnTop) {
    hInstance_ = hInstance;
    callbacks_ = std::move(callbacks);
    QueryPerformanceFrequency(&qpcFreq_);

    if (FAILED(D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory1),
            nullptr,
            reinterpret_cast<void**>(&d2dFactory_)))) {
        return false;
    }
    RegisterThermalGlitchEffect(d2dFactory_);

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dwFactory_)))) {
        return false;
    }

    D2D1_STROKE_STYLE_PROPERTIES strokeProps = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
    d2dFactory_->CreateStrokeStyle(&strokeProps, nullptr, 0, &roundStroke_);

    dwFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_REGULAR,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"en-us", &fmtUi_);
    dwFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"en-us", &fmtUiBold_);
    dwFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.5f, L"en-us", &fmtTitle_);
    dwFactory_->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_REGULAR,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"en-us", &fmtMono_);
    dwFactory_->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_REGULAR,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.0f, L"en-us", &fmtMonoSmall_);
    dwFactory_->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 21.0f, L"en-us", &fmtMetric_);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = hInstance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_MAIN));
    wc.lpszClassName = L"TPFanCtrl3ModernWnd";
    RegisterClassExW(&wc);

    const DWORD exStyle = stayOnTop ? WS_EX_TOPMOST : 0;
    hwnd_ = CreateWindowExW(
        exStyle,
        wc.lpszClassName,
        L"TPFanCtrl3 v3.1 — ThinkPad Verified Thermal Console (2020–2026)",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1300, 830,
        nullptr, nullptr, hInstance_, this);
    if (!hwnd_) return false;

    const UINT dpi = std::max<UINT>(96, GetDpiForWindow(hwnd_));
    if (dpi != 96) {
        RECT wa{0, 0, 1920, 1080};
        HMONITOR mon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof(mi)};
        if (GetMonitorInfoW(mon, &mi)) {
            wa = mi.rcWork;
        }
        const int targetW = std::min<int>(wa.right - wa.left, MulDiv(1300, static_cast<int>(dpi), 96));
        const int targetH = std::min<int>(wa.bottom - wa.top, MulDiv(830, static_cast<int>(dpi), 96));
        const int posX = static_cast<int>(wa.left) +
                         std::max(0, (static_cast<int>(wa.right - wa.left) - targetW) / 2);
        const int posY = static_cast<int>(wa.top) +
                         std::max(0, (static_cast<int>(wa.bottom - wa.top) - targetH) / 2);
        SetWindowPos(hwnd_, nullptr, posX, posY, targetW, targetH, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd_, 20, &darkMode, sizeof(darkMode));
    return true;
}

void ModernConsoleWindow::EnsureAnimTimer() {
    if (hwnd_ && !animRunning_ && !isMinimized_ && IsWindowVisible(hwnd_)) {
        SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
        animRunning_ = true;
    }
}

void ModernConsoleWindow::StopAnimTimer() {
    if (hwnd_ && animRunning_) {
        KillTimer(hwnd_, kAnimTimerId);
        animRunning_ = false;
    }
}

void ModernConsoleWindow::ShowToast(const std::wstring& msg) {
    toastMessage_ = msg;
    toastFramesRemaining_ = 140; // ~2.2 seconds at 60 FPS
    EnsureAnimTimer();
    if (hwnd_ && IsWindowVisible(hwnd_)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

bool ModernConsoleWindow::MatchesFocusTarget(const HitRect& h) const {
    return keyboardFocusVisible_ &&
           !focusAction_.empty() &&
           h.action == focusAction_ &&
           h.arg1 == focusArg1_ &&
           h.arg2 == focusArg2_ &&
           h.strArg == focusStrArg_;
}

void ModernConsoleWindow::Show(bool visible) {
    if (!hwnd_) return;
    ShowWindow(hwnd_, visible ? SW_SHOW : SW_HIDE);
    if (visible && !isMinimized_) {
        SetForegroundWindow(hwnd_);
        EnsureAnimTimer();
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else {
        StopAnimTimer();
    }
}

void ModernConsoleWindow::SetStayOnTop(bool stayOnTop) {
    if (!hwnd_) return;
    SetWindowPos(hwnd_, stayOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void ModernConsoleWindow::SyncFromState(
    const TelemetrySnapshot& snap,
    const AppConfig& cfg,
    const ThinkPadModelProfile& model,
    const ValidationReport& validation,
    const std::string& iniPreview) {
    if (snap.emergencyActive && (!lastEmergencyState_ || (snap.fanHardwareFailure && !lastEmergencyFault_))) {
        emergencyDismissed_ = false;
    }
    lastEmergencyState_ = snap.emergencyActive;
    lastEmergencyFault_ = snap.fanHardwareFailure;

    if (model.modelName != model_.modelName || wModelName_.empty()) {
        wModelName_ = ToWide(model.modelName);
    }
    if (snap.transportLabel != snap_.transportLabel || wTransportLabel_.empty()) {
        wTransportLabel_ = ToWide(snap.transportLabel);
    }
    if (snap.statusLine != snap_.statusLine) {
        wStatusLine_ = ToWide(snap.statusLine);
    }
    const std::string& nextHwDetail = snap.lastHardwareDetail.empty()
        ? ("Transport: " + snap.transportLabel)
        : snap.lastHardwareDetail;
    const std::string& prevHwDetail = snap_.lastHardwareDetail.empty()
        ? ("Transport: " + snap_.transportLabel)
        : snap_.lastHardwareDetail;
    if (nextHwDetail != prevHwDetail || wLastHwDetail_.empty()) {
        wLastHwDetail_ = ToWide(nextHwDetail);
    }
    if (snap.ecLayoutLabel != snap_.ecLayoutLabel || wEcLayoutLabel_.empty()) {
        wEcLayoutLabel_ = ToWide(snap.ecLayoutLabel);
    }
    const std::string& nextPawn = snap.pawnioVersion.empty() ? std::string("not installed") : snap.pawnioVersion;
    const std::string& prevPawn = snap_.pawnioVersion.empty() ? std::string("not installed") : snap_.pawnioVersion;
    if (nextPawn != prevPawn || wPawnioVer_.empty()) {
        wPawnioVer_ = ToWide(nextPawn);
    }
    if (snap.controlOwner != snap_.controlOwner || wControlOwner_.empty()) {
        wControlOwner_ = ToWide(snap.controlOwner);
    }
    if (snap.conflictWarning != snap_.conflictWarning) {
        wConflictWarn_ = ToWide(snap.conflictWarning);
    }
    if (snap.emergencyReason != snap_.emergencyReason) {
        wEmergencyReason_ = ToWide(snap.emergencyReason);
    }

    for (size_t i = 0; i < snap.sensors.size(); ++i) {
        if (snap.sensors[i].name != snap_.sensors[i].name ||
            snap.sensors[i].ecAddr != snap_.sensors[i].ecAddr ||
            wSensorTags_[i].empty()) {
            char rowLeft[32];
            std::snprintf(rowLeft, sizeof(rowLeft), "%02X %-3s", snap.sensors[i].ecAddr, snap.sensors[i].name.c_str());
            wSensorTags_[i] = ToWide(rowLeft);
        }
    }

    if (snap.logs.size() != snap_.logs.size() ||
        (!snap.logs.empty() && !snap_.logs.empty() && snap.logs.back() != snap_.logs.back())) {
        const size_t startLog = snap.logs.size() > 5 ? snap.logs.size() - 5 : 0;
        wLogs_.clear();
        wLogs_.reserve(snap.logs.size() - startLog);
        for (size_t i = startLog; i < snap.logs.size(); ++i) {
            wLogs_.push_back(ToWide(snap.logs[i]));
        }
    }

    if (snap.emergencyLog.size() != snap_.emergencyLog.size() ||
        (!snap.emergencyLog.empty() && !snap_.emergencyLog.empty() && snap.emergencyLog.back() != snap_.emergencyLog.back())) {
        wEmergencyLogs_.clear();
        wEmergencyLogs_.reserve(snap.emergencyLog.size());
        for (const auto& el : snap.emergencyLog) {
            wEmergencyLogs_.push_back(ToWide(el));
        }
    }

    if (iniPreview != iniPreview_) {
        wIniLines_.clear();
        std::istringstream iss(iniPreview);
        std::string line;
        while (std::getline(iss, line)) {
            wIniLines_.push_back(ToWide(line));
        }
    }

    bool issuesChanged = (validation.issues.size() != wValidationIssues_.size());
    if (!issuesChanged) {
        for (size_t i = 0; i < validation.issues.size(); ++i) {
            if (validation.issues[i].field != wValidationIssues_[i].field ||
                validation.issues[i].message != wValidationIssues_[i].message) {
                issuesChanged = true;
                break;
            }
        }
    }
    if (issuesChanged) {
        wValidationIssues_.clear();
        wValidationIssues_.reserve(validation.issues.size());
        for (const auto& iss : validation.issues) {
            std::wstring prefix = L"[PASS] ";
            if (iss.severity == ValidationSeverity::Error) prefix = L"[ERR]  ";
            else if (iss.severity == ValidationSeverity::Warning) prefix = L"[WARN] ";
            wValidationIssues_.push_back({
                prefix + ToWide(iss.field + ": " + iss.message),
                ToWide(iss.suggestion),
                iss.field,
                iss.message
            });
        }
    }

    snap_ = snap;
    cfg_ = cfg;
    model_ = model;
    validation_ = validation;
    iniPreview_ = iniPreview;
    if (hwnd_ && IsWindowVisible(hwnd_)) {
        if (snap_.overheatAlert || snap_.emergencyActive || snap_.glitchActive ||
            toastFramesRemaining_ > 0 ||
            animFan1Rpm_ != static_cast<float>(snap_.fan1Rpm) ||
            animFan2Rpm_ != static_cast<float>(snap_.fan2Rpm)) {
            EnsureAnimTimer();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

bool ModernConsoleWindow::CreateSwapChainBitmaps() {
    if (!swapChain_ || !rt_) return false;
    if (targetBitmap_) {
        targetBitmap_->Release();
        targetBitmap_ = nullptr;
    }
    if (sceneBitmap_) {
        sceneBitmap_->Release();
        sceneBitmap_ = nullptr;
    }

    IDXGISurface* dxgiBackBuffer = nullptr;
    if (FAILED(swapChain_->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(&dxgiBackBuffer))) ||
        !dxgiBackBuffer) {
        return false;
    }

    const float dpi = static_cast<float>(std::max<UINT>(96, GetDpiForWindow(hwnd_)));
    rt_->SetDpi(dpi, dpi);

    const D2D1_BITMAP_PROPERTIES1 targetProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi, dpi);
    const HRESULT hrTarget = rt_->CreateBitmapFromDxgiSurface(dxgiBackBuffer, &targetProps, &targetBitmap_);
    dxgiBackBuffer->Release();
    if (FAILED(hrTarget) || !targetBitmap_) {
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    swapChain_->GetDesc1(&scDesc);
    const D2D1_BITMAP_PROPERTIES1 sceneProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi, dpi);
    if (FAILED(rt_->CreateBitmap(D2D1::SizeU(scDesc.Width, scDesc.Height), nullptr, 0, &sceneProps, &sceneBitmap_))) {
        sceneBitmap_ = nullptr;
    }

    rt_->SetTarget(targetBitmap_);
    return true;
}

void ModernConsoleWindow::ResizeSwapChain(UINT width, UINT height) {
    if (!rt_ || !swapChain_ || width == 0 || height == 0) return;
    rt_->SetTarget(nullptr);
    if (targetBitmap_) {
        targetBitmap_->Release();
        targetBitmap_ = nullptr;
    }
    if (sceneBitmap_) {
        sceneBitmap_->Release();
        sceneBitmap_ = nullptr;
    }
    const HRESULT hr = swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr) || !CreateSwapChainBitmaps()) {
        DiscardDeviceResources();
    }
}

bool ModernConsoleWindow::CreateDeviceResources() {
    if (rt_ && targetBitmap_) return true;
    DiscardDeviceResources();

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const UINT pixelW = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    const UINT pixelH = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));

    const UINT d3dFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    const D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3
    };
    D3D_FEATURE_LEVEL returnedLevel = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, d3dFlags,
        featureLevels, 5, D3D11_SDK_VERSION, &d3dDevice_, &returnedLevel, nullptr);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, d3dFlags,
            featureLevels, 5, D3D11_SDK_VERSION, &d3dDevice_, &returnedLevel, nullptr);
    }
    if (FAILED(hr) || !d3dDevice_) return false;

    IDXGIDevice1* dxgiDevice = nullptr;
    if (FAILED(d3dDevice_->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(&dxgiDevice))) || !dxgiDevice) {
        DiscardDeviceResources();
        return false;
    }
    dxgiDevice->SetMaximumFrameLatency(1);

    hr = d2dFactory_->CreateDevice(dxgiDevice, &d2dDevice_);
    if (FAILED(hr) || !d2dDevice_) {
        dxgiDevice->Release();
        DiscardDeviceResources();
        return false;
    }
    hr = d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &rt_);
    if (FAILED(hr) || !rt_) {
        dxgiDevice->Release();
        DiscardDeviceResources();
        return false;
    }

    IDXGIAdapter* dxgiAdapter = nullptr;
    IDXGIFactory2* dxgiFactory = nullptr;
    if (SUCCEEDED(dxgiDevice->GetAdapter(&dxgiAdapter)) && dxgiAdapter) {
        dxgiAdapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&dxgiFactory));
        dxgiAdapter->Release();
    }
    dxgiDevice->Release();
    if (!dxgiFactory) {
        DiscardDeviceResources();
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    scDesc.Width = pixelW;
    scDesc.Height = pixelH;
    scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scDesc.Stereo = FALSE;
    scDesc.SampleDesc.Count = 1;
    scDesc.SampleDesc.Quality = 0;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.BufferCount = 2;
    scDesc.Scaling = DXGI_SCALING_STRETCH;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    scDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    hr = dxgiFactory->CreateSwapChainForHwnd(d3dDevice_, hwnd_, &scDesc, nullptr, nullptr, &swapChain_);
    if (FAILED(hr)) {
        scDesc.BufferCount = 1;
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        hr = dxgiFactory->CreateSwapChainForHwnd(d3dDevice_, hwnd_, &scDesc, nullptr, nullptr, &swapChain_);
    }
    dxgiFactory->Release();
    if (FAILED(hr) || !swapChain_ || !CreateSwapChainBitmaps()) {
        DiscardDeviceResources();
        return false;
    }

    rt_->CreateEffect(kClsidThermalGlitchEffect, &glitchEffect_);

    rt_->CreateSolidColorBrush(HexColor(0x07080D), &brBg_);
    rt_->CreateSolidColorBrush(HexColor(0x0A0D14), &brWell_);
    rt_->CreateSolidColorBrush(HexColor(0x0E121A), &brSurface_);
    rt_->CreateSolidColorBrush(HexColor(0x151B26), &brSubtle_);
    rt_->CreateSolidColorBrush(HexColor(0x1D2636), &brHover_);
    rt_->CreateSolidColorBrush(HexColor(0x1F2B3D), &brBorder_);
    rt_->CreateSolidColorBrush(HexColor(0x111824), &brGrid_);
    rt_->CreateSolidColorBrush(HexColor(0xF1F5F9), &brText_);
    rt_->CreateSolidColorBrush(HexColor(0x8A9BB0), &brMuted_);
    rt_->CreateSolidColorBrush(HexColor(0xFF2A3C), &brCrimson_);
    rt_->CreateSolidColorBrush(HexColor(0xFF2A3C, 0.24f), &brCrimsonGlow_);
    rt_->CreateSolidColorBrush(HexColor(0x050103, 0.78f), &brScrim_);
    rt_->CreateSolidColorBrush(HexColor(0x00F0FF), &brCyan_);
    rt_->CreateSolidColorBrush(HexColor(0x00F0FF, 0.22f), &brCyanGlow_);
    rt_->CreateSolidColorBrush(HexColor(0xFCEE0A), &brYellow_);
    rt_->CreateSolidColorBrush(HexColor(0xFCEE0A, 0.22f), &brYellowGlow_);
    rt_->CreateSolidColorBrush(HexColor(0xFF7A00), &brAmber_);
    rt_->CreateSolidColorBrush(HexColor(0x00FF9F), &brMint_);

    // Calibrated 5-stop Cyberpunk thermal spectrum gradient (Cool Cyan -> Mint -> Yellow -> Amber -> Crimson)
    const D2D1_GRADIENT_STOP stops[5] = {
        {0.00f, HexColor(0x00F0FF)},
        {0.30f, HexColor(0x00FF9F)},
        {0.58f, HexColor(0xFCEE0A)},
        {0.80f, HexColor(0xFF7A00)},
        {1.00f, HexColor(0xFF2A3C)}
    };
    ID2D1GradientStopCollection* stopCollection = nullptr;
    if (SUCCEEDED(rt_->CreateGradientStopCollection(stops, 5, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stopCollection))) {
        rt_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(120.0f, 0.0f)),
            stopCollection,
            &brSpectrumGrad_);
        stopCollection->Release();
    }

    return true;
}

void ModernConsoleWindow::DiscardDeviceResources() {
    if (rt_) {
        rt_->SetTarget(nullptr);
    }
    auto rel = [](auto*& p) {
        if (p) {
            p->Release();
            p = nullptr;
        }
    };
    rel(brBg_);
    rel(brWell_);
    rel(brSurface_);
    rel(brSubtle_);
    rel(brHover_);
    rel(brBorder_);
    rel(brGrid_);
    rel(brText_);
    rel(brMuted_);
    rel(brCrimson_);
    rel(brCrimsonGlow_);
    rel(brScrim_);
    rel(brCyan_);
    rel(brCyanGlow_);
    rel(brYellow_);
    rel(brYellowGlow_);
    rel(brAmber_);
    rel(brMint_);
    rel(brSpectrumGrad_);
    for (auto& entry : chamferGeoCache_) {
        if (entry.geo) entry.geo->Release();
    }
    chamferGeoCache_.clear();
    for (auto& entry : arcGeoCache_) {
        if (entry.geo) entry.geo->Release();
    }
    arcGeoCache_.clear();
    rel(cachedThumbGeo_);
    rel(glitchEffect_);
    rel(sceneBitmap_);
    rel(targetBitmap_);
    rel(swapChain_);
    rel(rt_);
    rel(d2dDevice_);
    rel(d3dDevice_);
}

void ModernConsoleWindow::StepAnimation() {
    bool dirty = snap_.overheatAlert || snap_.emergencyActive || snap_.glitchActive;

    if (toastFramesRemaining_ > 0) {
        --toastFramesRemaining_;
        if (toastFramesRemaining_ == 0) {
            toastMessage_.clear();
        }
        dirty = true;
    }

    const float t1 = static_cast<float>(snap_.fan1Rpm);
    const float t2 = static_cast<float>(snap_.fan2Rpm);
    if (std::fabs(t1 - animFan1Rpm_) > 2.0f) {
        animFan1Rpm_ += (t1 - animFan1Rpm_) * 0.18f;
        dirty = true;
    } else if (animFan1Rpm_ != t1) {
        animFan1Rpm_ = t1;
        dirty = true;
    }

    if (std::fabs(t2 - animFan2Rpm_) > 2.0f) {
        animFan2Rpm_ += (t2 - animFan2Rpm_) * 0.18f;
        dirty = true;
    } else if (animFan2Rpm_ != t2) {
        animFan2Rpm_ = t2;
        dirty = true;
    }

    for (size_t i = 0; i < 12; ++i) {
        const float targetTemp = snap_.sensors[i].active ? static_cast<float>(snap_.sensors[i].biasedTempC) : 0.0f;
        if (std::fabs(targetTemp - animSensorTemps_[i]) > 0.15f) {
            animSensorTemps_[i] += (targetTemp - animSensorTemps_[i]) * 0.22f;
            dirty = true;
        } else if (animSensorTemps_[i] != targetTemp) {
            animSensorTemps_[i] = targetTemp;
            dirty = true;
        }
    }

    glitchClockSec_ += 0.016f;
    if (glitchClockSec_ > 10000.0f) glitchClockSec_ -= 10000.0f;

    if (snap_.overheatAlert || snap_.emergencyActive) {
        pulsePhase_ += 0.16f;
        if (pulsePhase_ > 2.0f * kPi) pulsePhase_ -= 2.0f * kPi;
    } else {
        pulsePhase_ = 0.0f;
    }

    if (snap_.emergencyActive) {
        emergencyScrollPx_ += 0.45f;
        if (emergencyScrollPx_ > 100000.0f) emergencyScrollPx_ = 0.0f;
    } else {
        emergencyScrollPx_ = 0.0f;
    }

    if (snap_.glitchActive) {
        const float cycle = std::fmod(glitchClockSec_, 2.4f);
        const bool burstA = (cycle < 0.30f);
        const bool burstB = snap_.overheatAlert && (cycle > 1.12f && cycle < 1.36f);
        glitchBurstIntensity_ = (burstA || burstB) ? snap_.glitchIntensity : 0.0f;
    } else {
        glitchBurstIntensity_ = 0.0f;
    }

    if (dirty && hwnd_ && IsWindowVisible(hwnd_)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (!dirty) {
        StopAnimTimer();
    }
}

void ModernConsoleWindow::DrawTextStr(
    const std::wstring& text,
    const D2D1_RECT_F& rect,
    IDWriteTextFormat* fmt,
    ID2D1SolidColorBrush* brush,
    DWRITE_TEXT_ALIGNMENT align) {
    if (!rt_ || !fmt || !brush) return;
    fmt->SetTextAlignment(align);
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    rt_->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), fmt, rect, brush,
                   D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

ID2D1PathGeometry* ModernConsoleWindow::GetOrCreateChamferGeo(float w, float h, float cut) {
    if (!d2dFactory_ || w <= 1.0f || h <= 1.0f) return nullptr;
    const int kw = static_cast<int>(std::round(w * 2.0f));
    const int kh = static_cast<int>(std::round(h * 2.0f));
    const int kc = static_cast<int>(std::round(cut * 2.0f));
    for (const auto& entry : chamferGeoCache_) {
        if (entry.keyW == kw && entry.keyH == kh && entry.keyCut == kc) {
            return entry.geo;
        }
    }
    if (chamferGeoCache_.size() >= 96) {
        for (auto& entry : chamferGeoCache_) {
            if (entry.geo) entry.geo->Release();
        }
        chamferGeoCache_.clear();
    }
    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo))) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink))) {
            sink->BeginFigure(D2D1::Point2F(cut, 0.0f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(w, 0.0f));
            sink->AddLine(D2D1::Point2F(w, h - cut));
            sink->AddLine(D2D1::Point2F(w - cut, h));
            sink->AddLine(D2D1::Point2F(0.0f, h));
            sink->AddLine(D2D1::Point2F(0.0f, cut));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
        chamferGeoCache_.push_back({kw, kh, kc, geo});
    }
    return geo;
}

void ModernConsoleWindow::FillChamferedPanel(
    const D2D1_RECT_F& r,
    float cut,
    ID2D1Brush* fill,
    ID2D1Brush* border,
    ID2D1Brush* cornerAccent,
    bool drawFocusRing) {
    if (!rt_ || !d2dFactory_) return;
    const float w = std::max(1.0f, r.right - r.left);
    const float h = std::max(1.0f, r.bottom - r.top);
    const float c = std::min(cut, std::min(w * 0.25f, h * 0.25f));
    if (ID2D1PathGeometry* geo = GetOrCreateChamferGeo(w, h, c)) {
        rt_->SetTransform(D2D1::Matrix3x2F::Translation(r.left, r.top));
        if (fill) rt_->FillGeometry(geo, fill);
        if (border) rt_->DrawGeometry(geo, border, 1.0f);
        rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    if (cornerAccent) {
        rt_->DrawLine(D2D1::Point2F(r.right - 12.0f, r.top), D2D1::Point2F(r.right, r.top), cornerAccent, 2.0f);
        rt_->DrawLine(D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.top + 12.0f), cornerAccent, 2.0f);
        rt_->DrawLine(D2D1::Point2F(r.left, r.bottom - 12.0f), D2D1::Point2F(r.left, r.bottom), cornerAccent, 2.0f);
        rt_->DrawLine(D2D1::Point2F(r.left, r.bottom), D2D1::Point2F(r.left + 12.0f, r.bottom), cornerAccent, 2.0f);
    }

    if (drawFocusRing && brCyan_) {
        rt_->DrawRectangle(D2D1::RectF(r.left - 1.5f, r.top - 1.5f, r.right + 1.5f, r.bottom + 1.5f),
                           brCyan_, 1.5f);
    }
}

ID2D1PathGeometry* ModernConsoleWindow::GetOrCreateArcGeo(float radius, float deg0, float deg1) {
    if (!d2dFactory_ || deg1 <= deg0 + 0.5f || radius <= 1.0f) return nullptr;
    const int kr = static_cast<int>(std::round(radius * 2.0f));
    const int kd0 = static_cast<int>(std::round(deg0 * 2.0f));
    const int kd1 = static_cast<int>(std::round(deg1 * 2.0f));
    for (const auto& entry : arcGeoCache_) {
        if (entry.keyR == kr && entry.keyDeg0 == kd0 && entry.keyDeg1 == kd1) {
            return entry.geo;
        }
    }
    if (arcGeoCache_.size() >= 96) {
        for (auto& entry : arcGeoCache_) {
            if (entry.geo) entry.geo->Release();
        }
        arcGeoCache_.clear();
    }
    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo))) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink))) {
            const float qDeg0 = static_cast<float>(kd0) * 0.5f;
            const float qDeg1 = static_cast<float>(kd1) * 0.5f;
            const auto p0 = PolarPoint({0.0f, 0.0f}, radius, qDeg0);
            const auto p1 = PolarPoint({0.0f, 0.0f}, radius, qDeg1);
            sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
            D2D1_ARC_SEGMENT arc{};
            arc.point = p1;
            arc.size = D2D1::SizeF(radius, radius);
            arc.sweepDirection = D2D1_SWEEP_DIRECTION_CLOCKWISE;
            arc.arcSize = ((qDeg1 - qDeg0) > 180.0f) ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
            sink->AddArc(&arc);
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            sink->Release();
        }
        arcGeoCache_.push_back({kr, kd0, kd1, geo});
    }
    return geo;
}

void ModernConsoleWindow::DrawArcTachometer(
    D2D1_POINT_2F center,
    float radius,
    float animRpm,
    int peakRpm,
    int maxRpm,
    uint8_t ctrlByte,
    const std::wstring& title,
    ID2D1SolidColorBrush* accentBrush,
    bool enabled) {
    const float startDeg = -120.0f;
    const float sweepTotal = 240.0f;

    auto drawArcSpan = [&](float deg0, float deg1, ID2D1Brush* br, float width) {
        if (ID2D1PathGeometry* geo = GetOrCreateArcGeo(radius, deg0, deg1)) {
            rt_->SetTransform(D2D1::Matrix3x2F::Translation(center.x, center.y));
            rt_->DrawGeometry(geo, br, width, roundStroke_);
            rt_->SetTransform(D2D1::Matrix3x2F::Identity());
        }
    };

    // Outer reticle tick marks
    for (int i = 0; i <= 8; ++i) {
        const float deg = startDeg + (sweepTotal * static_cast<float>(i)) / 8.0f;
        const bool redZone = (i >= 7);
        rt_->DrawLine(PolarPoint(center, radius + 4.5f, deg),
                      PolarPoint(center, radius + 8.0f, deg),
                      redZone ? brCrimson_ : brBorder_, 1.2f);
    }

    // Track ring
    drawArcSpan(startDeg, startDeg + sweepTotal, brBorder_, 4.5f);

    const float ratio = (enabled && maxRpm > 0) ? std::clamp(animRpm / static_cast<float>(maxRpm), 0.0f, 1.0f) : 0.0f;
    if (enabled && ratio > 0.01f) {
        const bool redline = (ratio >= 0.85f);
        ID2D1SolidColorBrush* coreBrush = redline ? brCrimson_ : accentBrush;
        ID2D1SolidColorBrush* glowBrush = redline ? brCrimsonGlow_ : ((accentBrush == brYellow_) ? brYellowGlow_ : brCyanGlow_);
        const float endDeg = startDeg + sweepTotal * ratio;
        drawArcSpan(startDeg, endDeg, glowBrush, 10.0f);
        drawArcSpan(startDeg, endDeg, glowBrush, 6.5f);
        drawArcSpan(startDeg, endDeg, coreBrush, 3.0f);
    }

    // Session Peak-RPM marker tick on ring
    if (enabled && peakRpm > 0 && maxRpm > 0) {
        const float peakRatio = std::clamp(static_cast<float>(peakRpm) / static_cast<float>(maxRpm), 0.0f, 1.0f);
        const float pDeg = startDeg + sweepTotal * peakRatio;
        rt_->DrawLine(PolarPoint(center, radius - 4.0f, pDeg),
                      PolarPoint(center, radius + 5.5f, pDeg),
                      peakRatio >= 0.85f ? brCrimson_ : brText_, 1.8f);
    }

    DrawTextStr(title, D2D1::RectF(center.x - 64.0f, center.y - 36.0f, center.x + 64.0f, center.y - 18.0f),
                fmtMonoSmall_, enabled ? (ratio >= 0.85f ? brCrimson_ : accentBrush) : brMuted_, DWRITE_TEXT_ALIGNMENT_CENTER);

    std::wstring rpmTxt = enabled ? std::to_wstring(static_cast<int>(std::round(animRpm))) : L"—";
    DrawTextStr(rpmTxt, D2D1::RectF(center.x - 62.0f, center.y - 18.0f, center.x + 62.0f, center.y + 12.0f),
                fmtMetric_, enabled ? brText_ : brMuted_, DWRITE_TEXT_ALIGNMENT_CENTER);

    wchar_t subBuf[48]{};
    if (enabled) {
        const std::wstring stopLbl = ToWide(FormatFanStopLabel(ctrlByte));
        const int pct = static_cast<int>(std::round(ratio * 100.0f));
        swprintf_s(subBuf, L"%d%% · %ls (0x%02X)", pct, stopLbl.c_str(), ctrlByte);
    } else {
        swprintf_s(subBuf, L"SINGLE-FAN MODE");
    }
    DrawTextStr(subBuf, D2D1::RectF(center.x - 70.0f, center.y + 14.0f, center.x + 70.0f, center.y + 32.0f),
                fmtMonoSmall_, brMuted_, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void ModernConsoleWindow::DrawFanSlider(
    const D2D1_RECT_F& rowRect,
    int fanIndex,
    int level,
    bool enabled,
    bool linkedBadge,
    const std::wstring& label,
    ID2D1SolidColorBrush* accentBrush,
    D2D1_RECT_F& outTrackRect) {
    const std::wstring stopStr = ToWide(FormatFanStopLabel(level));
    DrawTextStr(label, D2D1::RectF(rowRect.left, rowRect.top, rowRect.left + 130.0f, rowRect.top + 16.0f),
                fmtUiBold_, enabled ? accentBrush : brMuted_);

    std::wstring valLabel = enabled ? (stopStr + (linkedBadge ? L" (LINK)" : L"")) : L"N/A";
    DrawTextStr(valLabel, D2D1::RectF(rowRect.right - 130.0f, rowRect.top, rowRect.right, rowRect.top + 16.0f),
                fmtMonoSmall_, enabled ? brText_ : brMuted_, DWRITE_TEXT_ALIGNMENT_TRAILING);

    outTrackRect = D2D1::RectF(rowRect.left + 6.0f, rowRect.top + 20.0f, rowRect.right - 6.0f, rowRect.top + 42.0f);
    const float trackY = (outTrackRect.top + outTrackRect.bottom) * 0.5f;
    const float trackW = outTrackRect.right - outTrackRect.left;

    rt_->DrawLine(D2D1::Point2F(outTrackRect.left, trackY), D2D1::Point2F(outTrackRect.right, trackY), brBorder_, 4.0f);

    const int stopIdx = SliderIndexFromLevel(level);
    const float t = static_cast<float>(stopIdx) / static_cast<float>(kDiscreteFanStops.size() - 1);
    const float thumbX = outTrackRect.left + t * trackW;

    if (enabled) {
        ID2D1SolidColorBrush* glow = (accentBrush == brYellow_) ? brYellowGlow_ : brCyanGlow_;
        rt_->DrawLine(D2D1::Point2F(outTrackRect.left, trackY), D2D1::Point2F(thumbX, trackY), glow, 8.0f);
        rt_->DrawLine(D2D1::Point2F(outTrackRect.left, trackY), D2D1::Point2F(thumbX, trackY), accentBrush, 3.0f);
    }

    for (size_t i = 0; i < kDiscreteFanStops.size(); ++i) {
        const float tx = outTrackRect.left + (static_cast<float>(i) / static_cast<float>(kDiscreteFanStops.size() - 1)) * trackW;
        const bool reached = enabled && (static_cast<int>(i) <= stopIdx);
        rt_->DrawLine(D2D1::Point2F(tx, trackY - 5.0f), D2D1::Point2F(tx, trackY + 5.0f),
                      reached ? accentBrush : brBorder_, 1.5f);
    }

    if (enabled && d2dFactory_) {
        if (!cachedThumbGeo_ && SUCCEEDED(d2dFactory_->CreatePathGeometry(&cachedThumbGeo_))) {
            ID2D1GeometrySink* sink = nullptr;
            if (SUCCEEDED(cachedThumbGeo_->Open(&sink))) {
                sink->BeginFigure(D2D1::Point2F(0.0f, -8.0f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine(D2D1::Point2F(7.0f, 0.0f));
                sink->AddLine(D2D1::Point2F(0.0f, 8.0f));
                sink->AddLine(D2D1::Point2F(-7.0f, 0.0f));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                sink->Release();
            }
        }
        if (cachedThumbGeo_) {
            rt_->SetTransform(D2D1::Matrix3x2F::Translation(thumbX, trackY));
            rt_->FillGeometry(cachedThumbGeo_, brBg_);
            rt_->DrawGeometry(cachedThumbGeo_, accentBrush, 2.0f);
            rt_->SetTransform(D2D1::Matrix3x2F::Identity());
        }
        const HitRect hr{
            D2D1::RectF(outTrackRect.left - 6.0f, outTrackRect.top - 2.0f,
                        outTrackRect.right + 6.0f, outTrackRect.bottom + 2.0f),
            fanIndex == 0 ? "slider_fan1" : "slider_fan2", fanIndex, 0, "", true};
        if (MatchesFocusTarget(hr) && brCyan_) {
            rt_->DrawRectangle(D2D1::RectF(hr.rect.left - 1.0f, hr.rect.top - 1.0f,
                                           hr.rect.right + 1.0f, hr.rect.bottom + 1.0f),
                               brCyan_, 1.5f);
        }
        hitRects_.push_back(hr);
    }

    DrawTextStr(L"0    1    2    3    4    5    6    7   MAX  BIOS",
                D2D1::RectF(outTrackRect.left - 4.0f, rowRect.top + 41.0f, outTrackRect.right + 4.0f, rowRect.top + 54.0f),
                fmtMonoSmall_, brMuted_, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void ModernConsoleWindow::DrawSimSlider(
    const D2D1_RECT_F& rowRect,
    const std::string& action,
    const std::wstring& label,
    const std::wstring& valLabel,
    int value,
    int minVal,
    int maxVal,
    bool enabled,
    ID2D1SolidColorBrush* accentBrush,
    D2D1_RECT_F& outTrackRect) {
    DrawTextStr(label, D2D1::RectF(rowRect.left, rowRect.top, rowRect.right - 90.0f, rowRect.top + 16.0f),
                fmtUiBold_, enabled ? accentBrush : brMuted_);
    DrawTextStr(valLabel, D2D1::RectF(rowRect.right - 90.0f, rowRect.top, rowRect.right, rowRect.top + 16.0f),
                fmtMono_, enabled ? brText_ : brMuted_, DWRITE_TEXT_ALIGNMENT_TRAILING);

    outTrackRect = D2D1::RectF(rowRect.left + 4.0f, rowRect.top + 18.0f, rowRect.right - 4.0f, rowRect.top + 38.0f);
    const float trackY = (outTrackRect.top + outTrackRect.bottom) * 0.5f;
    const float trackW = std::max(1.0f, outTrackRect.right - outTrackRect.left);
    const float norm = std::clamp(static_cast<float>(value - minVal) / static_cast<float>(std::max(1, maxVal - minVal)), 0.0f, 1.0f);
    const float thumbX = outTrackRect.left + norm * trackW;

    rt_->DrawLine(D2D1::Point2F(outTrackRect.left, trackY), D2D1::Point2F(outTrackRect.right, trackY), brBorder_, 4.0f);
    if (enabled) {
        ID2D1SolidColorBrush* glow = (accentBrush == brYellow_) ? brYellowGlow_ : ((accentBrush == brCrimson_) ? brCrimsonGlow_ : brCyanGlow_);
        rt_->DrawLine(D2D1::Point2F(outTrackRect.left, trackY), D2D1::Point2F(thumbX, trackY), glow, 8.0f);
        rt_->DrawLine(D2D1::Point2F(outTrackRect.left, trackY), D2D1::Point2F(thumbX, trackY), accentBrush, 3.0f);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(thumbX, trackY), 6.0f, 6.0f), brBg_);
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(thumbX, trackY), 6.0f, 6.0f), accentBrush, 2.0f);
        const HitRect hr{outTrackRect, action, minVal, maxVal, "", true};
        if (MatchesFocusTarget(hr) && brCyan_) {
            rt_->DrawRectangle(D2D1::RectF(outTrackRect.left - 2.0f, outTrackRect.top - 1.0f,
                                           outTrackRect.right + 2.0f, outTrackRect.bottom + 1.0f),
                               brCyan_, 1.4f);
        }
        hitRects_.push_back(hr);
    }
}

void ModernConsoleWindow::Render() {
    if (isMinimized_ || !hwnd_ || !IsWindowVisible(hwnd_)) return;
    if (!CreateDeviceResources()) return;
    hitRects_.clear();
    curveNodes_.clear();

    LARGE_INTEGER tStart{}, tAfterRender{}, tEnd{};
    QueryPerformanceCounter(&tStart);

    const FrameBudgetStats hudFrameStats = frameBudget_.Stats();
    const D2D1_SIZE_F sz = rt_->GetSize();
    const float W = sz.width;
    const float H = sz.height;

    const bool useGlitchPass =
        (snap_.glitchActive && glitchBurstIntensity_ > 0.005f && glitchEffect_ != nullptr && sceneBitmap_ != nullptr);

    rt_->BeginDraw();
    rt_->SetTarget(useGlitchPass ? sceneBitmap_ : targetBitmap_);
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(HexColor(0x07080D));

    // Background subtle coordinate matrix
    for (float gx = 0.0f; gx < W; gx += 48.0f) {
        rt_->DrawLine(D2D1::Point2F(gx, 52.0f), D2D1::Point2F(gx, H), brGrid_, 0.5f);
    }

    auto drawButton = [&](D2D1_RECT_F r, const std::wstring& label, bool active, bool primary,
                          const std::string& action, int arg1 = 0, int arg2 = 0, const std::string& sarg = "",
                          ID2D1SolidColorBrush* activeAccent = nullptr) {
        const int idx = static_cast<int>(hitRects_.size());
        const bool hovered = (idx == hoverHitIdx_);
        const HitRect hr{r, action, arg1, arg2, sarg, false};
        const bool focused = MatchesFocusTarget(hr);
        ID2D1SolidColorBrush* accent = activeAccent ? activeAccent : brCyan_;
        ID2D1SolidColorBrush* fill = primary ? brCrimson_ : (active ? brSubtle_ : (hovered ? brHover_ : brWell_));
        ID2D1SolidColorBrush* border = primary ? brCrimson_ : (active ? accent : (hovered ? brMuted_ : brBorder_));
        FillChamferedPanel(r, 5.0f, fill, border, active ? accent : nullptr, focused);
        DrawTextStr(label, r, fmtUiBold_, primary ? brText_ : (active ? accent : brText_), DWRITE_TEXT_ALIGNMENT_CENTER);
        hitRects_.push_back(hr);
    };

    // =========================================================================
    // 1. TOP TACTICAL COMMAND BAR (52px)
    // =========================================================================
    rt_->FillRectangle(D2D1::RectF(0.0f, 0.0f, W, 52.0f), brSurface_);
    const float pulseAlpha = (snap_.overheatAlert || snap_.emergencyActive)
        ? (0.45f + 0.55f * std::sin(pulsePhase_))
        : 1.0f;
    if (snap_.overheatAlert || snap_.emergencyActive) {
        brCrimson_->SetOpacity(pulseAlpha);
    }
    rt_->DrawLine(D2D1::Point2F(0.0f, 52.0f), D2D1::Point2F(W, 52.0f),
                  (snap_.overheatAlert || snap_.emergencyActive) ? brCrimson_ : brCyan_,
                  (snap_.overheatAlert || snap_.emergencyActive) ? 2.2f : 1.2f);
    rt_->FillRectangle(D2D1::RectF(0.0f, 0.0f, 4.0f, 52.0f), brCrimson_);
    if (snap_.overheatAlert || snap_.emergencyActive) {
        brCrimson_->SetOpacity(1.0f);
    }

    const bool compactBar = (W < 1230.0f);
    const float gap = 5.0f;
    float rx = W - 12.0f;
    auto pushRightBtn = [&](float w, const std::wstring& lbl, bool active, bool primary,
                            const std::string& act, int a1 = 0, int a2 = 0, const std::string& sa = "",
                            ID2D1SolidColorBrush* acc = nullptr) {
        rx -= w;
        drawButton({rx, 11.0f, rx + w, 41.0f}, lbl, active, primary, act, a1, a2, sa, acc);
        rx -= gap;
    };

    pushRightBtn(compactBar ? 74.0f : 92.0f, compactBar ? L"Save .ini" : L"Export INI", false, true, "export_ini");
    pushRightBtn(compactBar ? 62.0f : 72.0f, L"Classic", false, false, "toggle_classic");
    pushRightBtn(compactBar ? 54.0f : 76.0f, compactBar ? L"HUD" : L"Mini HUD", false, false, "toggle_minihud", 0, 0, "", brYellow_);
    pushRightBtn(38.0f, cfg_.fahrenheit ? L"°F" : L"°C", cfg_.fahrenheit, false, "toggle_unit");
    pushRightBtn(compactBar ? 66.0f : 84.0f,
                 cfg_.autoPowerSwitch ? (snap_.onAcPower ? L"AC Auto" : L"BAT Auto") : L"AC/BAT",
                 cfg_.autoPowerSwitch, false, "toggle_autopower", 0, 0, "", brMint_);
    rx -= 6.0f;
    pushRightBtn(compactBar ? 52.0f : 64.0f, compactBar ? L"MAN" : L"Manual",
                 snap_.currentMode == FanMode::Manual, false, "mode", 3, 0, "", brYellow_);
    pushRightBtn(compactBar ? 48.0f : 64.0f, compactBar ? L"SM 2" : L"Smart 2",
                 snap_.currentMode == FanMode::Smart && snap_.smartProfileIndex == 1, false, "smart", 1);
    pushRightBtn(compactBar ? 48.0f : 64.0f, compactBar ? L"SM 1" : L"Smart 1",
                 snap_.currentMode == FanMode::Smart && snap_.smartProfileIndex == 0, false, "smart", 0);
    pushRightBtn(compactBar ? 46.0f : 52.0f, L"BIOS",
                 snap_.currentMode == FanMode::Bios, false, "mode", 1);

    float metaRight = std::max(200.0f, rx - 6.0f);
    if (snap_.emergencyActive && emergencyDismissed_) {
        const float emW = compactBar ? 92.0f : 114.0f;
        drawButton({metaRight - emW, 11.0f, metaRight, 41.0f},
                   compactBar ? L"! EMERG" : L"! EMERGENCY", true, true, "em_reopen");
        metaRight -= (emW + 8.0f);
    }
    if (toastFramesRemaining_ > 0 && !toastMessage_.empty() && metaRight > 390.0f) {
        const float toastW = std::min(196.0f, metaRight - 220.0f);
        D2D1_RECT_F toastR{metaRight - toastW, 13.0f, metaRight, 39.0f};
        FillChamferedPanel(toastR, 5.0f, brSubtle_, brMint_, nullptr);
        DrawTextStr(toastMessage_, toastR, fmtMonoSmall_, brMint_, DWRITE_TEXT_ALIGNMENT_CENTER);
        metaRight -= (toastW + 8.0f);
    }

    std::wstring headerMeta = L"TPFANCTRL3 · " + wModelName_ + L" · " +
                              wTransportLabel_ + L" · " +
                              (snap_.onAcPower ? L"AC" : L"BAT");
    if (!snap_.isElevated) {
        headerMeta += L" · [STD USER]";
    }
    if (cfg_.activeMode == 0) {
        headerMeta += L" · [PASSIVE]";
    }
    if (snap_.emergencyActive) {
        headerMeta = L"EMERGENCY · " + headerMeta;
    } else if (snap_.glitchActive) {
        headerMeta = L"HIGH TEMP · " + headerMeta;
    } else if (!snap_.lastSavedIniTime.empty()) {
        headerMeta += L" · Saved";
    }
    DrawTextStr(headerMeta, D2D1::RectF(14.0f, 8.0f, std::max(160.0f, metaRight), 44.0f),
                fmtUiBold_, (snap_.overheatAlert || snap_.emergencyActive) ? brCrimson_ : brText_);

    // =========================================================================
    // 2. LEFT TELEMETRY & DUAL-FAN CONTROL DECK (404px)
    // =========================================================================
    const float leftW = 404.0f;
    const float bottomH = 148.0f;
    const float stageTop = 62.0f;
    const float stageBottom = std::max(stageTop + 340.0f, H - bottomH - 12.0f);

    const D2D1_RECT_F fanDeckRect{12.0f, stageTop, leftW, stageTop + 296.0f};
    FillChamferedPanel(fanDeckRect, 10.0f, brSurface_, brBorder_, brCyan_);
    DrawTextStr(L"DUAL-FAN TELEMETRY & CONTROL", D2D1::RectF(24.0f, stageTop + 8.0f, 270.0f, stageTop + 28.0f),
                fmtUiBold_, brMuted_);
    if (model_.fanCount >= 2) {
        drawButton({276.0f, stageTop + 7.0f, leftW - 12.0f, stageTop + 29.0f},
                   snap_.manualFansLinked ? L"Fans: Linked" : L"Fans: Split",
                   !snap_.manualFansLinked, false, "toggle_link", 0, 0, "", brYellow_);
    }

    // 60fps Smooth Glowing Radial Arc Tachometers
    const float gaugeCenterY = stageTop + 88.0f;
    DrawArcTachometer({110.0f, gaugeCenterY}, 47.0f, animFan1Rpm_, snap_.fan1PeakRpm, model_.maxSafeRpm1,
                      snap_.fan1Ctrl, L"FAN 1 · CPU", brCyan_, true);
    DrawArcTachometer({300.0f, gaugeCenterY}, 47.0f, animFan2Rpm_, snap_.fan2PeakRpm,
                      model_.maxSafeRpm2 > 0 ? model_.maxSafeRpm2 : model_.maxSafeRpm1,
                      snap_.fan2Ctrl, L"FAN 2 · GPU", brYellow_, model_.fanCount >= 2);

    rt_->DrawLine(D2D1::Point2F(22.0f, stageTop + 144.0f), D2D1::Point2F(leftW - 10.0f, stageTop + 144.0f), brBorder_, 1.0f);

    DrawFanSlider({24.0f, stageTop + 152.0f, leftW - 14.0f, stageTop + 210.0f},
                  0, snap_.manualSpeedFan1, true, false, L"Fan 1 Manual Duty", brCyan_, fan1TrackRect_);
    DrawFanSlider({24.0f, stageTop + 218.0f, leftW - 14.0f, stageTop + 276.0f},
                  1, snap_.manualFansLinked ? snap_.manualSpeedFan1 : snap_.manualSpeedFan2,
                  model_.fanCount >= 2, snap_.manualFansLinked && model_.fanCount >= 2,
                  L"Fan 2 Manual Duty", brYellow_, fan2TrackRect_);

    const int dispMax = FromInternalCelsius(snap_.maxTempC, cfg_.fahrenheit);
    const wchar_t* uStr = cfg_.fahrenheit ? L"°F" : L"°C";

    // Color-Shifting Spectrum Sensor Heatmap Matrix + Persistent Peak-Hold + Trends + Inline Offsets
    const D2D1_RECT_F sensCard{12.0f, stageTop + 306.0f, leftW, stageBottom};
    FillChamferedPanel(sensCard, 10.0f, brSurface_, brBorder_, nullptr);
    DrawTextStr(L"HEATMAP · PEAK · OFFSET", D2D1::RectF(22.0f, stageTop + 314.0f, 206.0f, stageTop + 336.0f),
                fmtUiBold_, brMuted_);
    drawButton({210.0f, stageTop + 312.0f, 300.0f, stageTop + 336.0f}, L"Clear Peaks", false, false, "reset_peaks", 0);
    drawButton({304.0f, stageTop + 312.0f, 346.0f, stageTop + 336.0f}, L"Act", !cfg_.showAll, false, "show_all", 0);
    drawButton({350.0f, stageTop + 312.0f, leftW - 10.0f, stageTop + 336.0f}, L"All", cfg_.showAll, false, "show_all", 1);

    float sy = stageTop + 344.0f;
    for (const auto& s : snap_.sensors) {
        if (!cfg_.showAll && !s.active) continue;
        if (sy + 21.0f > stageBottom - 8.0f) break;

        const D2D1_RECT_F labelHit{20.0f, sy, 86.0f, sy + 20.0f};
        const int hitIdx = static_cast<int>(hitRects_.size());
        if (hitIdx == hoverHitIdx_) {
            rt_->FillRectangle(labelHit, brHover_);
        }
        hitRects_.push_back({labelHit, "toggle_ignore", s.index, 0, s.name, false});

        DrawTextStr(wSensorTags_[static_cast<size_t>(s.index)], D2D1::RectF(22.0f, sy, 85.0f, sy + 20.0f),
                    fmtMonoSmall_, s.ignored ? brMuted_ : brText_);

        // Spectrum Gradient Heatmap Bar
        const float barX0 = 88.0f;
        const float barX1 = 176.0f;
        const D2D1_RECT_F barBg{barX0, sy + 5.0f, barX1, sy + 15.0f};
        rt_->FillRectangle(barBg, brWell_);
        ID2D1SolidColorBrush* valBrush = brMuted_;
        if (s.active) {
            const float animT = animSensorTemps_[static_cast<size_t>(s.index)] > 0.0f
                ? animSensorTemps_[static_cast<size_t>(s.index)]
                : static_cast<float>(s.biasedTempC);
            const float norm = std::clamp((animT - 25.0f) / 70.0f, 0.04f, 1.0f);
            const float fillRight = barX0 + (barX1 - barX0) * norm;

            if (!s.ignored) {
                valBrush = (s.biasedTempC >= 84) ? brCrimson_
                         : ((s.biasedTempC >= 72) ? brYellow_
                         : ((s.biasedTempC >= 58) ? brCyan_ : brMint_));
            }
            if (!s.ignored && brSpectrumGrad_) {
                brSpectrumGrad_->SetStartPoint(D2D1::Point2F(barX0, sy + 10.0f));
                brSpectrumGrad_->SetEndPoint(D2D1::Point2F(barX1, sy + 10.0f));
                rt_->PushAxisAlignedClip(D2D1::RectF(barX0, sy + 5.0f, fillRight, sy + 15.0f), D2D1_ANTIALIAS_MODE_ALIASED);
                rt_->FillRectangle(barBg, brSpectrumGrad_);
                rt_->PopAxisAlignedClip();
            } else {
                rt_->FillRectangle(D2D1::RectF(barX0, sy + 5.0f, fillRight, sy + 15.0f), valBrush);
            }

            // Peak-Hold Tick
            if (s.peakTempC > 0) {
                const float pkNorm = std::clamp((static_cast<float>(s.peakTempC) - 25.0f) / 70.0f, 0.04f, 1.0f);
                const float pkX = barX0 + (barX1 - barX0) * pkNorm;
                rt_->DrawLine(D2D1::Point2F(pkX, sy + 3.0f), D2D1::Point2F(pkX, sy + 17.0f),
                              s.peakTempC >= 84 ? brCrimson_ : brText_, 1.5f);
            }
        }

        // Trend glyph
        const wchar_t* trendGlyph = (s.trendDir > 0) ? L"▲" : ((s.trendDir < 0) ? L"▼" : L"·");
        ID2D1SolidColorBrush* trendBr = (s.trendDir > 0) ? brCrimson_ : ((s.trendDir < 0) ? brMint_ : brMuted_);
        DrawTextStr(trendGlyph, D2D1::RectF(barX1 + 2.0f, sy, barX1 + 14.0f, sy + 20.0f),
                    fmtMonoSmall_, trendBr, DWRITE_TEXT_ALIGNMENT_CENTER);

        // Live temperature readout
        std::wstring valStr = s.active
            ? (std::to_wstring(FromInternalCelsius(s.biasedTempC, cfg_.fahrenheit)) + uStr +
               (s.ignored ? L"i" : L""))
            : L"n/a";
        DrawTextStr(valStr, D2D1::RectF(barX1 + 14.0f, sy, barX1 + 60.0f, sy + 20.0f),
                    fmtMonoSmall_, valBrush, DWRITE_TEXT_ALIGNMENT_TRAILING);

        // Persistent session peak-hold numeric readout (↑XX°)
        std::wstring peakStr = (s.active && s.peakTempC > 0)
            ? (L"↑" + std::to_wstring(FromInternalCelsius(s.peakTempC, cfg_.fahrenheit)) + L"°")
            : L"—";
        ID2D1SolidColorBrush* peakBr = (s.active && s.peakTempC >= 84) ? brCrimson_ : brMuted_;
        DrawTextStr(peakStr, D2D1::RectF(barX1 + 63.0f, sy, barX1 + 108.0f, sy + 20.0f),
                    fmtMonoSmall_, peakBr, DWRITE_TEXT_ALIGNMENT_TRAILING);

        // Inline calibration offset [-][+2°][+]
        const float offX = leftW - 90.0f;
        drawButton({offX, sy + 2.0f, offX + 18.0f, sy + 18.0f}, L"-", false, false, "adj_offs", s.index, -1);
        const int curOffs = cfg_.sensorOffsets[static_cast<size_t>(s.index)].offs;
        wchar_t offLbl[12]{};
        swprintf_s(offLbl, L"%+d", curOffs);
        DrawTextStr(curOffs == 0 ? L"0°" : std::wstring(offLbl) + L"°",
                    D2D1::RectF(offX + 19.0f, sy, offX + 55.0f, sy + 20.0f),
                    fmtMonoSmall_, curOffs != 0 ? brCyan_ : brMuted_, DWRITE_TEXT_ALIGNMENT_CENTER);
        drawButton({offX + 56.0f, sy + 2.0f, offX + 74.0f, sy + 18.0f}, L"+", false, false, "adj_offs", s.index, +1);

        sy += 21.0f;
    }

    // =========================================================================
    // 3. MAIN CYBERPUNK WORKSPACE STAGE (4 TABS)
    // =========================================================================
    const float mainX = leftW + 14.0f;
    const float mainW = std::max(440.0f, W - mainX - 12.0f);
    const D2D1_RECT_F mainCard{mainX, stageTop, mainX + mainW, stageBottom};
    FillChamferedPanel(mainCard, 12.0f, brSurface_, brBorder_, brCrimson_);

    drawButton({mainX + 14.0f, stageTop + 10.0f, mainX + 148.0f, stageTop + 38.0f},
               L"Dual-Fan Curves", activeTab_ == StageTab::Curves, false, "tab", 0);
    drawButton({mainX + 154.0f, stageTop + 10.0f, mainX + 294.0f, stageTop + 38.0f},
               L"ThinkPad Catalog", activeTab_ == StageTab::Catalog, false, "tab", 1);
    drawButton({mainX + 300.0f, stageTop + 10.0f, mainX + 424.0f, stageTop + 38.0f},
               L"INI Validator", activeTab_ == StageTab::IniValidator, false, "tab", 2);
    drawButton({mainX + 430.0f, stageTop + 10.0f, mainX + 564.0f, stageTop + 38.0f},
               L"EC Diagnostics", activeTab_ == StageTab::EcDiagnostics, false, "tab", 3, 0, "", brYellow_);

    std::wstring valBadge = validation_.valid
        ? (validation_.warningCount > 0
            ? (L"WARN · " + std::to_wstring(validation_.warningCount))
            : L"PASS · INI Valid")
        : (L"ERR · " + std::to_wstring(validation_.errorCount));
    DrawTextStr(valBadge, D2D1::RectF(mainX + 572.0f, stageTop + 10.0f, mainX + mainW - 14.0f, stageTop + 38.0f),
                fmtMonoSmall_, validation_.valid ? (validation_.warningCount ? brYellow_ : brMint_) : brCrimson_,
                DWRITE_TEXT_ALIGNMENT_TRAILING);

    rt_->DrawLine(D2D1::Point2F(mainX, stageTop + 48.0f), D2D1::Point2F(mainX + mainW, stageTop + 48.0f), brBorder_, 1.0f);

    const float contentTop = stageTop + 56.0f;
    const float contentRight = mainX + mainW - 16.0f;

    if (activeTab_ == StageTab::Curves) {
        const bool compactCurves = (mainW < 760.0f);
        float cx = mainX + 14.0f;
        const float pW = compactCurves ? 86.0f : 104.0f;
        drawButton({cx, contentTop, cx + pW, contentTop + 28.0f},
                   compactCurves ? L"Whisper" : (L"Whisper (" + std::to_wstring(model_.whisperDba) + L"dB)"),
                   cfg_.thermalProfile == ThermalProfileKind::Whisper, false, "preset_prof", 0);
        cx += pW + 5.0f;
        drawButton({cx, contentTop, cx + pW, contentTop + 28.0f},
                   compactCurves ? L"Balanced" : (L"Balanced (" + std::to_wstring(model_.balancedDba) + L"dB)"),
                   cfg_.thermalProfile == ThermalProfileKind::Balanced, false, "preset_prof", 1);
        cx += pW + 5.0f;
        drawButton({cx, contentTop, cx + pW - 8.0f, contentTop + 28.0f},
                   compactCurves ? L"Perf" : (L"Perf (" + std::to_wstring(model_.perfDba) + L"dB)"),
                   cfg_.thermalProfile == ThermalProfileKind::Performance, false, "preset_prof", 2);
        cx += pW - 3.0f;
        drawButton({cx, contentTop, cx + 52.0f, contentTop + 28.0f}, L"Reset", false, false, "reset_preset");
        cx += 58.0f;

        if (model_.independentDualFanControl) {
            drawButton({cx, contentTop, cx + 114.0f, contentTop + 28.0f},
                       cfg_.dualFanIndependent ? L"Dual Indep: ON" : L"Dual Indep: OFF",
                       cfg_.dualFanIndependent, false, "toggle_dual", 0, 0, "", brYellow_);
            cx += 119.0f;
            if (cfg_.dualFanIndependent && cx + 94.0f <= contentRight) {
                drawButton({cx, contentTop, cx + 42.0f, contentTop + 28.0f},
                           L"F1", selectedCurveFan_ == 0, false, "sel_fan", 0, 0, "", brCyan_);
                cx += 46.0f;
                drawButton({cx, contentTop, cx + 42.0f, contentTop + 28.0f},
                           L"F2", selectedCurveFan_ == 1, false, "sel_fan", 1, 0, "", brYellow_);
                cx += 46.0f;
            }
        }
        // Probe sensor source pills right-aligned (never overlapping preceding controls)
        auto fmtProbe = [](const std::string& src) -> std::wstring {
            if (src == "cpu") return L"CPU";
            if (src == "gpu") return L"GPU";
            return L"MAX";
        };
        if (model_.independentDualFanControl && cfg_.dualFanIndependent && contentRight - 146.0f > cx + 4.0f) {
            drawButton({contentRight - 144.0f, contentTop, contentRight - 74.0f, contentTop + 28.0f},
                       L"F1:" + fmtProbe(cfg_.fan1SensorSource), false, false, "cycle_probe", 0, 0, "", brCyan_);
            drawButton({contentRight - 70.0f, contentTop, contentRight, contentTop + 28.0f},
                       L"F2:" + fmtProbe(cfg_.fan2SensorSource), false, false, "cycle_probe", 1, 0, "", brYellow_);
        } else {
            const int targetFan = (model_.independentDualFanControl && cfg_.dualFanIndependent) ? selectedCurveFan_ : 0;
            const std::string& targetSrc = (targetFan == 1) ? cfg_.fan2SensorSource : cfg_.fan1SensorSource;
            const float probeLeft = std::max(cx + 4.0f, contentRight - 84.0f);
            if (contentRight - probeLeft >= 56.0f) {
                const std::wstring lbl = (model_.independentDualFanControl && cfg_.dualFanIndependent)
                    ? ((targetFan == 1 ? L"F2:" : L"F1:") + fmtProbe(targetSrc))
                    : (L"Probe:" + fmtProbe(targetSrc));
                drawButton({probeLeft, contentTop, contentRight, contentTop + 28.0f},
                           lbl, false, false, "cycle_probe", targetFan, 0, "",
                           targetFan == 1 ? brYellow_ : brCyan_);
            }
        }

        const float chartX = mainX + 50.0f;
        const float chartY = contentTop + 40.0f;
        const float chartW = std::max(250.0f, (mainW - 84.0f) * 0.50f);
        const float chartH = std::max(160.0f, stageBottom - chartY - 36.0f);
        chartRect_ = D2D1::RectF(chartX, chartY, chartX + chartW, chartY + chartH);

        rt_->FillRectangle(chartRect_, brWell_);
        rt_->DrawRectangle(chartRect_, brBorder_, 1.0f);

        const float minT = cfg_.fahrenheit ? 95.0f : 35.0f;
        const float maxT = cfg_.fahrenheit ? 212.0f : 100.0f;
        auto mapX = [&](float t) {
            return chartX + std::clamp((t - minT) / (maxT - minT), 0.0f, 1.0f) * chartW;
        };
        auto mapY = [&](int fanLvl) {
            const int idx = SliderIndexFromLevel(fanLvl);
            const float norm = static_cast<float>(idx) / static_cast<float>(kDiscreteFanStops.size() - 1);
            return chartY + chartH - norm * (chartH - 22.0f) - 11.0f;
        };

        for (int t = 40; t <= 95; t += 10) {
            const float tDisp = static_cast<float>(FromInternalCelsius(t, cfg_.fahrenheit));
            const float gx = mapX(tDisp);
            rt_->DrawLine(D2D1::Point2F(gx, chartY), D2D1::Point2F(gx, chartY + chartH), brGrid_, 1.0f);
            DrawTextStr(std::to_wstring(static_cast<int>(tDisp)) + uStr,
                        D2D1::RectF(gx - 20.0f, chartY + chartH + 4.0f, gx + 20.0f, chartY + chartH + 20.0f),
                        fmtMonoSmall_, brMuted_, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        for (size_t i = 0; i < kDiscreteFanStops.size(); ++i) {
            const int lvl = kDiscreteFanStops[i];
            const float gy = mapY(lvl);
            rt_->DrawLine(D2D1::Point2F(chartX, gy), D2D1::Point2F(chartX + chartW, gy), brGrid_, 0.8f);
            DrawTextStr(ToWide(FormatFanStopLabel(lvl)),
                        D2D1::RectF(mainX + 6.0f, gy - 8.0f, chartX - 6.0f, gy + 8.0f),
                        fmtMonoSmall_, brMuted_, DWRITE_TEXT_ALIGNMENT_TRAILING);
        }

        auto drawCurve = [&](const std::vector<SmartLevelPoint>& curve, int fanIdx,
                             ID2D1SolidColorBrush* br, ID2D1SolidColorBrush* glow, bool interactive) {
            if (curve.empty()) return;
            for (size_t i = 0; i < curve.size(); ++i) {
                const float x1 = mapX(static_cast<float>(curve[i].tempC));
                const float y1 = mapY(curve[i].fanLevel);

                if (interactive && (curve[i].hystUp > 0 || curve[i].hystDown > 0)) {
                    const float hx0 = mapX(static_cast<float>(curve[i].tempC - curve[i].hystDown));
                    const float hx1 = mapX(static_cast<float>(curve[i].tempC + curve[i].hystUp));
                    if (hx1 > hx0 + 1.0f) {
                        rt_->FillRectangle(D2D1::RectF(hx0, y1 - 8.0f, hx1, chartY + chartH), glow);
                    }
                }

                if (i == 0) {
                    rt_->DrawLine(D2D1::Point2F(chartX, y1), D2D1::Point2F(x1, y1), glow, 5.0f);
                    rt_->DrawLine(D2D1::Point2F(chartX, y1), D2D1::Point2F(x1, y1), br, 2.0f);
                }
                if (i + 1 < curve.size()) {
                    const float x2 = mapX(static_cast<float>(curve[i + 1].tempC));
                    const float y2 = mapY(curve[i + 1].fanLevel);
                    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y1), glow, 5.0f);
                    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y1), br, 2.0f);
                    rt_->DrawLine(D2D1::Point2F(x2, y1), D2D1::Point2F(x2, y2), glow, 5.0f);
                    rt_->DrawLine(D2D1::Point2F(x2, y1), D2D1::Point2F(x2, y2), br, 2.0f);
                } else {
                    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(chartX + chartW, y1), glow, 5.0f);
                    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(chartX + chartW, y1), br, 2.0f);
                }

                const int nodeListIdx = static_cast<int>(curveNodes_.size());
                const bool isActiveNode = interactive &&
                    ((dragTarget_ == DragTarget::CurveNode && dragNodeIdx_ == static_cast<int>(i) && dragNodeFan_ == fanIdx) ||
                     (hoverNodeIdx_ == nodeListIdx));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x1, y1), isActiveNode ? 7.0f : 5.0f, isActiveNode ? 7.0f : 5.0f), brBg_);
                rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x1, y1), isActiveNode ? 7.0f : 5.0f, isActiveNode ? 7.0f : 5.0f), br, 2.0f);

                if (isActiveNode) {
                    const std::wstring tip = std::to_wstring(curve[i].tempC) + uStr + L" · " +
                                             ToWide(FormatFanStopLabel(curve[i].fanLevel));
                    const float tx = std::clamp(x1 - 44.0f, chartX + 4.0f, chartX + chartW - 92.0f);
                    const float ty = std::max(chartY + 24.0f, y1 - 26.0f);
                    D2D1_RECT_F tipBox{tx, ty, tx + 88.0f, ty + 18.0f};
                    rt_->FillRectangle(tipBox, brBg_);
                    rt_->DrawRectangle(tipBox, br, 1.0f);
                    DrawTextStr(tip, tipBox, fmtMonoSmall_, brText_, DWRITE_TEXT_ALIGNMENT_CENTER);
                }
                if (interactive) {
                    curveNodes_.push_back({x1, y1, fanIdx, static_cast<int>(i)});
                }
            }
        };

        const auto& c1 = (snap_.smartProfileIndex == 0) ? cfg_.smartLevels1 : cfg_.smartLevels2;
        const auto& c2 = (snap_.smartProfileIndex == 0) ? cfg_.fan2SmartLevels1 : cfg_.fan2SmartLevels2;
        if (cfg_.dualFanIndependent) {
            drawCurve(c2, 1, brYellow_, brYellowGlow_, selectedCurveFan_ == 1);
        }
        drawCurve(c1, 0, brCyan_, brCyanGlow_, !cfg_.dualFanIndependent || selectedCurveFan_ == 0);

        const float exitX = mapX(static_cast<float>(cfg_.manModeExit));
        for (float dy = chartY + 22.0f; dy < chartY + chartH - 4.0f; dy += 10.0f) {
            rt_->DrawLine(D2D1::Point2F(exitX, dy), D2D1::Point2F(exitX, std::min(dy + 5.0f, chartY + chartH)), brYellow_, 1.0f);
        }
        DrawTextStr(L"MAX EXIT " + std::to_wstring(cfg_.manModeExit) + uStr,
                    D2D1::RectF(std::max(chartX + 4.0f, exitX - 96.0f), chartY + chartH - 18.0f, exitX - 4.0f, chartY + chartH - 2.0f),
                    fmtMonoSmall_, brYellow_, DWRITE_TEXT_ALIGNMENT_TRAILING);

        const float liveX = mapX(static_cast<float>(dispMax));
        rt_->DrawLine(D2D1::Point2F(liveX, chartY), D2D1::Point2F(liveX, chartY + chartH), brCrimsonGlow_, 5.0f);
        rt_->DrawLine(D2D1::Point2F(liveX, chartY), D2D1::Point2F(liveX, chartY + chartH), brCrimson_, 1.5f);
        if (cfg_.tempSmoothingAlpha < 0.99 && snap_.smoothedControlTempC > 0) {
            const int dispSmooth = FromInternalCelsius(snap_.smoothedControlTempC, cfg_.fahrenheit);
            const float smoothX = mapX(static_cast<float>(dispSmooth));
            for (float dy = chartY + 6.0f; dy < chartY + chartH - 4.0f; dy += 8.0f) {
                rt_->DrawLine(D2D1::Point2F(smoothX, dy), D2D1::Point2F(smoothX, std::min(dy + 4.0f, chartY + chartH)), brMint_, 1.5f);
            }
        }
        std::wstring hudTxt = L"RAW " + std::to_wstring(dispMax) + uStr;
        if (cfg_.tempSmoothingAlpha < 0.99 && snap_.smoothedControlTempC > 0) {
            hudTxt += L" · SMOOTH " + std::to_wstring(FromInternalCelsius(snap_.smoothedControlTempC, cfg_.fahrenheit)) + uStr;
        }
        hudTxt += L" · DRAG NODES";
        DrawTextStr(hudTxt, D2D1::RectF(chartX + 8.0f, chartY + 4.0f, chartX + chartW - 8.0f, chartY + 22.0f),
                    fmtMonoSmall_, brMuted_, DWRITE_TEXT_ALIGNMENT_TRAILING);

        const float tblX = chartX + chartW + 14.0f;
        const auto& activeCurve = (selectedCurveFan_ == 1 && cfg_.dualFanIndependent) ? c2 : c1;
        DrawTextStr(selectedCurveFan_ == 1 && cfg_.dualFanIndependent ? L"FAN 2 BREAKPOINTS" : L"FAN 1 BREAKPOINTS",
                    D2D1::RectF(tblX, chartY - 4.0f, contentRight - 72.0f, chartY + 18.0f), fmtUiBold_, brText_);
        drawButton({contentRight - 66.0f, chartY - 6.0f, contentRight, chartY + 18.0f},
                   L"+ Step", false, false, "add_step", selectedCurveFan_);

        const float studioTop = stageBottom - 98.0f;
        const float safetyTop = stageBottom - 64.0f;
        float ry = chartY + 24.0f;
        for (int i = 0; i < static_cast<int>(activeCurve.size()) && ry + 26.0f < studioTop - 4.0f; ++i) {
            const auto& pt = activeCurve[static_cast<size_t>(i)];
            char lbl[48];
            std::snprintf(lbl, sizeof(lbl), "%d%s %-5s H+%d/-%d",
                          pt.tempC, cfg_.fahrenheit ? "F" : "C",
                          FormatFanStopLabel(pt.fanLevel).c_str(), pt.hystUp, pt.hystDown);
            const float btnRight = contentRight;
            DrawTextStr(ToWide(lbl), D2D1::RectF(tblX, ry, btnRight - 188.0f, ry + 24.0f), fmtMonoSmall_, brText_);

            const float bw = 24.0f;
            float bx = btnRight - 184.0f;
            drawButton({bx, ry + 1.0f, bx + bw, ry + 23.0f}, L"-T", false, false, "pt_temp", selectedCurveFan_, i * 2); bx += 26.0f;
            drawButton({bx, ry + 1.0f, bx + bw, ry + 23.0f}, L"+T", false, false, "pt_temp", selectedCurveFan_, i * 2 + 1); bx += 26.0f;
            drawButton({bx, ry + 1.0f, bx + bw, ry + 23.0f}, L"-L", false, false, "pt_lvl", selectedCurveFan_, i * 2); bx += 26.0f;
            drawButton({bx, ry + 1.0f, bx + bw, ry + 23.0f}, L"+L", false, false, "pt_lvl", selectedCurveFan_, i * 2 + 1); bx += 26.0f;
            drawButton({bx, ry + 1.0f, bx + bw, ry + 23.0f}, L"H+", false, false, "pt_hup", selectedCurveFan_, i); bx += 26.0f;
            drawButton({bx, ry + 1.0f, bx + bw, ry + 23.0f}, L"H-", false, false, "pt_hdn", selectedCurveFan_, i); bx += 26.0f;
            drawButton({bx, ry + 1.0f, btnRight, ry + 23.0f}, L"×", false, false, "del_step", selectedCurveFan_, i);
            ry += 28.0f;
        }

        // Calibration / Anti-Yoyo DSP / Quiet Timer Studio Strip
        const float sw3 = (contentRight - tblX - 12.0f) / 3.0f;
        std::wstring calLbl = snap_.calibrationActive
            ? (L"Abort Cal (" + std::to_wstring(snap_.calibrationProgress) + L"%)")
            : L"Auto-Calibrate";
        drawButton({tblX, studioTop, tblX + sw3, studioTop + 26.0f},
                   calLbl, snap_.calibrationActive, false, "start_calib", 0, 0, "", brCyan_);
        const bool smoothOn = (cfg_.tempSmoothingAlpha < 0.99);
        drawButton({tblX + sw3 + 6.0f, studioTop, tblX + sw3 * 2.0f + 6.0f, studioTop + 26.0f},
                   smoothOn ? L"Anti-Yoyo: ON" : L"Anti-Yoyo: OFF", smoothOn, false, "toggle_smooth", 0, 0, "", brMint_);
        std::wstring quietLbl = (snap_.quietTimerRemainingSec > 0)
            ? (L"Quiet " + std::to_wstring((snap_.quietTimerRemainingSec + 59) / 60) + L"m")
            : L"Quiet 15m";
        drawButton({tblX + (sw3 + 6.0f) * 2.0f, studioTop, contentRight, studioTop + 26.0f},
                   quietLbl, snap_.quietTimerRemainingSec > 0, false, "toggle_quiet", 15, 0, "", brYellow_);

        // Compact Safety Limits & AC/BAT Auto-Switch Profile Strip
        const D2D1_RECT_F safetyBox{tblX, safetyTop, contentRight, stageBottom - 10.0f};
        FillChamferedPanel(safetyBox, 6.0f, brWell_, brBorder_, nullptr);
        std::wstring limTitle = L"SAFETY LIMITS & POWER PROFILES";
        if (!snap_.fanDriftWarning.empty()) {
            limTitle = ToWide(snap_.fanDriftWarning);
        } else if (snap_.calibrationActive) {
            limTitle = L"CALIBRATING FAN STOPS (" + std::to_wstring(snap_.calibrationProgress) + L"%) — DO NOT CLOSE";
        } else if (!snap_.activeProcessRule.empty()) {
            limTitle = L"APP RULE: " + ToWide(snap_.activeProcessRule);
        }
        DrawTextStr(limTitle, D2D1::RectF(tblX + 8.0f, safetyTop + 3.0f, contentRight - 8.0f, safetyTop + 19.0f),
                    fmtMonoSmall_, !snap_.fanDriftWarning.empty() ? brCrimson_ : brMuted_);

        const float srY0 = safetyTop + 22.0f;
        const float srY1 = srY0 + 22.0f;
        const float slotW = std::max(72.0f, (contentRight - tblX - 24.0f) / 4.0f);
        auto drawStepCtrl = [&](float x0, const std::wstring& txt, int axis, ID2D1SolidColorBrush* br) {
            drawButton({x0, srY0, x0 + 18.0f, srY1}, L"-", false, false, "adj_safety", axis, -1);
            DrawTextStr(txt, D2D1::RectF(x0 + 19.0f, srY0, x0 + slotW - 19.0f, srY1), fmtMonoSmall_, br, DWRITE_TEXT_ALIGNMENT_CENTER);
            drawButton({x0 + slotW - 18.0f, srY0, x0 + slotW, srY1}, L"+", false, false, "adj_safety", axis, +1);
        };
        drawStepCtrl(tblX + 8.0f, L"Ex:" + std::to_wstring(cfg_.manModeExit) + uStr, 0, brYellow_);
        drawStepCtrl(tblX + 12.0f + slotW, L"Cr:" + std::to_wstring(cfg_.criticalTempC) + uStr, 1, brCrimson_);
        drawStepCtrl(tblX + 16.0f + slotW * 2.0f, L"Cy:" + std::to_wstring(cfg_.cycleSeconds) + L"s", 2, brCyan_);
        const float pwrX = tblX + 20.0f + slotW * 3.0f;
        const float halfP = std::max(30.0f, (contentRight - pwrX - 10.0f) * 0.5f);
        auto shortProf = [](ThermalProfileKind p) -> std::wstring {
            if (p == ThermalProfileKind::Whisper) return L"Whi";
            if (p == ThermalProfileKind::Performance) return L"Prf";
            return L"Bal";
        };
        drawButton({pwrX, srY0, pwrX + halfP, srY1}, L"AC:" + shortProf(cfg_.acThermalProfile),
                   cfg_.autoPowerSwitch && snap_.onAcPower, false, "cycle_pwr_prof", 1, 0, "", brMint_);
        drawButton({pwrX + halfP + 4.0f, srY0, contentRight - 8.0f, srY1}, L"DC:" + shortProf(cfg_.batteryThermalProfile),
                   cfg_.autoPowerSwitch && !snap_.onAcPower, false, "cycle_pwr_prof", 0, 0, "", brMint_);
    } else if (activeTab_ == StageTab::Catalog) {
        float fx = mainX + 16.0f;
        drawButton({fx, contentTop, fx + 46.0f, contentTop + 26.0f}, L"All", !filterSeries_.has_value(), false, "flt_series", -1);
        fx += 50.0f;
        const ThinkPadSeries allSer[] = {ThinkPadSeries::X1, ThinkPadSeries::T, ThinkPadSeries::P,
                                         ThinkPadSeries::Z, ThinkPadSeries::L, ThinkPadSeries::E};
        for (int i = 0; i < 6; ++i) {
            bool active = filterSeries_.has_value() && *filterSeries_ == allSer[i];
            drawButton({fx, contentTop, fx + 36.0f, contentTop + 26.0f},
                       ToWide(SeriesToString(allSer[i])), active, false, "flt_series", i);
            fx += 40.0f;
        }
        fx += 14.0f;
        drawButton({fx, contentTop, fx + 64.0f, contentTop + 26.0f}, L"All CPU", !filterArch_.has_value(), false, "flt_arch", -1);
        fx += 68.0f;
        drawButton({fx, contentTop, fx + 58.0f, contentTop + 26.0f}, L"Intel",
                   filterArch_.has_value() && (*filterArch_ == CpuArchitecture::IntelCoreUltra || *filterArch_ == CpuArchitecture::IntelCore),
                   false, "flt_arch", 1);
        fx += 62.0f;
        drawButton({fx, contentTop, fx + 58.0f, contentTop + 26.0f}, L"AMD",
                   filterArch_.has_value() && (*filterArch_ == CpuArchitecture::AmdRyzenAI || *filterArch_ == CpuArchitecture::AmdRyzen),
                   false, "flt_arch", 3);
        fx += 62.0f;
        drawButton({fx, contentTop, fx + 100.0f, contentTop + 26.0f}, L"Snapdragon X",
                   filterArch_.has_value() && *filterArch_ == CpuArchitecture::SnapdragonX, false, "flt_arch", 4);

        const auto filtered = ModelDatabase::FilterModels(filterSeries_, filterArch_, "");
        float cy = contentTop + 38.0f;
        for (size_t idx = static_cast<size_t>(std::clamp(catalogScroll_, 0, std::max(0, static_cast<int>(filtered.size()) - 1)));
             idx < filtered.size() && cy + 62.0f < stageBottom - 10.0f; ++idx) {
            const auto* m = filtered[idx];
            const bool isCurrent = (m->id == model_.id);
            D2D1_RECT_F rowR{mainX + 16.0f, cy, contentRight, cy + 56.0f};
            FillChamferedPanel(rowR, 7.0f, isCurrent ? brSubtle_ : brWell_, isCurrent ? brCyan_ : brBorder_,
                               isCurrent ? brCyan_ : nullptr);

            std::wstring title = ToWide(m->modelName) + L"  ·  " + ToWide(ArchToString(m->cpuArch));
            std::wstring sub = ToWide(m->generations) + L"  ·  " +
                               std::to_wstring(m->fanCount) + L" Fan(s)" +
                               (m->independentDualFanControl ? L" (Independent 0x31)" : L"") +
                               (m->hasVaporChamber ? L" · Vapor Chamber" : L"") +
                               L" · " + ToWide(EcPortToString(m->ecPortType));
            DrawTextStr(title, D2D1::RectF(mainX + 28.0f, cy + 4.0f, contentRight - 134.0f, cy + 28.0f), fmtUiBold_, brText_);
            DrawTextStr(sub, D2D1::RectF(mainX + 28.0f, cy + 28.0f, contentRight - 134.0f, cy + 50.0f), fmtMonoSmall_, brMuted_);

            drawButton({contentRight - 122.0f, cy + 12.0f, contentRight - 10.0f, cy + 42.0f},
                       isCurrent ? L"Active" : L"Apply Preset", isCurrent, isCurrent,
                       "apply_model", 0, 0, m->id);
            cy += 62.0f;
        }
    } else if (activeTab_ == StageTab::IniValidator) {
        const float splitX = mainX + (mainW - 32.0f) * 0.46f;
        DrawTextStr(L"SAFETY & SCHEMA VALIDATION", D2D1::RectF(mainX + 16.0f, contentTop, splitX - 10.0f, contentTop + 22.0f),
                    fmtUiBold_, brMuted_);

        float vy = contentTop + 28.0f;
        for (size_t i = 0; i < validation_.issues.size(); ++i) {
            if (vy + 54.0f > stageBottom - 10.0f) break;
            const auto& iss = validation_.issues[i];
            D2D1_RECT_F vr{mainX + 16.0f, vy, splitX - 10.0f, vy + 48.0f};
            FillChamferedPanel(vr, 6.0f, brWell_, brBorder_, nullptr);

            ID2D1SolidColorBrush* sBr = brMint_;
            if (iss.severity == ValidationSeverity::Error) sBr = brCrimson_;
            else if (iss.severity == ValidationSeverity::Warning) sBr = brYellow_;

            const bool fixable = (iss.severity != ValidationSeverity::Info && !iss.code.empty());
            const float textRight = fixable ? (splitX - 66.0f) : (splitX - 18.0f);
            if (i < wValidationIssues_.size()) {
                DrawTextStr(wValidationIssues_[i].title,
                            D2D1::RectF(mainX + 24.0f, vy + 2.0f, textRight, vy + 24.0f), fmtUiBold_, sBr);
                DrawTextStr(wValidationIssues_[i].suggestion,
                            D2D1::RectF(mainX + 24.0f, vy + 24.0f, textRight, vy + 44.0f), fmtUi_, brMuted_);
            }
            if (fixable) {
                drawButton({splitX - 62.0f, vy + 10.0f, splitX - 18.0f, vy + 38.0f},
                           L"Fix", false, iss.severity == ValidationSeverity::Error,
                           "autofix_issue", 0, 0, iss.code, brMint_);
            }
            vy += 54.0f;
        }

        const bool hasFixableIssues = (validation_.errorCount > 0 || validation_.warningCount > 0);
        float wbX = contentRight;
        auto pushWbBtn = [&](float w, const std::wstring& lbl, bool primary, const std::string& act,
                             int a1 = 0, const std::string& sa = "", ID2D1SolidColorBrush* acc = nullptr) {
            wbX -= w;
            drawButton({wbX, contentTop - 2.0f, wbX + w, contentTop + 24.0f}, lbl, false, primary, act, a1, 0, sa, acc);
            wbX -= 4.0f;
        };
        pushWbBtn(64.0f, L"Save As", true, "export_ini");
        if (hasFixableIssues) {
            pushWbBtn(56.0f, L"Fix All", false, "autofix_issue", 0, "", brMint_);
        }
        pushWbBtn(54.0f, L"Import", false, "import_ini");
        pushWbBtn(48.0f, L"Copy", false, "copy_ini");
        pushWbBtn(54.0f, L"Reload", false, "reload_ini");
        pushWbBtn(46.0f, L"Save", false, "save_ini", 0, "", brMint_);
        DrawTextStr(L"INI WORKBENCH", D2D1::RectF(splitX + 8.0f, contentTop, std::max(splitX + 40.0f, wbX - 4.0f), contentTop + 22.0f),
                    fmtUiBold_, brMuted_);

        D2D1_RECT_F previewBox{splitX + 8.0f, contentTop + 28.0f, contentRight, stageBottom - 12.0f};
        FillChamferedPanel(previewBox, 6.0f, brWell_, brBorder_, nullptr);

        float py = contentTop + 34.0f;
        for (size_t li = static_cast<size_t>(std::max(0, iniScroll_));
             li < wIniLines_.size() && py + 16.0f < stageBottom - 14.0f; ++li) {
            DrawTextStr(wIniLines_[li], D2D1::RectF(splitX + 16.0f, py, contentRight - 8.0f, py + 16.0f),
                        fmtMonoSmall_, brText_);
            py += 16.0f;
        }
    } else {
        // =====================================================================
        // TAB 4: LIVE EC HEX REGISTER INSPECTOR, HARDWARE BRIDGE, UAC & SERVICE
        // =====================================================================
        const float splitX = mainX + (mainW - 32.0f) * 0.50f;
        const EcMemoryMap memMap = GetMemoryMapForProfile(model_);
        const int ctrlPort = snap_.activeCtrlPort != 0 ? snap_.activeCtrlPort : memMap.cmdPort;
        const int dataPort = snap_.activeDataPort != 0 ? snap_.activeDataPort : memMap.dataPort;

        // Left: Live EC Register Map & Driver Health
        DrawTextStr(L"LIVE EC REGISTER MAP & HEALTH", D2D1::RectF(mainX + 16.0f, contentTop, splitX - 8.0f, contentTop + 22.0f),
                    fmtUiBold_, brCyan_);

        const D2D1_RECT_F regBox{mainX + 16.0f, contentTop + 26.0f, splitX - 10.0f, stageBottom - 12.0f};
        FillChamferedPanel(regBox, 8.0f, brWell_, brBorder_, nullptr);

        char hdrBuf[160];
        if (ctrlPort != 0 || dataPort != 0) {
            std::snprintf(hdrBuf, sizeof(hdrBuf),
                          "Ports: 0x%04X/0x%04X  |  0x2F(F1)=0x%02X  F2=0x%02X  |  Err=%d",
                          ctrlPort, dataPort, snap_.fan1Ctrl, snap_.fan2Ctrl, snap_.readErrorCount);
        } else {
            std::snprintf(hdrBuf, sizeof(hdrBuf),
                          "Bridge: WMI/ACPI Only  |  0x2F(F1)=0x%02X  F2=0x%02X  |  Err=%d",
                          snap_.fan1Ctrl, snap_.fan2Ctrl, snap_.readErrorCount);
        }
        DrawTextStr(ToWide(hdrBuf), D2D1::RectF(mainX + 26.0f, contentTop + 34.0f, splitX - 18.0f, contentTop + 54.0f),
                    fmtMonoSmall_, brYellow_);

        char rpmBuf[120];
        std::snprintf(rpmBuf, sizeof(rpmBuf),
                      "0x84..0x85 Tach:  F1=%d RPM (Pk %d)   F2=%d RPM (Pk %d)",
                      snap_.fan1Rpm, snap_.fan1PeakRpm, snap_.fan2Rpm, snap_.fan2PeakRpm);
        DrawTextStr(ToWide(rpmBuf), D2D1::RectF(mainX + 26.0f, contentTop + 54.0f, splitX - 18.0f, contentTop + 72.0f),
                    fmtMonoSmall_, brText_);

        rt_->DrawLine(D2D1::Point2F(mainX + 24.0f, contentTop + 76.0f), D2D1::Point2F(splitX - 18.0f, contentTop + 76.0f), brBorder_, 1.0f);
        DrawTextStr(L"REG   NAME  HEX   RAW   BIAS  PEAK  OFFS  STATE",
                    D2D1::RectF(mainX + 26.0f, contentTop + 80.0f, splitX - 18.0f, contentTop + 98.0f),
                    fmtMonoSmall_, brMuted_);

        float hy = contentTop + 102.0f;
        for (const auto& s : snap_.sensors) {
            if (hy + 18.0f > stageBottom - 56.0f) break;
            char hexLine[96];
            std::snprintf(hexLine, sizeof(hexLine), "0x%02X  %-3s   0x%02X  %3dC  %3dC  %3dC  %+3dC  %s",
                          s.ecAddr, s.name.c_str(), static_cast<unsigned>(s.rawTempC & 0xFF),
                          s.rawTempC, s.biasedTempC, s.peakTempC, s.appliedOffset,
                          !s.active ? "INACT" : (s.ignored ? "IGN" : "OK"));
            DrawTextStr(ToWide(hexLine), D2D1::RectF(mainX + 26.0f, hy, splitX - 18.0f, hy + 18.0f),
                        fmtMonoSmall_, !s.active ? brMuted_ : (s.ignored ? brYellow_ : brText_));
            hy += 18.5f;
        }

        if (hy + 22.0f < stageBottom - 16.0f) {
            rt_->DrawLine(D2D1::Point2F(mainX + 24.0f, hy + 2.0f), D2D1::Point2F(splitX - 18.0f, hy + 2.0f), brBorder_, 1.0f);
            DrawTextStr(wLastHwDetail_, D2D1::RectF(mainX + 26.0f, hy + 6.0f, splitX - 18.0f, stageBottom - 16.0f),
                        fmtMonoSmall_, snap_.readErrorCount > 0 ? brCrimson_ : brMuted_);
        }

        // Right: Real Hardware Bridge, UAC, Windows Service & Optional Dry-Run Test Harness
        DrawTextStr(L"SYSTEM HARDWARE BRIDGE, UAC & SERVICE CONTROL",
                    D2D1::RectF(splitX + 8.0f, contentTop, contentRight, contentTop + 22.0f),
                    fmtUiBold_, brCyan_);

        const float y0 = contentTop + 26.0f;
        const float boxBot = stageBottom - 12.0f;
        const D2D1_RECT_F sysBox{splitX + 8.0f, y0, contentRight, boxBot};
        FillChamferedPanel(sysBox, 8.0f, brWell_, brBorder_, snap_.isElevated ? brMint_ : brYellow_);

        const float bx0 = splitX + 18.0f;
        const float bx1 = contentRight - 10.0f;
        const float bwTotal = std::max(240.0f, bx1 - bx0);

        // W6 Verified / Layout / PawnIO / Watchdog / Owner Status Strip (above PRIV row)
        const bool writeGated = (!snap_.modelVerified && !cfg_.allowUnverifiedWrites) || (snap_.controlOwner == "READ-ONLY");
        static const std::wstring kUnverifiedOwner = L"Read-only (unverified)";
        const std::wstring& ownerDisp = (!snap_.modelVerified && !cfg_.allowUnverifiedWrites)
            ? kUnverifiedOwner
            : wControlOwner_;
        const std::wstring wdStr = (snap_.activeTransport == TransportTier::DirectEc)
            ? (snap_.watchdogAlive ? L"ALIVE" : L"DEAD")
            : L"N/A";
        const std::wstring stripTxt =
            std::wstring(L"MODEL: ") + (snap_.modelVerified ? L"Verified" : L"Unverified") +
            L" · LAYOUT: " + wEcLayoutLabel_ +
            L" · PAWNIO: " + wPawnioVer_ +
            L" · WATCHDOG: " + wdStr +
            L" · OWNER: " + ownerDisp;

        const bool stripCritical = (snap_.ecLayoutLabel.find("Unknown") != std::string::npos) ||
                                   (snap_.activeTransport == TransportTier::DirectEc && !snap_.watchdogAlive);
        ID2D1SolidColorBrush* stripBr = stripCritical ? brCrimson_
            : (writeGated || !snap_.modelVerified ? brYellow_ : brMint_);
        DrawTextStr(stripTxt, D2D1::RectF(bx0, y0 + 3.0f, bx1, y0 + 20.0f), fmtMonoSmall_, stripBr);

        // 1. Elevation & Hardware Bridge Row
        std::wstring privTxt = std::wstring(snap_.isElevated ? L"PRIV: ADMIN" : L"PRIV: STD USER") +
                               L" · " + (cfg_.activeMode == 0 ? L"PASSIVE" : L"ACTIVE") +
                               L" · " + wTransportLabel_;
        const bool showTakeCtrl = (snap_.controlOwner == "READ-ONLY" && snap_.serviceRunning);
        DrawTextStr(privTxt, D2D1::RectF(bx0, y0 + 21.0f, showTakeCtrl ? (bx1 - 92.0f) : bx1, y0 + 37.0f),
                    fmtMonoSmall_, snap_.isElevated ? brMint_ : brYellow_);
        if (showTakeCtrl) {
            drawButton({bx1 - 88.0f, y0 + 20.0f, bx1, y0 + 37.0f}, L"Take Control", false, true, "take_control");
        }

        const float w4 = (bwTotal - 18.0f) / 4.0f;
        drawButton({bx0, y0 + 40.0f, bx0 + w4, y0 + 64.0f},
                   snap_.isElevated ? L"Admin Active" : L"Elevate (UAC)",
                   snap_.isElevated, !snap_.isElevated, "elevate", 0, 0, "", brMint_);
        drawButton({bx0 + (w4 + 6.0f), y0 + 40.0f, bx0 + w4 * 2.0f + 6.0f, y0 + 64.0f},
                   L"Re-probe EC", false, false, "reprobe", 0, 0, "", brCyan_);
        drawButton({bx0 + (w4 + 6.0f) * 2.0f, y0 + 40.0f, bx0 + w4 * 3.0f + 12.0f, y0 + 64.0f},
                   L"EC Report", false, false, "ec_report", 0, 0, "", brYellow_);
        drawButton({bx0 + (w4 + 6.0f) * 3.0f, y0 + 40.0f, bx1, y0 + 64.0f},
                   L"App Folder", false, false, "open_folder");

        // 2. Windows Service Row + Conflict Scanner Advisory
        std::wstring svcTxt = L"SVC: ";
        svcTxt += snap_.serviceRunning ? L"RUNNING (Sess0)"
                                       : (snap_.serviceInstalled ? L"STOPPED" : L"NONE");
        if (!wConflictWarn_.empty()) {
            svcTxt += L" · " + wConflictWarn_;
        }
        DrawTextStr(svcTxt, D2D1::RectF(bx0, y0 + 68.0f, bx1, y0 + 84.0f),
                    fmtMonoSmall_, !snap_.conflictWarning.empty() ? brYellow_ : (snap_.serviceRunning ? brMint_ : brMuted_));

        drawButton({bx0, y0 + 86.0f, bx0 + w4, y0 + 110.0f},
                   snap_.serviceInstalled ? L"Update Svc" : L"Install Svc",
                   snap_.serviceInstalled, false, "svc_cmd", 0, 0, "", brCyan_);
        drawButton({bx0 + (w4 + 6.0f), y0 + 86.0f, bx0 + w4 * 2.0f + 6.0f, y0 + 110.0f},
                   L"Start", snap_.serviceRunning, false, "svc_cmd", 1, 0, "", brMint_);
        drawButton({bx0 + (w4 + 6.0f) * 2.0f, y0 + 86.0f, bx0 + w4 * 3.0f + 12.0f, y0 + 110.0f},
                   L"Stop", false, false, "svc_cmd", 2, 0, "", brYellow_);
        drawButton({bx0 + (w4 + 6.0f) * 3.0f, y0 + 86.0f, bx1, y0 + 110.0f},
                   L"Remove", false, false, "svc_cmd", 3, 0, "", brCrimson_);

        // 3. Runtime EC, Auto-Start, Wizard & Update Row
        static constexpr const wchar_t* kPrioLabels[] = {L"Idle", L"Below", L"Norm", L"Above", L"High", L"Real"};
        const std::wstring prioLbl = kPrioLabels[std::clamp(cfg_.processPriority, 0, 5)];
        DrawTextStr(L"RUNTIME · AUTO-START · SETUP · UPDATES", D2D1::RectF(bx0, y0 + 115.0f, bx1 - 76.0f, y0 + 131.0f),
                    fmtMonoSmall_, brMuted_);
        drawButton({bx1 - 72.0f, y0 + 114.0f, bx1, y0 + 131.0f},
                   L"Prio:" + prioLbl, cfg_.processPriority != 2, false, "cycle_prio", 0, 0, "", brCyan_);

        const float w6 = (bwTotal - 20.0f) / 6.0f;
        drawButton({bx0, y0 + 134.0f, bx0 + w6, y0 + 158.0f},
                   cfg_.useTwr ? L"TWR:ON" : L"TWR", cfg_.useTwr, false, "toggle_twr", 0, 0, "", brCyan_);
        drawButton({bx0 + (w6 + 4.0f), y0 + 134.0f, bx0 + w6 * 2.0f + 4.0f, y0 + 158.0f},
                   cfg_.stayOnTop ? L"Top:ON" : L"Top", cfg_.stayOnTop, false, "toggle_top", 0, 0, "", brMint_);
        drawButton({bx0 + (w6 + 4.0f) * 2.0f, y0 + 134.0f, bx0 + w6 * 3.0f + 8.0f, y0 + 158.0f},
                   !cfg_.noBallons ? L"Alrt:ON" : L"Muted", !cfg_.noBallons, false, "toggle_balloons", 0, 0, "", brYellow_);
        drawButton({bx0 + (w6 + 4.0f) * 3.0f, y0 + 134.0f, bx0 + w6 * 4.0f + 12.0f, y0 + 158.0f},
                   cfg_.startWithWindows ? L"Auto:ON" : L"Auto:OFF", cfg_.startWithWindows, false, "toggle_autostart", 0, 0, "", brMint_);
        drawButton({bx0 + (w6 + 4.0f) * 4.0f, y0 + 134.0f, bx0 + w6 * 5.0f + 16.0f, y0 + 158.0f},
                   L"Wizard", false, false, "run_wizard", 0, 0, "", brCyan_);
        drawButton({bx0 + (w6 + 4.0f) * 5.0f, y0 + 134.0f, bx1, y0 + 158.0f},
                   L"Updates", false, false, "check_updates", 0, 0, "", brYellow_);

        rt_->DrawLine(D2D1::Point2F(bx0, y0 + 164.0f), D2D1::Point2F(bx1, y0 + 164.0f), brBorder_, 1.0f);

        // 4. Compact Optional Curve Test Harness (Dry-Run)
        const bool simEnabled = snap_.sandboxActive || (snap_.activeTransport == TransportTier::VirtualDryRun);
        DrawTextStr(L"CURVE TEST HARNESS (OPT. VIRTUAL DRY-RUN)",
                    D2D1::RectF(bx0, y0 + 169.0f, bx1, y0 + 185.0f),
                    fmtMonoSmall_, simEnabled ? brYellow_ : brMuted_);
        drawButton({bx0, y0 + 187.0f, bx0 + w4, y0 + 211.0f},
                   snap_.sandboxActive ? L"Dry-Run: ON" : L"Dry-Run: OFF",
                   snap_.sandboxActive, false, "toggle_sandbox", 0, 0, "", brYellow_);
        drawButton({bx0 + (w4 + 6.0f), y0 + 187.0f, bx0 + w4 * 2.0f + 6.0f, y0 + 211.0f},
                   L"EC Error", false, false, "inject_ec_err");
        drawButton({bx0 + (w4 + 6.0f) * 2.0f, y0 + 187.0f, bx0 + w4 * 3.0f + 12.0f, y0 + 211.0f},
                   snap_.fanHardwareFailure ? L"Stall: ON" : L"Fan Stall", snap_.fanHardwareFailure, false,
                   "sim_fan_stall", 0, 0, "", brCrimson_);
        drawButton({bx0 + (w4 + 6.0f) * 3.0f, y0 + 187.0f, bx1, y0 + 211.0f},
                   L"Reset Peaks", false, false, "reset_peaks");

        DrawSimSlider({bx0, y0 + 218.0f, bx1, y0 + 254.0f},
                      "slider_sim_cpu", L"Test CPU Load", std::to_wstring(snap_.simCpuLoadPct) + L" %",
                      snap_.simCpuLoadPct, 0, 100, simEnabled, brCyan_, simCpuTrackRect_);
        DrawSimSlider({bx0, y0 + 258.0f, bx1, y0 + 294.0f},
                      "slider_sim_gpu", L"Test dGPU Load", std::to_wstring(snap_.simGpuLoadPct) + L" %",
                      snap_.simGpuLoadPct, 0, 100, simEnabled, brYellow_, simGpuTrackRect_);
        DrawSimSlider({bx0, y0 + 298.0f, bx1, y0 + 334.0f},
                      "slider_sim_amb", L"Test Ambient Intake", std::to_wstring(snap_.simAmbientC) + L" °C",
                      snap_.simAmbientC, 15, 40, simEnabled, brCrimson_, simAmbTrackRect_);

        if (boxBot >= y0 + 372.0f) {
            const float qW = (bwTotal - 12.0f) / 3.0f;
            drawButton({bx0, y0 + 342.0f, bx0 + qW, y0 + 368.0f},
                       L"Idle (15%)", false, false, "sim_preset", 0);
            drawButton({bx0 + qW + 6.0f, y0 + 342.0f, bx0 + qW * 2.0f + 6.0f, y0 + 368.0f},
                       L"Compile (80%)", false, false, "sim_preset", 1);
            drawButton({bx0 + (qW + 6.0f) * 2.0f, y0 + 342.0f, bx1, y0 + 368.0f},
                       L"Stress (100%)", false, false, "sim_preset", 2);
            if (boxBot >= y0 + 404.0f) {
                std::wstring harnessNote = simEnabled
                    ? L"Virtual dry-run active: test curve steps and safety cutoffs without writing physical EC."
                    : L"Physical bridge active. Use EC Report for hardware map diagnostics or Re-probe EC after installing PawnIO.";
                DrawTextStr(harnessNote, D2D1::RectF(bx0, y0 + 374.0f, bx1, boxBot - 6.0f), fmtUi_, brMuted_);
            }
        }
    }

    // =========================================================================
    // 4. BOTTOM TELEMETRY SPARKLINE & LOG PERSISTENCE TRAY
    // =========================================================================
    D2D1_RECT_F botCard{12.0f, stageBottom + 10.0f, W - 12.0f, H - 10.0f};
    FillChamferedPanel(botCard, 10.0f, brSurface_, brBorder_, nullptr);

    const float spX0 = 24.0f;
    const float spY0 = stageBottom + 36.0f;
    const float spX1 = 276.0f;
    const float spY1 = H - 18.0f;
    sparklineRect_ = D2D1::RectF(spX0, spY0, spX1, spY1);
    const auto& activeTemps = (historyZoom30m_ && !snap_.longTempHistory.empty()) ? snap_.longTempHistory : snap_.tempHistory;
    const auto& activeF1Rpms = (historyZoom30m_ && !snap_.longFan1RpmHistory.empty()) ? snap_.longFan1RpmHistory : snap_.fan1RpmHistory;
    const auto& activeF2Rpms = (historyZoom30m_ && !snap_.longFan2RpmHistory.empty()) ? snap_.longFan2RpmHistory : snap_.fan2RpmHistory;

    std::wstring spTitle = historyZoom30m_ ? L"TRACE (30M)" : L"TRACE (5M / 60)";
    if (hoverSparklineIdx_ >= 0 && static_cast<size_t>(hoverSparklineIdx_) < activeTemps.size()) {
        const size_t si = static_cast<size_t>(hoverSparklineIdx_);
        const int sTemp = FromInternalCelsius(activeTemps[si], cfg_.fahrenheit);
        const int sRpm = (si < activeF1Rpms.size()) ? activeF1Rpms[si] : 0;
        spTitle = L"#" + std::to_wstring(si + 1) + L" · " + std::to_wstring(sTemp) + uStr + L" · " + std::to_wstring(sRpm) + L" RPM";
    }
    DrawTextStr(spTitle, D2D1::RectF(spX0, stageBottom + 14.0f, spX1 - 44.0f, stageBottom + 34.0f),
                fmtMonoSmall_, (hoverSparklineIdx_ >= 0) ? brCyan_ : brMuted_);
    drawButton({spX1 - 40.0f, stageBottom + 14.0f, spX1, stageBottom + 33.0f},
               historyZoom30m_ ? L"30M" : L"5M", historyZoom30m_, false, "toggle_zoom", 0, 0, "", brCyan_);

    rt_->FillRectangle(sparklineRect_, brWell_);
    rt_->DrawRectangle(sparklineRect_, brBorder_, 1.0f);

    if (activeTemps.size() >= 2) {
        const size_t n = activeTemps.size();
        const float denomIdx = static_cast<float>(std::max<size_t>(1, n - 1));
        for (size_t i = 1; i < n; ++i) {
            const float x0 = spX0 + (static_cast<float>(i - 1) / denomIdx) * (spX1 - spX0);
            const float x1 = spX0 + (static_cast<float>(i) / denomIdx) * (spX1 - spX0);
            const float ty0 = spY1 - std::clamp(static_cast<float>(activeTemps[i - 1] - 25) / 75.0f, 0.0f, 1.0f) * (spY1 - spY0 - 8.0f) - 4.0f;
            const float ty1 = spY1 - std::clamp(static_cast<float>(activeTemps[i] - 25) / 75.0f, 0.0f, 1.0f) * (spY1 - spY0 - 8.0f) - 4.0f;
            rt_->DrawLine(D2D1::Point2F(x0, ty0), D2D1::Point2F(x1, ty1), brCrimson_, 1.8f);

            if (i < activeF1Rpms.size()) {
                const float denom = static_cast<float>(std::max(1, model_.maxSafeRpm1));
                const float ry0 = spY1 - std::clamp(static_cast<float>(activeF1Rpms[i - 1]) / denom, 0.0f, 1.0f) * (spY1 - spY0 - 8.0f) - 4.0f;
                const float ry1 = spY1 - std::clamp(static_cast<float>(activeF1Rpms[i]) / denom, 0.0f, 1.0f) * (spY1 - spY0 - 8.0f) - 4.0f;
                rt_->DrawLine(D2D1::Point2F(x0, ry0), D2D1::Point2F(x1, ry1), brCyan_, 1.5f);
            }
            if (model_.fanCount >= 2 && i < activeF2Rpms.size()) {
                const int maxR2 = model_.maxSafeRpm2 > 0 ? model_.maxSafeRpm2 : model_.maxSafeRpm1;
                const float denom2 = static_cast<float>(std::max(1, maxR2));
                const float r2y0 = spY1 - std::clamp(static_cast<float>(activeF2Rpms[i - 1]) / denom2, 0.0f, 1.0f) * (spY1 - spY0 - 8.0f) - 4.0f;
                const float r2y1 = spY1 - std::clamp(static_cast<float>(activeF2Rpms[i]) / denom2, 0.0f, 1.0f) * (spY1 - spY0 - 8.0f) - 4.0f;
                rt_->DrawLine(D2D1::Point2F(x0, r2y0), D2D1::Point2F(x1, r2y1), brYellow_, 1.3f);
            }
        }
        if (hoverSparklineIdx_ >= 0 && static_cast<size_t>(hoverSparklineIdx_) < n) {
            const float hx = spX0 + (static_cast<float>(hoverSparklineIdx_) / denomIdx) * (spX1 - spX0);
            rt_->DrawLine(D2D1::Point2F(hx, spY0), D2D1::Point2F(hx, spY1), brCyan_, 1.0f);
        }
    }

    const float logLeft = 294.0f;
    DrawTextStr(wStatusLine_, D2D1::RectF(logLeft, stageBottom + 14.0f, W - 412.0f, stageBottom + 36.0f),
                fmtMonoSmall_, brText_);

    wchar_t hudStatsBuf[64]{};
    swprintf_s(hudStatsBuf, L"%.1f FPS · %.1fms · %llu d",
               hudFrameStats.fps,
               hudFrameStats.lastFrameMs,
               static_cast<unsigned long long>(hudFrameStats.droppedFrames));
    ID2D1SolidColorBrush* fpsBr = (hudFrameStats.lastFrameMs > FrameBudgetMonitor::kBudgetMs)
        ? brCrimson_
        : ((hudFrameStats.droppedFrames > 0) ? brYellow_ : brMint_);
    DrawTextStr(hudStatsBuf, D2D1::RectF(W - 406.0f, stageBottom + 14.0f, W - 216.0f, stageBottom + 36.0f),
                fmtMonoSmall_, fpsBr, DWRITE_TEXT_ALIGNMENT_TRAILING);

    drawButton({W - 210.0f, stageBottom + 13.0f, W - 118.0f, stageBottom + 37.0f},
               cfg_.log2File ? L"Log2File: ON" : L"Log2File", cfg_.log2File, false, "toggle_log2file", 0, 0, "", brMint_);
    drawButton({W - 112.0f, stageBottom + 13.0f, W - 20.0f, stageBottom + 37.0f},
               cfg_.log2Csv ? L"Log2Csv: ON" : L"Log2Csv", cfg_.log2Csv, false, "toggle_log2csv", 0, 0, "", brMint_);

    rt_->DrawLine(D2D1::Point2F(logLeft, stageBottom + 40.0f), D2D1::Point2F(W - 20.0f, stageBottom + 40.0f), brBorder_, 1.0f);

    float ly = stageBottom + 46.0f;
    for (size_t i = 0; i < wLogs_.size() && ly + 17.0f < H - 14.0f; ++i) {
        DrawTextStr(wLogs_[i], D2D1::RectF(logLeft, ly, W - 20.0f, ly + 17.0f), fmtMonoSmall_, brMuted_);
        ly += 17.0f;
    }

    if (snap_.emergencyActive && !emergencyDismissed_) {
        RenderEmergencyProtocolOverlay(W, H);
    }

    if (useGlitchPass) {
        rt_->SetTarget(targetBitmap_);
        rt_->SetTransform(D2D1::Matrix3x2F::Identity());
        rt_->Clear(HexColor(0x07080D));
        glitchEffect_->SetInput(0, sceneBitmap_);
        glitchEffect_->SetValue(std::to_underlying(ThermalGlitchProp::Time), glitchClockSec_);
        glitchEffect_->SetValue(std::to_underlying(ThermalGlitchProp::Intensity), glitchBurstIntensity_);
        rt_->DrawImage(glitchEffect_);
    }

    const HRESULT endHr = rt_->EndDraw();
    QueryPerformanceCounter(&tAfterRender);
    if (endHr == D2DERR_RECREATE_TARGET) {
        DiscardDeviceResources();
    } else if (swapChain_) {
        const HRESULT presentHr = swapChain_->Present(0, 0);
        QueryPerformanceCounter(&tEnd);
        if (presentHr == DXGI_ERROR_DEVICE_REMOVED || presentHr == DXGI_ERROR_DEVICE_RESET) {
            DiscardDeviceResources();
        } else if (qpcFreq_.QuadPart > 0) {
            const double invFreqMs = 1000.0 / static_cast<double>(qpcFreq_.QuadPart);
            const double renderMs = static_cast<double>(tAfterRender.QuadPart - tStart.QuadPart) * invFreqMs;
            const double presentMs = static_cast<double>(tEnd.QuadPart - tAfterRender.QuadPart) * invFreqMs;
            const double totalMs = renderMs + presentMs;

            SYSTEMTIME st{};
            GetLocalTime(&st);
            char tsBuf[32];
            std::snprintf(tsBuf, sizeof(tsBuf), "%02d/%02d/%04d %02d:%02d:%02d",
                          st.wMonth, st.wDay, st.wYear, st.wHour, st.wMinute, st.wSecond);
            const char* ctx = useGlitchPass ? "GLITCH" : (snap_.emergencyActive ? "EMERG" : "HUD");
            frameBudget_.RecordFrame(totalMs, renderMs, presentMs, tsBuf, ctx);
            if (callbacks_.onFlushFrameBudgetLogs) {
                auto dropLogs = frameBudget_.ConsumePendingDropLogs();
                if (!dropLogs.empty()) {
                    callbacks_.onFlushFrameBudgetLogs(dropLogs);
                }
            }
        }
    }
}

void ModernConsoleWindow::RenderEmergencyProtocolOverlay(float W, float H) {
    rt_->FillRectangle(D2D1::RectF(0.0f, 52.0f, W, H), brScrim_);

    const float boxW = std::min(660.0f, W - 64.0f);
    const float boxH = std::min(316.0f, H - 100.0f);
    const float x0 = (W - boxW) * 0.5f;
    const float y0 = 52.0f + ((H - 52.0f) - boxH) * 0.5f;
    const D2D1_RECT_F emRect{x0, y0, x0 + boxW, y0 + boxH};

    // High-frequency neon-red harmonic flicker
    const float flicker = 0.52f + 0.48f * std::fabs(
        std::sin(glitchClockSec_ * 27.0f) * std::cos(glitchClockSec_ * 11.3f));

    FillChamferedPanel(emRect, 14.0f, brSurface_, nullptr, nullptr);

    if (ID2D1PathGeometry* geo = GetOrCreateChamferGeo(boxW, boxH, 14.0f)) {
        rt_->SetTransform(D2D1::Matrix3x2F::Translation(emRect.left, emRect.top));
        brCrimsonGlow_->SetOpacity(0.18f + 0.36f * flicker);
        rt_->DrawGeometry(geo, brCrimsonGlow_, 10.0f);
        rt_->DrawGeometry(geo, brCrimsonGlow_, 5.0f);
        brCrimson_->SetOpacity(0.55f + 0.45f * flicker);
        rt_->DrawGeometry(geo, brCrimson_, 1.8f);
        brCrimson_->SetOpacity(1.0f);
        brCrimsonGlow_->SetOpacity(0.24f);
        rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    // Top hazard bar
    rt_->FillRectangle(D2D1::RectF(x0 + 14.0f, y0 + 2.0f, x0 + boxW - 2.0f, y0 + 40.0f), brWell_);
    brCrimson_->SetOpacity(0.60f + 0.40f * flicker);
    DrawTextStr(L"[ ! ] EMERGENCY PROTOCOL ENGAGED",
                D2D1::RectF(x0 + 20.0f, y0 + 6.0f, x0 + boxW - 160.0f, y0 + 38.0f),
                fmtTitle_, brCrimson_);
    brCrimson_->SetOpacity(1.0f);

    std::wstring badge = snap_.fanHardwareFailure ? L"FAN / EC FAULT" : L"THERMAL CRITICAL";
    D2D1_RECT_F badgeR{x0 + boxW - 150.0f, y0 + 9.0f, x0 + boxW - 14.0f, y0 + 33.0f};
    brCrimsonGlow_->SetOpacity(0.25f + 0.35f * flicker);
    rt_->FillRectangle(badgeR, brCrimsonGlow_);
    rt_->DrawRectangle(badgeR, brCrimson_, 1.2f);
    brCrimsonGlow_->SetOpacity(0.24f);
    DrawTextStr(badge, badgeR, fmtMonoSmall_, brText_, DWRITE_TEXT_ALIGNMENT_CENTER);

    // Reason + Telemetry strip
    static const std::wstring kDefaultEmergencyReason = L"CRITICAL THERMAL / HARDWARE EVENT DETECTED";
    const std::wstring& reasonW = wEmergencyReason_.empty()
        ? kDefaultEmergencyReason
        : wEmergencyReason_;
    DrawTextStr(reasonW, D2D1::RectF(x0 + 20.0f, y0 + 44.0f, x0 + boxW - 20.0f, y0 + 66.0f),
                fmtUiBold_, brYellow_);

    const int dispMax = FromInternalCelsius(snap_.maxTempC, cfg_.fahrenheit);
    const wchar_t* uStr = cfg_.fahrenheit ? L"°F" : L"°C";
    wchar_t statBuf[160]{};
    swprintf_s(statBuf, L"PEAK: %d%ls   ·   FAN 1: %d RPM (0x%02X)   ·   FAN 2: %d RPM (0x%02X)   ·   EC ERR: %d",
               dispMax, uStr, snap_.fan1Rpm, snap_.fan1Ctrl, snap_.fan2Rpm, snap_.fan2Ctrl, snap_.readErrorCount);
    DrawTextStr(statBuf, D2D1::RectF(x0 + 20.0f, y0 + 66.0f, x0 + boxW - 20.0f, y0 + 86.0f),
                fmtMonoSmall_, brMuted_);

    // Auto-scrolling EC emergency telemetry log viewport
    const D2D1_RECT_F logBox{x0 + 18.0f, y0 + 92.0f, x0 + boxW - 18.0f, y0 + boxH - 56.0f};
    rt_->FillRectangle(logBox, brBg_);
    rt_->DrawRectangle(logBox, brCrimson_, 1.0f);

    const float viewH = logBox.bottom - logBox.top - 8.0f;
    const float rowH = 18.0f;
    const size_t nLines = wEmergencyLogs_.size();
    rt_->PushAxisAlignedClip(D2D1::RectF(logBox.left + 4.0f, logBox.top + 4.0f, logBox.right - 4.0f, logBox.bottom - 4.0f),
                             D2D1_ANTIALIAS_MODE_ALIASED);
    if (nLines > 0) {
        const float contentH = static_cast<float>(nLines) * rowH;
        const float cycleH = std::max(viewH + 24.0f, contentH + 28.0f);
        const float scroll = std::fmod(emergencyScrollPx_, cycleH);
        for (int pass = 0; pass < 2; ++pass) {
            const float baseY = logBox.top + 6.0f - scroll + static_cast<float>(pass) * cycleH;
            for (size_t i = 0; i < nLines; ++i) {
                const float ly = baseY + static_cast<float>(i) * rowH;
                if (ly + rowH < logBox.top || ly > logBox.bottom) continue;
                const bool isLatest = (i + 1 == nLines);
                DrawTextStr(wEmergencyLogs_[i],
                            D2D1::RectF(logBox.left + 8.0f, ly, logBox.right - 8.0f, ly + rowH),
                            fmtMonoSmall_, isLatest ? brCrimson_ : brText_);
            }
        }
    } else {
        DrawTextStr(L"Awaiting EC emergency stream...",
                    D2D1::RectF(logBox.left + 8.0f, logBox.top + 8.0f, logBox.right - 8.0f, logBox.top + 28.0f),
                    fmtMonoSmall_, brMuted_);
    }
    rt_->PopAxisAlignedClip();

    auto drawOverlayBtn = [&](D2D1_RECT_F r, const std::wstring& label, bool primary, const std::string& action) {
        const int idx = static_cast<int>(hitRects_.size());
        const bool hov = (idx == hoverHitIdx_);
        FillChamferedPanel(r, 5.0f, primary ? brCrimson_ : (hov ? brHover_ : brWell_),
                           primary ? brCrimson_ : brBorder_, primary ? brCrimson_ : nullptr);
        DrawTextStr(label, r, fmtUiBold_, brText_, DWRITE_TEXT_ALIGNMENT_CENTER);
        hitRects_.push_back({r, action, 0, 0, "", false});
    };

    const float btnY0 = y0 + boxH - 44.0f;
    const float btnY1 = y0 + boxH - 12.0f;
    drawOverlayBtn({x0 + boxW - 320.0f, btnY0, x0 + boxW - 148.0f, btnY1}, L"RESTORE BIOS (0x80)", true, "em_bios");
    drawOverlayBtn({x0 + boxW - 140.0f, btnY0, x0 + boxW - 18.0f, btnY1}, L"ACKNOWLEDGE", false, "em_ack");
}

int ModernConsoleWindow::MapXToSliderLevel(float x, const D2D1_RECT_F& trackRect) const {
    const float w = std::max(1.0f, trackRect.right - trackRect.left);
    const float norm = std::clamp((x - trackRect.left) / w, 0.0f, 1.0f);
    const size_t idx = static_cast<size_t>(std::round(norm * static_cast<float>(kDiscreteFanStops.size() - 1)));
    return kDiscreteFanStops[std::min(idx, kDiscreteFanStops.size() - 1)];
}

void ModernConsoleWindow::UpdateSliderFromPoint(int fanIndex, float x) {
    const D2D1_RECT_F& track = (fanIndex == 0) ? fan1TrackRect_ : fan2TrackRect_;
    const int lvl = MapXToSliderLevel(x, track);
    if (callbacks_.onSetFanManualLevel) {
        callbacks_.onSetFanManualLevel(fanIndex, lvl);
    }
}

void ModernConsoleWindow::UpdateSimSliderFromPoint(DragTarget target, float x) {
    if (!callbacks_.onSetSandboxWorkload) return;
    auto mapRange = [&](const D2D1_RECT_F& tr, int lo, int hi) {
        const float w = std::max(1.0f, tr.right - tr.left);
        const float norm = std::clamp((x - tr.left) / w, 0.0f, 1.0f);
        return lo + static_cast<int>(std::round(norm * static_cast<float>(hi - lo)));
    };

    int cpu = snap_.simCpuLoadPct;
    int gpu = snap_.simGpuLoadPct;
    int amb = snap_.simAmbientC;
    if (target == DragTarget::SimCpuSlider) cpu = mapRange(simCpuTrackRect_, 0, 100);
    else if (target == DragTarget::SimGpuSlider) gpu = mapRange(simGpuTrackRect_, 0, 100);
    else if (target == DragTarget::SimAmbSlider) amb = mapRange(simAmbTrackRect_, 15, 40);
    callbacks_.onSetSandboxWorkload(cpu, gpu, amb);
}

void ModernConsoleWindow::UpdateCurveNodeFromPoint(float x, float y) {
    if (dragNodeIdx_ < 0 || !callbacks_.onEditCurvePoint) return;
    const float chartW = std::max(1.0f, chartRect_.right - chartRect_.left);
    const float chartH = std::max(1.0f, chartRect_.bottom - chartRect_.top);
    const float minT = cfg_.fahrenheit ? 95.0f : 35.0f;
    const float maxT = cfg_.fahrenheit ? 212.0f : 100.0f;

    const float nx = std::clamp((x - chartRect_.left) / chartW, 0.0f, 1.0f);
    const float ny = std::clamp((chartRect_.bottom - 11.0f - y) / std::max(1.0f, chartH - 22.0f), 0.0f, 1.0f);

    const int newTemp = static_cast<int>(std::round(minT + nx * (maxT - minT)));
    const size_t stopIdx = static_cast<size_t>(std::round(ny * static_cast<float>(kDiscreteFanStops.size() - 1)));
    const int newLvl = kDiscreteFanStops[std::min(stopIdx, kDiscreteFanStops.size() - 1)];

    const auto& c = (dragNodeFan_ == 1 && cfg_.dualFanIndependent)
        ? (snap_.smartProfileIndex == 0 ? cfg_.fan2SmartLevels1 : cfg_.fan2SmartLevels2)
        : (snap_.smartProfileIndex == 0 ? cfg_.smartLevels1 : cfg_.smartLevels2);
    if (dragNodeIdx_ < static_cast<int>(c.size())) {
        int loTemp = static_cast<int>(minT);
        int hiTemp = static_cast<int>(maxT);
        if (dragNodeIdx_ > 0) loTemp = std::max(loTemp, c[static_cast<size_t>(dragNodeIdx_ - 1)].tempC + 1);
        if (dragNodeIdx_ + 1 < static_cast<int>(c.size())) hiTemp = std::min(hiTemp, c[static_cast<size_t>(dragNodeIdx_ + 1)].tempC - 1);
        SmartLevelPoint pt = c[static_cast<size_t>(dragNodeIdx_)];
        pt.tempC = std::clamp(newTemp, loTemp, std::max(loTemp, hiTemp));
        pt.fanLevel = newLvl;
        callbacks_.onEditCurvePoint(dragNodeFan_, dragNodeIdx_, pt);
    }
}

void ModernConsoleWindow::TriggerHitAction(const HitRect& h) {
    if (h.action == "mode" && callbacks_.onSetMode) {
        callbacks_.onSetMode(static_cast<FanMode>(h.arg1));
    } else if (h.action == "smart" && callbacks_.onSetSmartProfile) {
        callbacks_.onSetSmartProfile(h.arg1);
    } else if (h.action == "toggle_autopower" && callbacks_.onSetAutoPowerSwitch) {
        callbacks_.onSetAutoPowerSwitch(!cfg_.autoPowerSwitch);
    } else if (h.action == "toggle_unit" && callbacks_.onSetFahrenheit) {
        callbacks_.onSetFahrenheit(!cfg_.fahrenheit);
    } else if (h.action == "toggle_minihud" && callbacks_.onToggleMiniHud) {
        callbacks_.onToggleMiniHud();
    } else if (h.action == "toggle_classic" && callbacks_.onToggleUiStyle) {
        callbacks_.onToggleUiStyle();
    } else if (h.action == "export_ini" && callbacks_.onExportIni) {
        callbacks_.onExportIni();
    } else if (h.action == "save_ini" && callbacks_.onSaveIniToDisk) {
        ShowToast(callbacks_.onSaveIniToDisk() ? L"Saved TPFanControl.ini" : L"Save INI failed");
    } else if (h.action == "reload_ini" && callbacks_.onReloadIniFromDisk) {
        ShowToast(callbacks_.onReloadIniFromDisk() ? L"Reloaded INI from disk" : L"INI reload failed");
    } else if (h.action == "copy_ini" && callbacks_.onCopyIniToClipboard) {
        ShowToast(callbacks_.onCopyIniToClipboard() ? L"INI copied to clipboard" : L"Clipboard copy failed");
    } else if (h.action == "import_ini" && callbacks_.onImportIniFromClipboard) {
        const std::string status = callbacks_.onImportIniFromClipboard();
        ShowToast(status.empty() ? L"Clipboard has no valid INI" : ToWide(status));
    } else if (h.action == "autofix_issue" && callbacks_.onAutoFixIniIssue) {
        ShowToast(callbacks_.onAutoFixIniIssue(h.strArg)
                      ? (h.strArg.empty() ? L"Auto-fixed INI issues" : L"Applied issue fix")
                      : L"No auto-fix needed");
    } else if (h.action == "reset_preset" && callbacks_.onResetPresetDefaults) {
        callbacks_.onResetPresetDefaults();
        ShowToast(L"Reset preset defaults");
    } else if (h.action == "cycle_probe" && callbacks_.onSetFanSensorSource) {
        const std::string& cur = (h.arg1 == 1) ? cfg_.fan2SensorSource : cfg_.fan1SensorSource;
        std::string next = "max";
        if (cur == "max") next = "cpu";
        else if (cur == "cpu") next = "gpu";
        else next = "max";
        callbacks_.onSetFanSensorSource(h.arg1, next);
    } else if (h.action == "adj_safety" && callbacks_.onAdjustSafetyLimits) {
        callbacks_.onAdjustSafetyLimits(
            h.arg1 == 0 ? h.arg2 : 0,
            h.arg1 == 1 ? h.arg2 : 0,
            h.arg1 == 2 ? h.arg2 : 0);
    } else if (h.action == "cycle_pwr_prof" && callbacks_.onCycleAutoPowerProfile) {
        callbacks_.onCycleAutoPowerProfile(h.arg1 != 0);
    } else if (h.action == "toggle_link" && callbacks_.onSetManualFansLinked) {
        callbacks_.onSetManualFansLinked(!snap_.manualFansLinked);
    } else if (h.action == "show_all" && callbacks_.onSetShowAll) {
        callbacks_.onSetShowAll(h.arg1 != 0);
    } else if (h.action == "reset_peaks" && callbacks_.onResetPeaks) {
        callbacks_.onResetPeaks();
    } else if (h.action == "toggle_ignore" && callbacks_.onToggleIgnoreSensor) {
        callbacks_.onToggleIgnoreSensor(h.strArg);
    } else if (h.action == "adj_offs" && callbacks_.onAdjustSensorOffset) {
        callbacks_.onAdjustSensorOffset(h.arg1, h.arg2);
    } else if (h.action == "toggle_log2file" && callbacks_.onSetLog2File) {
        callbacks_.onSetLog2File(!cfg_.log2File);
    } else if (h.action == "toggle_log2csv" && callbacks_.onSetLog2Csv) {
        callbacks_.onSetLog2Csv(!cfg_.log2Csv);
    } else if (h.action == "toggle_sandbox" && callbacks_.onToggleDryRunSandbox) {
        callbacks_.onToggleDryRunSandbox(!snap_.sandboxActive);
    } else if (h.action == "inject_ec_err" && callbacks_.onInjectEcReadError) {
        callbacks_.onInjectEcReadError();
    } else if (h.action == "sim_fan_stall" && callbacks_.onToggleSimFanStall) {
        callbacks_.onToggleSimFanStall();
    } else if (h.action == "em_bios" && callbacks_.onSetMode) {
        callbacks_.onSetMode(FanMode::Bios);
        emergencyDismissed_ = true;
    } else if (h.action == "em_ack") {
        emergencyDismissed_ = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (h.action == "em_reopen") {
        emergencyDismissed_ = false;
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (h.action == "sim_preset" && callbacks_.onSetSandboxWorkload) {
        if (!snap_.sandboxActive && callbacks_.onToggleDryRunSandbox &&
            snap_.activeTransport != TransportTier::VirtualDryRun) {
            callbacks_.onToggleDryRunSandbox(true);
        }
        if (h.arg1 == 0) callbacks_.onSetSandboxWorkload(15, 5, 22);
        else if (h.arg1 == 1) callbacks_.onSetSandboxWorkload(80, 35, 25);
        else callbacks_.onSetSandboxWorkload(100, 95, 31);
    } else if (h.action == "tab") {
        activeTab_ = static_cast<StageTab>(h.arg1);
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (h.action == "preset_prof" && callbacks_.onApplyModelPreset) {
        callbacks_.onApplyModelPreset(model_.id, static_cast<ThermalProfileKind>(h.arg1));
    } else if (h.action == "toggle_dual" && callbacks_.onToggleDualFanIndependent) {
        callbacks_.onToggleDualFanIndependent(!cfg_.dualFanIndependent);
    } else if (h.action == "sel_fan") {
        selectedCurveFan_ = h.arg1;
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (h.action == "add_step" && callbacks_.onAddCurvePoint) {
        callbacks_.onAddCurvePoint(h.arg1);
    } else if (h.action == "del_step" && callbacks_.onRemoveCurvePoint) {
        callbacks_.onRemoveCurvePoint(h.arg1, h.arg2);
    } else if ((h.action == "pt_temp" || h.action == "pt_lvl" || h.action == "pt_hup" || h.action == "pt_hdn") &&
               callbacks_.onEditCurvePoint) {
        const auto& c = (h.arg1 == 1 && cfg_.dualFanIndependent)
            ? (snap_.smartProfileIndex == 0 ? cfg_.fan2SmartLevels1 : cfg_.fan2SmartLevels2)
            : (snap_.smartProfileIndex == 0 ? cfg_.smartLevels1 : cfg_.smartLevels2);
        int idx = h.arg2;
        int delta = 0;
        if (h.action == "pt_temp" || h.action == "pt_lvl") {
            idx = h.arg2 / 2;
            delta = ((h.arg2 % 2) == 1) ? 1 : -1;
        }
        if (idx >= 0 && idx < static_cast<int>(c.size())) {
            SmartLevelPoint pt = c[static_cast<size_t>(idx)];
            if (h.action == "pt_temp") {
                const int minT = cfg_.fahrenheit ? 85 : 30;
                const int maxT = cfg_.fahrenheit ? 220 : 105;
                pt.tempC = std::clamp(pt.tempC + delta, minT, maxT);
            }
            else if (h.action == "pt_lvl") pt.fanLevel = StepDiscreteFanStop(pt.fanLevel, delta);
            else if (h.action == "pt_hup") pt.hystUp = (pt.hystUp + 1) % 6;
            else if (h.action == "pt_hdn") pt.hystDown = (pt.hystDown + 1) % 6;
            callbacks_.onEditCurvePoint(h.arg1, idx, pt);
        }
    } else if (h.action == "flt_series") {
        filterSeries_ = (h.arg1 < 0) ? std::nullopt : std::optional<ThinkPadSeries>(static_cast<ThinkPadSeries>(h.arg1));
        catalogScroll_ = 0;
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (h.action == "flt_arch") {
        filterArch_ = (h.arg1 < 0) ? std::nullopt : std::optional<CpuArchitecture>(static_cast<CpuArchitecture>(h.arg1));
        catalogScroll_ = 0;
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (h.action == "apply_model" && callbacks_.onApplyModelPreset) {
        callbacks_.onApplyModelPreset(h.strArg, cfg_.thermalProfile);
        ShowToast(L"Applied model profile");
    } else if (h.action == "elevate" && callbacks_.onRestartElevated) {
        if (!snap_.isElevated) {
            callbacks_.onRestartElevated();
        } else {
            ShowToast(L"Already running elevated");
        }
    } else if (h.action == "reprobe" && callbacks_.onReprobeTransports) {
        callbacks_.onReprobeTransports();
        ShowToast(L"Re-probed hardware bridge");
    } else if (h.action == "open_folder" && callbacks_.onOpenAppFolder) {
        callbacks_.onOpenAppFolder();
    } else if (h.action == "svc_cmd" && callbacks_.onManageService) {
        callbacks_.onManageService(h.arg1);
    } else if (h.action == "toggle_twr" && callbacks_.onSetUseTwr) {
        callbacks_.onSetUseTwr(!cfg_.useTwr);
        ShowToast(!cfg_.useTwr ? L"UseTWR enabled" : L"UseTWR disabled");
    } else if (h.action == "toggle_top" && callbacks_.onSetStayOnTop) {
        callbacks_.onSetStayOnTop(!cfg_.stayOnTop);
        ShowToast(!cfg_.stayOnTop ? L"Always on Top ON" : L"Always on Top OFF");
    } else if (h.action == "toggle_balloons" && callbacks_.onSetNoBallons) {
        callbacks_.onSetNoBallons(!cfg_.noBallons);
        ShowToast(cfg_.noBallons ? L"Tray alerts enabled" : L"Tray alerts muted");
    } else if (h.action == "cycle_prio" && callbacks_.onSetProcessPriority) {
        const int nextPrio = (cfg_.processPriority + 1) % 6;
        callbacks_.onSetProcessPriority(nextPrio);
    } else if (h.action == "ec_report" && callbacks_.onEcReport) {
        callbacks_.onEcReport();
    } else if (h.action == "take_control" && callbacks_.onTakeOwnership) {
        callbacks_.onTakeOwnership();
    } else if (h.action == "toggle_autostart" && callbacks_.onToggleAutoStart) {
        callbacks_.onToggleAutoStart();
    } else if (h.action == "run_wizard" && callbacks_.onRunWizard) {
        callbacks_.onRunWizard();
    } else if (h.action == "check_updates" && callbacks_.onCheckUpdates) {
        callbacks_.onCheckUpdates();
    } else if (h.action == "start_calib" && callbacks_.onStartCalibration) {
        callbacks_.onStartCalibration();
    } else if (h.action == "toggle_smooth" && callbacks_.onToggleSmoothing) {
        callbacks_.onToggleSmoothing();
    } else if (h.action == "toggle_quiet" && callbacks_.onToggleQuietTimer) {
        callbacks_.onToggleQuietTimer(snap_.quietTimerRemainingSec > 0 ? 0 : h.arg1);
    } else if (h.action == "toggle_zoom") {
        historyZoom30m_ = !historyZoom30m_;
        hoverSparklineIdx_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void ModernConsoleWindow::OnPointerDown(float x, float y) {
    keyboardFocusVisible_ = false;
    const bool modalOpen = IsEmergencyModalOpen();
    if (!modalOpen && activeTab_ == StageTab::Curves) {
        for (size_t i = 0; i < curveNodes_.size(); ++i) {
            const auto& nd = curveNodes_[i];
            const float dx = x - nd.cx;
            const float dy = y - nd.cy;
            if ((dx * dx + dy * dy) <= 100.0f) {
                dragTarget_ = DragTarget::CurveNode;
                dragNodeFan_ = nd.fanIndex;
                dragNodeIdx_ = nd.pointIdx;
                SetCapture(hwnd_);
                InvalidateRect(hwnd_, nullptr, FALSE);
                return;
            }
        }
    }

    for (size_t ri = hitRects_.size(); ri-- > 0;) {
        const auto& h = hitRects_[ri];
        if (modalOpen && y >= 52.0f && h.action != "em_bios" && h.action != "em_ack") {
            continue;
        }
        if (x >= h.rect.left && x <= h.rect.right && y >= h.rect.top && y <= h.rect.bottom) {
            if (h.action == "slider_fan1") {
                dragTarget_ = DragTarget::Fan1Slider;
                SetCapture(hwnd_);
                UpdateSliderFromPoint(0, x);
                return;
            }
            if (h.action == "slider_fan2") {
                dragTarget_ = DragTarget::Fan2Slider;
                SetCapture(hwnd_);
                UpdateSliderFromPoint(1, x);
                return;
            }
            if (h.action == "slider_sim_cpu") {
                dragTarget_ = DragTarget::SimCpuSlider;
                SetCapture(hwnd_);
                UpdateSimSliderFromPoint(DragTarget::SimCpuSlider, x);
                return;
            }
            if (h.action == "slider_sim_gpu") {
                dragTarget_ = DragTarget::SimGpuSlider;
                SetCapture(hwnd_);
                UpdateSimSliderFromPoint(DragTarget::SimGpuSlider, x);
                return;
            }
            if (h.action == "slider_sim_amb") {
                dragTarget_ = DragTarget::SimAmbSlider;
                SetCapture(hwnd_);
                UpdateSimSliderFromPoint(DragTarget::SimAmbSlider, x);
                return;
            }
            TriggerHitAction(h);
            break;
        }
    }
}

void ModernConsoleWindow::OnPointerMove(float x, float y) {
    if (dragTarget_ == DragTarget::Fan1Slider) {
        UpdateSliderFromPoint(0, x);
        return;
    }
    if (dragTarget_ == DragTarget::Fan2Slider) {
        UpdateSliderFromPoint(1, x);
        return;
    }
    if (dragTarget_ == DragTarget::SimCpuSlider ||
        dragTarget_ == DragTarget::SimGpuSlider ||
        dragTarget_ == DragTarget::SimAmbSlider) {
        UpdateSimSliderFromPoint(dragTarget_, x);
        return;
    }
    if (dragTarget_ == DragTarget::CurveNode) {
        UpdateCurveNodeFromPoint(x, y);
        return;
    }

    const bool modalOpen = IsEmergencyModalOpen();
    int nextSparkHover = -1;
    const auto& activeTemps = (historyZoom30m_ && !snap_.longTempHistory.empty()) ? snap_.longTempHistory : snap_.tempHistory;
    if (!modalOpen && activeTemps.size() >= 2 &&
        x >= sparklineRect_.left && x <= sparklineRect_.right &&
        y >= sparklineRect_.top && y <= sparklineRect_.bottom) {
        const float norm = std::clamp((x - sparklineRect_.left) / std::max(1.0f, sparklineRect_.right - sparklineRect_.left), 0.0f, 1.0f);
        const int idx = static_cast<int>(std::round(norm * static_cast<float>(activeTemps.size() - 1)));
        if (idx >= 0 && static_cast<size_t>(idx) < activeTemps.size()) {
            nextSparkHover = idx;
        }
    }

    int nextNodeHover = -1;
    if (!modalOpen && activeTab_ == StageTab::Curves) {
        for (size_t i = 0; i < curveNodes_.size(); ++i) {
            const float dx = x - curveNodes_[i].cx;
            const float dy = y - curveNodes_[i].cy;
            if ((dx * dx + dy * dy) <= 100.0f) {
                nextNodeHover = static_cast<int>(i);
                break;
            }
        }
    }

    int nextHitHover = -1;
    if (nextNodeHover < 0) {
        for (size_t ri = hitRects_.size(); ri-- > 0;) {
            const auto& h = hitRects_[ri];
            if (modalOpen && y >= 52.0f && h.action != "em_bios" && h.action != "em_ack") {
                continue;
            }
            const auto& r = h.rect;
            if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
                nextHitHover = static_cast<int>(ri);
                break;
            }
        }
    }

    if (nextNodeHover != hoverNodeIdx_ || nextHitHover != hoverHitIdx_ || nextSparkHover != hoverSparklineIdx_) {
        hoverNodeIdx_ = nextNodeHover;
        hoverHitIdx_ = nextHitHover;
        hoverSparklineIdx_ = nextSparkHover;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void ModernConsoleWindow::OnPointerUp(float /*x*/, float /*y*/) {
    if (dragTarget_ != DragTarget::None) {
        dragTarget_ = DragTarget::None;
        dragNodeIdx_ = -1;
        ReleaseCapture();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void ModernConsoleWindow::OnWheel(int delta) {
    if (IsEmergencyModalOpen()) return;
    const int step = (delta > 0) ? -1 : 1;
    if (activeTab_ == StageTab::Catalog) {
        catalogScroll_ = std::max(0, catalogScroll_ + step);
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (activeTab_ == StageTab::IniValidator) {
        iniScroll_ = std::max(0, iniScroll_ + step * 3);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void ModernConsoleWindow::OnKeyDown(WPARAM vk) {
    if (vk == VK_ESCAPE && IsEmergencyModalOpen()) {
        emergencyDismissed_ = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

    if (ctrl && vk == 'S' && callbacks_.onSaveIniToDisk) {
        ShowToast(callbacks_.onSaveIniToDisk() ? L"Saved TPFanControl.ini" : L"Save INI failed");
        return;
    }
    if (vk == VK_F5 && callbacks_.onReloadIniFromDisk) {
        ShowToast(callbacks_.onReloadIniFromDisk() ? L"Reloaded INI from disk" : L"INI reload failed");
        return;
    }
    if (ctrl && vk == 'C' && callbacks_.onCopyIniToClipboard) {
        ShowToast(callbacks_.onCopyIniToClipboard() ? L"INI copied to clipboard" : L"Clipboard copy failed");
        return;
    }
    if (ctrl && vk == 'V' && callbacks_.onImportIniFromClipboard) {
        const std::string st = callbacks_.onImportIniFromClipboard();
        ShowToast(st.empty() ? L"Clipboard has no valid INI" : ToWide(st));
        return;
    }

    if (vk == VK_TAB && !hitRects_.empty()) {
        const bool modalOpen = IsEmergencyModalOpen();
        std::vector<size_t> focusable;
        focusable.reserve(hitRects_.size());
        for (size_t i = 0; i < hitRects_.size(); ++i) {
            if (modalOpen && hitRects_[i].action != "em_bios" && hitRects_[i].action != "em_ack") continue;
            focusable.push_back(i);
        }
        if (!focusable.empty()) {
            size_t curPos = 0;
            bool found = false;
            for (size_t k = 0; k < focusable.size(); ++k) {
                if (MatchesFocusTarget(hitRects_[focusable[k]])) {
                    curPos = k;
                    found = true;
                    break;
                }
            }
            size_t nextPos = 0;
            if (!found) {
                nextPos = shift ? (focusable.size() - 1) : 0;
            } else {
                nextPos = shift
                    ? ((curPos == 0) ? (focusable.size() - 1) : (curPos - 1))
                    : ((curPos + 1) % focusable.size());
            }
            const auto& tgt = hitRects_[focusable[nextPos]];
            keyboardFocusVisible_ = true;
            focusAction_ = tgt.action;
            focusArg1_ = tgt.arg1;
            focusArg2_ = tgt.arg2;
            focusStrArg_ = tgt.strArg;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return;
    }

    if ((vk == VK_RETURN || vk == VK_SPACE) && keyboardFocusVisible_) {
        for (const auto& h : hitRects_) {
            if (MatchesFocusTarget(h)) {
                TriggerHitAction(h);
                break;
            }
        }
        return;
    }

    if ((vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) && keyboardFocusVisible_) {
        const int delta = (vk == VK_RIGHT || vk == VK_UP) ? 1 : -1;
        if ((focusAction_ == "slider_fan1" || focusAction_ == "slider_fan2") && callbacks_.onSetFanManualLevel) {
            const int fanIdx = (focusAction_ == "slider_fan2") ? 1 : 0;
            const int curLvl = (fanIdx == 0) ? snap_.manualSpeedFan1
                                             : (snap_.manualFansLinked ? snap_.manualSpeedFan1 : snap_.manualSpeedFan2);
            callbacks_.onSetFanManualLevel(fanIdx, StepDiscreteFanStop(curLvl, delta));
            return;
        }
        if ((focusAction_ == "slider_sim_cpu" || focusAction_ == "slider_sim_gpu" || focusAction_ == "slider_sim_amb") &&
            callbacks_.onSetSandboxWorkload) {
            int cpu = snap_.simCpuLoadPct;
            int gpu = snap_.simGpuLoadPct;
            int amb = snap_.simAmbientC;
            if (focusAction_ == "slider_sim_cpu") cpu = std::clamp(cpu + delta * 5, 0, 100);
            else if (focusAction_ == "slider_sim_gpu") gpu = std::clamp(gpu + delta * 5, 0, 100);
            else amb = std::clamp(amb + delta, 15, 40);
            callbacks_.onSetSandboxWorkload(cpu, gpu, amb);
            return;
        }
        if (focusAction_ == "tab") {
            const int nextTab = (static_cast<int>(activeTab_) + (delta > 0 ? 1 : 3)) % 4;
            activeTab_ = static_cast<StageTab>(nextTab);
            focusArg1_ = nextTab;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
    }

    if (vk == '1') { activeTab_ = StageTab::Curves; InvalidateRect(hwnd_, nullptr, FALSE); }
    else if (vk == '2') { activeTab_ = StageTab::Catalog; InvalidateRect(hwnd_, nullptr, FALSE); }
    else if (vk == '3') { activeTab_ = StageTab::IniValidator; InvalidateRect(hwnd_, nullptr, FALSE); }
    else if (vk == '4') { activeTab_ = StageTab::EcDiagnostics; InvalidateRect(hwnd_, nullptr, FALSE); }
    else if (vk == 'M' && callbacks_.onToggleMiniHud) { callbacks_.onToggleMiniHud(); }
    else if (vk == 'U' && callbacks_.onSetFahrenheit) { callbacks_.onSetFahrenheit(!cfg_.fahrenheit); }
    else if (!ctrl && vk == 'C' && callbacks_.onToggleUiStyle) { callbacks_.onToggleUiStyle(); }
}

LRESULT CALLBACK ModernConsoleWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ModernConsoleWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<ModernConsoleWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<ModernConsoleWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ModernConsoleWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    const UINT winDpi = hwnd_ ? std::max<UINT>(96, GetDpiForWindow(hwnd_)) : 96;
    const float dpiScale = 96.0f / static_cast<float>(winDpi);
    switch (msg) {
        case WM_TIMER:
            if (wp == kAnimTimerId && IsWindowVisible(hwnd_)) {
                StepAnimation();
            }
            return 0;
        case WM_PAINT:
        case WM_DISPLAYCHANGE: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            Render();
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) {
                isMinimized_ = true;
                StopAnimTimer();
            } else {
                isMinimized_ = false;
                if (IsWindowVisible(hwnd_)) {
                    EnsureAnimTimer();
                }
                ResizeSwapChain(LOWORD(lp), HIWORD(lp));
            }
            return 0;
        case WM_DPICHANGED: {
            const auto* suggested = reinterpret_cast<const RECT*>(lp);
            if (suggested) {
                SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                             suggested->right - suggested->left,
                             suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (rt_) {
                const float newDpi = static_cast<float>(std::max<UINT>(96, HIWORD(wp)));
                rt_->SetDpi(newDpi, newDpi);
                if (!CreateSwapChainBitmaps()) {
                    DiscardDeviceResources();
                }
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            SetFocus(hwnd_);
            OnPointerDown(static_cast<float>(static_cast<short>(LOWORD(lp))) * dpiScale,
                          static_cast<float>(static_cast<short>(HIWORD(lp))) * dpiScale);
            return 0;
        case WM_MOUSEMOVE: {
            if (!mouseTracked_) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&tme);
                mouseTracked_ = true;
            }
            OnPointerMove(static_cast<float>(static_cast<short>(LOWORD(lp))) * dpiScale,
                          static_cast<float>(static_cast<short>(HIWORD(lp))) * dpiScale);
            return 0;
        }
        case WM_LBUTTONUP:
            OnPointerUp(static_cast<float>(static_cast<short>(LOWORD(lp))) * dpiScale,
                        static_cast<float>(static_cast<short>(HIWORD(lp))) * dpiScale);
            return 0;
        case WM_CAPTURECHANGED:
            dragTarget_ = DragTarget::None;
            dragNodeIdx_ = -1;
            return 0;
        case WM_MOUSELEAVE:
            mouseTracked_ = false;
            hoverHitIdx_ = -1;
            hoverNodeIdx_ = -1;
            hoverSparklineIdx_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            if (mmi) {
                const float invScale = static_cast<float>(std::max<UINT>(96, GetDpiForWindow(hwnd_))) / 96.0f;
                mmi->ptMinTrackSize.x = static_cast<LONG>(1080.0f * invScale);
                mmi->ptMinTrackSize.y = static_cast<LONG>(680.0f * invScale);
            }
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                if (hoverNodeIdx_ >= 0 || dragTarget_ == DragTarget::CurveNode) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                    return TRUE;
                }
                if (dragTarget_ == DragTarget::Fan1Slider || dragTarget_ == DragTarget::Fan2Slider ||
                    dragTarget_ == DragTarget::SimCpuSlider || dragTarget_ == DragTarget::SimGpuSlider ||
                    dragTarget_ == DragTarget::SimAmbSlider ||
                    (hoverHitIdx_ >= 0 && static_cast<size_t>(hoverHitIdx_) < hitRects_.size() &&
                     hitRects_[static_cast<size_t>(hoverHitIdx_)].useSizeCursor)) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
                if (hoverHitIdx_ >= 0) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        case WM_MOUSEWHEEL:
            OnWheel(GET_WHEEL_DELTA_WPARAM(wp));
            return 0;
        case WM_KEYDOWN:
            OnKeyDown(wp);
            return 0;
        case WM_CLOSE:
            if (callbacks_.onMinimizeToTray) callbacks_.onMinimizeToTray();
            return 0;
        case WM_NCDESTROY: {
            StopAnimTimer();
            DiscardDeviceResources();
            HWND h = hwnd_;
            hwnd_ = nullptr;
            if (h) SetWindowLongPtrW(h, GWLP_USERDATA, 0);
            return DefWindowProcW(h, msg, wp, lp);
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

#endif

} // namespace tpfan
