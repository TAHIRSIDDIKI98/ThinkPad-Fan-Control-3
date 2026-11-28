#pragma once

#include "../core/Types.hpp"
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace tpfan {

class TrayIconHost {
public:
    TrayIconHost() = default;
    ~TrayIconHost();

#ifdef _WIN32
    bool Attach(HWND ownerHwnd, HINSTANCE hInstance);
    void Detach();
    void Update(const TelemetrySnapshot& snap, const AppConfig& cfg, int maxSafeRpm = 5000);
    void ShowBalloon(const std::wstring& title, const std::wstring& message, DWORD infoFlags = NIIF_WARNING);
    void ShowContextMenu(HWND ownerHwnd, const TelemetrySnapshot& snap, const AppConfig& cfg);
    void RebuildOnTaskbarRestart();

private:
    HFONT GetOrCreateTrayFont(int fontPt, UINT dpi);
    HICON CreateDynamicTempIcon(
        int tempDisplay,
        int fan1Rpm,
        int fan1Ctrl,
        int maxSafeRpm,
        int trayIconMode,
        TrayColor color,
        bool fanRunning,
        bool iconColorFan,
        UINT dpi);

    HWND ownerHwnd_ = nullptr;
    HINSTANCE hInstance_ = nullptr;
    NOTIFYICONDATAW nid_{};
    HICON currentDynamicIcon_ = nullptr;
    HFONT cachedFont_ = nullptr;
    int cachedFontPt_ = 0;
    UINT cachedFontDpi_ = 0;
    bool attached_ = false;
    bool hasCachedIcon_ = false;
    int cachedTemp_ = 0;
    int cachedFanRpm_ = 0;
    int cachedFanCtrl_ = 0x80;
    int cachedMaxSafeRpm_ = 5000;
    int cachedTrayIconMode_ = 0;
    TrayColor cachedColor_ = TrayColor::Blue;
    bool cachedFanRunning_ = false;
    bool cachedIconColorFan_ = true;
    bool cachedShowTempIcon_ = true;
    UINT cachedDpi_ = 96;
    std::wstring cachedTooltip_;
#endif
};

} // namespace tpfan
