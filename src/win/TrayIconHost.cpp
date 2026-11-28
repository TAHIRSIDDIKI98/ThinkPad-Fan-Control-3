#include "TrayIconHost.hpp"
#include "../../res/resource.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

namespace tpfan {

TrayIconHost::~TrayIconHost() {
#ifdef _WIN32
    Detach();
#endif
}

#ifdef _WIN32

namespace {

COLORREF TrayColorToRgb(TrayColor c) {
    switch (c) {
        case TrayColor::Gray:   return RGB(100, 116, 139);
        case TrayColor::Blue:   return RGB(37, 99, 235);
        case TrayColor::Yellow: return RGB(202, 138, 4);
        case TrayColor::Orange: return RGB(234, 88, 12);
        case TrayColor::Red:    return RGB(220, 38, 38);
    }
    return RGB(37, 99, 235);
}

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(0, len - 1)), L'\0');
    if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

} // namespace

bool TrayIconHost::Attach(HWND ownerHwnd, HINSTANCE hInstance) {
    if (!ownerHwnd) return false;
    if (attached_ || currentDynamicIcon_) {
        Detach();
    }
    ownerHwnd_ = ownerHwnd;
    hInstance_ = hInstance;
    nid_ = {};
    nid_.cbSize = sizeof(NOTIFYICONDATAW);
    nid_.hWnd = ownerHwnd_;
    nid_.uID = 1;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.uCallbackMessage = WM_APP_TRAY_CALLBACK;
    nid_.hIcon = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_TRAY_BLUE));
    wcscpy_s(nid_.szTip, L"TPFanCtrl3");
    attached_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
    hasCachedIcon_ = false;
    cachedTooltip_.clear();
    return attached_;
}

void TrayIconHost::Detach() {
    if (attached_) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        attached_ = false;
    }
    if (currentDynamicIcon_) {
        DestroyIcon(currentDynamicIcon_);
        currentDynamicIcon_ = nullptr;
    }
    if (cachedFont_) {
        DeleteObject(cachedFont_);
        cachedFont_ = nullptr;
        cachedFontPt_ = 0;
        cachedFontDpi_ = 0;
    }
    hasCachedIcon_ = false;
    cachedTooltip_.clear();
}

void TrayIconHost::RebuildOnTaskbarRestart() {
    if (!ownerHwnd_) return;
    attached_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
    hasCachedIcon_ = false;
    cachedTooltip_.clear();
}

HFONT TrayIconHost::GetOrCreateTrayFont(int fontPt, UINT dpi) {
    if (cachedFont_ && cachedFontPt_ == fontPt && cachedFontDpi_ == dpi) {
        return cachedFont_;
    }
    if (cachedFont_) {
        DeleteObject(cachedFont_);
        cachedFont_ = nullptr;
    }
    cachedFont_ = CreateFontW(
        -MulDiv(fontPt, static_cast<int>(dpi), 96), 0, 0, 0, FW_BOLD,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_SWISS, L"Segoe UI");
    cachedFontPt_ = fontPt;
    cachedFontDpi_ = dpi;
    return cachedFont_;
}

HICON TrayIconHost::CreateDynamicTempIcon(
    int tempDisplay,
    int fan1Rpm,
    int fan1Ctrl,
    int maxSafeRpm,
    int trayIconMode,
    TrayColor color,
    bool fanRunning,
    bool iconColorFan,
    UINT dpi) {
    const int size = MulDiv(16, static_cast<int>(dpi), 96);
    HDC screenDc = GetDC(nullptr);
    if (!screenDc) return nullptr;
    HDC memDc = CreateCompatibleDC(screenDc);
    HDC maskDc = CreateCompatibleDC(screenDc);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP colorBmp = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP maskBmp = CreateBitmap(size, size, 1, 1, nullptr);
    if (!memDc || !maskDc || !colorBmp || !maskBmp) {
        if (colorBmp) DeleteObject(colorBmp);
        if (maskBmp) DeleteObject(maskBmp);
        if (memDc) DeleteDC(memDc);
        if (maskDc) DeleteDC(maskDc);
        ReleaseDC(nullptr, screenDc);
        return nullptr;
    }

    HGDIOBJ oldColor = SelectObject(memDc, colorBmp);
    HGDIOBJ oldMask = SelectObject(maskDc, maskBmp);

    // Clear mask to 0 (opaque)
    RECT rc{0, 0, size, size};
    HBRUSH blackBrush = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    FillRect(maskDc, &rc, blackBrush);

    // Fill background with semantic thermal color or green when fan active
    COLORREF bg = TrayColorToRgb(color);
    if (iconColorFan && fanRunning && color == TrayColor::Blue) {
        bg = RGB(16, 155, 102);
    }
    if (trayIconMode == 1) {
        bg = RGB(15, 23, 42);
    }
    if (HBRUSH bgBrush = CreateSolidBrush(bg)) {
        FillRect(memDc, &rc, bgBrush);
        DeleteObject(bgBrush);
    }

    // Crisp 1px border
    if (HPEN borderPen = CreatePen(PS_SOLID, 1, RGB(24, 24, 27))) {
        HGDIOBJ oldPen = SelectObject(memDc, borderPen);
        HGDIOBJ oldNullBrush = SelectObject(memDc, GetStockObject(NULL_BRUSH));
        Rectangle(memDc, 0, 0, size, size);
        SelectObject(memDc, oldNullBrush);
        SelectObject(memDc, oldPen);
        DeleteObject(borderPen);
    }

    SetBkMode(memDc, TRANSPARENT);
    SetTextColor(memDc, RGB(255, 255, 255));

    if (trayIconMode == 1) {
        // Mode 1: Live RPM gauge bar across bottom + "kRPM" / numeric kRPM digit
        const int denom = std::max(1000, maxSafeRpm);
        const int fillW = std::clamp((fan1Rpm * (size - 2)) / denom, 0, size - 2);
        if (fillW > 0) {
            RECT barRc{1, size - 5, 1 + fillW, size - 1};
            HBRUSH barBr = CreateSolidBrush(fanRunning ? RGB(0, 240, 255) : RGB(100, 116, 139));
            if (barBr) {
                FillRect(memDc, &barRc, barBr);
                DeleteObject(barBr);
            }
        }
        const int rpmK = std::clamp((fan1Rpm + 50) / 100, 0, 99);
        wchar_t rBuf[8]{};
        swprintf_s(rBuf, L"%d.%d", rpmK / 10, rpmK % 10);
        HFONT font = GetOrCreateTrayFont(7, dpi);
        HGDIOBJ oldFont = font ? SelectObject(memDc, font) : nullptr;
        RECT txtRc{0, 0, size, size - 4};
        DrawTextW(memDc, rBuf, -1, &txtRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (font) {
            SelectObject(memDc, oldFont);
        }
    } else if (trayIconMode == 2) {
        // Mode 2: Dual Temp top + Fan Level stop bottom ("L4" / "B" / "M")
        const int clampedTemp = std::clamp(tempDisplay, 0, 99);
        wchar_t tBuf[8]{};
        swprintf_s(tBuf, L"%d", clampedTemp);
        HFONT font = GetOrCreateTrayFont(7, dpi);
        HGDIOBJ oldFont = font ? SelectObject(memDc, font) : nullptr;
        RECT topRc{0, 0, size, (size * 2) / 3};
        DrawTextW(memDc, tBuf, -1, &topRc, DT_CENTER | DT_TOP | DT_SINGLELINE);

        RECT botRc{1, size - 5, size - 1, size - 1};
        const int barLevel = (fan1Ctrl == 128) ? 8 : (fan1Ctrl == 64 ? 8 : std::clamp(fan1Ctrl, 0, 7));
        const int barW = std::max(1, ((size - 2) * barLevel) / 8);
        RECT lvlFill{1, size - 4, 1 + barW, size - 1};
        HBRUSH lvlBr = CreateSolidBrush((fan1Ctrl == 128) ? RGB(252, 238, 10) : RGB(0, 255, 159));
        if (lvlBr) {
            FillRect(memDc, &lvlFill, lvlBr);
            DeleteObject(lvlBr);
        }
        (void)botRc;
        if (font) {
            SelectObject(memDc, oldFont);
        }
    } else {
        // Mode 0: Numeric Temperature (default)
        const int clampedTemp = std::clamp(tempDisplay, 0, 999);
        const int fontPt = (clampedTemp >= 100) ? 8 : 10;
        HFONT font = GetOrCreateTrayFont(fontPt, dpi);
        HGDIOBJ oldFont = font ? SelectObject(memDc, font) : nullptr;

        wchar_t numBuf[8]{};
        swprintf_s(numBuf, L"%d", clampedTemp);
        DrawTextW(memDc, numBuf, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (font) {
            SelectObject(memDc, oldFont);
        }
    }

    SelectObject(memDc, oldColor);
    SelectObject(memDc, oldMask);

    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmMask = maskBmp;
    ii.hbmColor = colorBmp;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(colorBmp);
    DeleteObject(maskBmp);
    DeleteDC(memDc);
    DeleteDC(maskDc);
    ReleaseDC(nullptr, screenDc);
    return icon;
}

void TrayIconHost::Update(const TelemetrySnapshot& snap, const AppConfig& cfg, int maxSafeRpm) {
    if (!attached_) return;

    const int safeMaxRpm = std::max(1000, maxSafeRpm);
    const int dispTemp = FromInternalCelsius(snap.maxTempC, cfg.fahrenheit);
    const bool fanRunning = (snap.fan1Rpm > 0 || snap.fan2Rpm > 0);
    const int iconMode = std::clamp(cfg.trayIconMode, 0, 2);
    UINT dpi = 96;
    if (ownerHwnd_) {
        dpi = GetDpiForWindow(ownerHwnd_);
        if (dpi == 0) dpi = 96;
    }

    const bool modeNeedsRpm = (iconMode == 1 && (std::abs(cachedFanRpm_ - snap.fan1Rpm) >= 50 || cachedMaxSafeRpm_ != safeMaxRpm));
    const bool modeNeedsCtrl = (iconMode == 2 && cachedFanCtrl_ != snap.fan1Ctrl);
    const bool iconChanged = !hasCachedIcon_ ||
        cachedTemp_ != dispTemp ||
        cachedTrayIconMode_ != iconMode ||
        modeNeedsRpm ||
        modeNeedsCtrl ||
        cachedColor_ != snap.trayColor ||
        cachedFanRunning_ != fanRunning ||
        cachedIconColorFan_ != cfg.iconColorFan ||
        cachedShowTempIcon_ != cfg.showTempIcon ||
        cachedDpi_ != dpi;

    if (iconChanged) {
        if (cfg.showTempIcon) {
            HICON newIcon = CreateDynamicTempIcon(
                dispTemp, snap.fan1Rpm, snap.fan1Ctrl, safeMaxRpm, iconMode,
                snap.trayColor, fanRunning, cfg.iconColorFan, dpi);
            if (newIcon) {
                if (currentDynamicIcon_) DestroyIcon(currentDynamicIcon_);
                currentDynamicIcon_ = newIcon;
                nid_.hIcon = currentDynamicIcon_;
            }
        } else {
            if (currentDynamicIcon_) {
                DestroyIcon(currentDynamicIcon_);
                currentDynamicIcon_ = nullptr;
            }
            int resId = IDI_TRAY_BLUE;
            switch (snap.trayColor) {
                case TrayColor::Gray: resId = IDI_TRAY_GRAY; break;
                case TrayColor::Blue: resId = IDI_TRAY_BLUE; break;
                case TrayColor::Yellow: resId = IDI_TRAY_YELLOW; break;
                case TrayColor::Orange: resId = IDI_TRAY_ORANGE; break;
                case TrayColor::Red: resId = IDI_TRAY_RED; break;
            }
            nid_.hIcon = LoadIconW(hInstance_, MAKEINTRESOURCEW(resId));
        }
        hasCachedIcon_ = true;
        cachedTemp_ = dispTemp;
        cachedFanRpm_ = snap.fan1Rpm;
        cachedFanCtrl_ = snap.fan1Ctrl;
        cachedMaxSafeRpm_ = safeMaxRpm;
        cachedTrayIconMode_ = iconMode;
        cachedColor_ = snap.trayColor;
        cachedFanRunning_ = fanRunning;
        cachedIconColorFan_ = cfg.iconColorFan;
        cachedShowTempIcon_ = cfg.showTempIcon;
        cachedDpi_ = dpi;
    }

    std::wstring tip = L"TPFanCtrl3: " + ToWide(snap.titleSummary) +
                       L" | " + std::to_wstring(snap.fan1Rpm) + L"/" + std::to_wstring(snap.fan2Rpm) + L" RPM";
    if (!snap.modelVerified) {
        tip += L" [RO]";
    }
    const bool tipChanged = (tip != cachedTooltip_);
    if (iconChanged || tipChanged) {
        wcsncpy_s(nid_.szTip, tip.c_str(), _TRUNCATE);
        cachedTooltip_ = std::move(tip);
        Shell_NotifyIconW(NIM_MODIFY, &nid_);
    }
}

void TrayIconHost::ShowBalloon(const std::wstring& title, const std::wstring& message, DWORD infoFlags) {
    if (!attached_ || !ownerHwnd_) return;
    NOTIFYICONDATAW bnid = nid_;
    bnid.uFlags = NIF_INFO;
    bnid.dwInfoFlags = infoFlags;
    wcsncpy_s(bnid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(bnid.szInfo, message.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &bnid);
}

void TrayIconHost::ShowContextMenu(HWND ownerHwnd, const TelemetrySnapshot& snap, const AppConfig& cfg) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_TRAY_SHOW, L"Show Console");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_HIDE, L"Minimize to Tray");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_TOGGLE_UI,
                cfg.uiStyle == UiStyle::ClassicDialog ? L"Switch to Modern Dark Console" : L"Switch to Classic Dialog");
    AppendMenuW(menu, MF_STRING | (cfg.uiStyle == UiStyle::MiniHud ? MF_CHECKED : 0),
                IDM_TRAY_MINI_HUD, L"Compact Floating Mini-HUD");
    AppendMenuW(menu, MF_STRING | (cfg.stayOnTop ? MF_CHECKED : 0),
                IDM_TRAY_STAY_ON_TOP, L"Always on Top");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(menu, MF_STRING | (snap.currentMode == FanMode::Bios ? MF_CHECKED : 0),
                IDM_TRAY_BIOS, L"BIOS Mode (0x80)");
    std::wstring sm1 = L"Smart Mode 1: " + ToWide(cfg.menuLabelSm1);
    std::wstring sm2 = L"Smart Mode 2: " + ToWide(cfg.menuLabelSm2);
    AppendMenuW(menu, MF_STRING | (snap.currentMode == FanMode::Smart && snap.smartProfileIndex == 0 ? MF_CHECKED : 0),
                IDM_TRAY_SMART1, sm1.c_str());
    AppendMenuW(menu, MF_STRING | (snap.currentMode == FanMode::Smart && snap.smartProfileIndex == 1 ? MF_CHECKED : 0),
                IDM_TRAY_SMART2, sm2.c_str());
    AppendMenuW(menu, MF_STRING | (snap.currentMode == FanMode::Manual ? MF_CHECKED : 0),
                IDM_TRAY_MANUAL, L"Manual Mode");

    HMENU quietMenu = CreatePopupMenu();
    AppendMenuW(quietMenu, MF_STRING | (snap.quietTimerRemainingSec > 0 ? 0 : MF_CHECKED), IDM_TRAY_QUIET_OFF, L"Off");
    AppendMenuW(quietMenu, MF_STRING, IDM_TRAY_QUIET_15, L"15 Minutes (Cap <= L3)");
    AppendMenuW(quietMenu, MF_STRING, IDM_TRAY_QUIET_30, L"30 Minutes (Cap <= L3)");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(quietMenu),
                snap.quietTimerRemainingSec > 0 ? L"Quiet Timer (Active)" : L"Quiet Timer");

    HMENU iconMenu = CreatePopupMenu();
    AppendMenuW(iconMenu, MF_STRING | (cfg.trayIconMode == 0 ? MF_CHECKED : 0), IDM_TRAY_ICON_MODE_0, L"Numeric Temperature");
    AppendMenuW(iconMenu, MF_STRING | (cfg.trayIconMode == 1 ? MF_CHECKED : 0), IDM_TRAY_ICON_MODE_1, L"Live RPM Gauge");
    AppendMenuW(iconMenu, MF_STRING | (cfg.trayIconMode == 2 ? MF_CHECKED : 0), IDM_TRAY_ICON_MODE_2, L"Dual Temp + Fan Level");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(iconMenu), L"Tray Icon Mode");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (!snap.isElevated) {
        AppendMenuW(menu, MF_STRING, IDM_TRAY_ELEVATE, L"Restart as Administrator (UAC)");
    }
    AppendMenuW(menu, MF_STRING, IDM_TRAY_REPROBE, L"Re-probe Hardware Transports");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_REPORT, L"Report my ThinkPad…");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_CALIBRATE,
                snap.calibrationActive ? L"Abort Fan Auto-Calibration" : L"Auto-Calibrate Fan RPMs");
    AppendMenuW(menu, MF_STRING | (cfg.startWithWindows ? MF_CHECKED : 0),
                IDM_TRAY_AUTOSTART, L"Auto-Start at Logon (No UAC)");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_WIZARD, L"Run setup again…");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_CHECK_UPDATES, L"Check for updates…");
    AppendMenuW(menu, MF_STRING | (snap.bluetoothSupported ? 0 : MF_GRAYED),
                IDM_TRAY_BLUETOOTH, snap.bluetoothSupported ? L"Toggle Bluetooth Radio" : L"Bluetooth Radio (Unavailable)");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXPORT_INI, L"Export TPFanControl.ini...");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_OPEN_DIR, L"Open App Folder");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXIT, L"End Program (Restore BIOS)");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(ownerHwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, ownerHwnd, nullptr);
    PostMessageW(ownerHwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

#endif

} // namespace tpfan
