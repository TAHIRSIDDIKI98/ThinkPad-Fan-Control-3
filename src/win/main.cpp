#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include "../core/EcDiagnostics.hpp"
#include "../core/EcMemoryMap.hpp"
#include "../core/FileLogger.hpp"
#include "../core/IniConfig.hpp"
#include "../core/ModelDatabase.hpp"
#include "../core/SmartCurveEngine.hpp"
#include "../core/ThermalFeatures.hpp"
#include "../core/UpdateCheck.hpp"
#include "../hal/DynamicEcPortTransport.hpp"
#include "../hal/VirtualEcTransport.hpp"
#include "../hal/WinAcpiWmiTransport.hpp"
#include "../../res/resource.h"
#include "AutoStart.hpp"
#include "ClassicDialogWindow.hpp"
#include "EcOwnership.hpp"
#include "MiniHudWindow.hpp"
#include "ModernConsoleWindow.hpp"
#include "SetupWizard.hpp"
#include "TrayIconHost.hpp"
#include "WatchdogProcess.hpp"
#include "WinSystemGuards.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "powrprof.lib")

namespace {

constexpr wchar_t kServiceName[] = L"TPFanCtrl3";
constexpr UINT_PTR kTimerCycleId = 1;
constexpr UINT_PTR kTimerIconId = 2;
constexpr UINT_PTR kTimerReIconId = 3;
// The watchdog restores BIOS 0x80 after 5 s without a heartbeat, so the pulse must be far
// more frequent than the user's Cycle setting (a Cycle=5 ini used to beat exactly at the
// timeout and killed its own watchdog). 1 s also proves the UI message pump is responsive.
constexpr UINT_PTR kTimerHeartbeatId = 4;
constexpr UINT kWatchdogHeartbeatIntervalMs = 1000;

const GUID kGuidLidSwitchStateChange = {
    0xba3e0f4d, 0xb817, 0x4094, {0xa2, 0xd1, 0xd5, 0x63, 0x79, 0xe6, 0xa0, 0xf3}
};

const GUID kGuidConsoleDisplayState = {
    0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}
};

std::atomic<tpfan::IEcTransport*> gCrashSafePhysicalTransport{nullptr};
std::atomic<int> gCrashFanCount{1};
std::atomic<bool> gBeepActive{false};
std::atomic<bool> gAppExiting{false};

// Raw, allocation-free emergency crash handler restoring 0x80 on all fans.
LONG WINAPI EmergencyCrashRestoreBiosHandler(EXCEPTION_POINTERS*) {
    if (auto* phys = gCrashSafePhysicalTransport.exchange(nullptr, std::memory_order_acq_rel)) {
        phys->WriteFanLevel(0, 0x80);
        if (gCrashFanCount.load(std::memory_order_acquire) >= 2) {
            phys->WriteFanLevel(1, 0x80);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

bool RestoreTransportBiosControl(const std::shared_ptr<tpfan::IEcTransport>& transport, int fanCount) {
    if (!transport) return false;
    if (auto ec = std::dynamic_pointer_cast<tpfan::DynamicEcPortTransport>(transport)) {
        return ec->RestoreBiosControl(fanCount);
    }
    bool ok = transport->WriteFanLevel(0, 0x80);
    if (fanCount >= 2) {
        ok = transport->WriteFanLevel(1, 0x80) && ok;
    }
    return ok;
}

std::string CurrentTimestampString() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d:%02d",
                  st.wMonth, st.wDay, st.wYear, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::string CurrentUtcIsoTimestamp() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::wstring CurrentReportFileStamp() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    wchar_t buf[32]{};
    swprintf_s(buf, L"%04u%02u%02u-%02u%02u",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return buf;
}

std::wstring GetExeDirectoryW() {
    wchar_t path[1024]{};
    const DWORD len = GetModuleFileNameW(nullptr, path, 1024);
    if (len == 0 || len >= 1024) return L".";
    std::wstring s(path, len);
    const size_t pos = s.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? s.substr(0, pos) : L".";
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string out(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 1) return {};
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

std::string LowerAscii(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool HasCliFlag(const std::wstring& args, wchar_t flag) {
    const wchar_t lower = static_cast<wchar_t>(std::towlower(flag));
    for (size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == L'-' || args[i] == L'/') {
            if (static_cast<wchar_t>(std::towlower(args[i + 1])) == lower) {
                const bool boundary = (i + 2 >= args.size() || std::iswspace(args[i + 2]));
                if (boundary) return true;
            }
        }
    }
    return false;
}

void QueryBiosEcWindowsMetadata(std::string& outBios, std::string& outEc, std::string& outWinBuild) {
    outBios.clear();
    outEc.clear();
    outWinBuild.clear();

    auto readRegStr = [](const wchar_t* subKey, const wchar_t* valueName) -> std::string {
        wchar_t buf[256]{};
        DWORD cb = sizeof(buf);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, subKey, valueName, RRF_RT_REG_SZ, nullptr, buf, &cb) == ERROR_SUCCESS) {
            return WideToUtf8(buf);
        }
        return {};
    };
    auto readRegDword = [](const wchar_t* subKey, const wchar_t* valueName, DWORD& outVal) -> bool {
        DWORD cb = sizeof(outVal);
        return RegGetValueW(HKEY_LOCAL_MACHINE, subKey, valueName, RRF_RT_REG_DWORD, nullptr, &outVal, &cb) == ERROR_SUCCESS;
    };

    outBios = readRegStr(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BIOSVersion");
    DWORD ecMaj = 0;
    DWORD ecMin = 0;
    if (readRegDword(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"ECFirmwareMajorVersion", ecMaj) &&
        readRegDword(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"ECFirmwareMinorVersion", ecMin) &&
        ecMaj != 255) {
        outEc = std::to_string(ecMaj) + "." + std::to_string(ecMin);
    }

    const std::string prod = readRegStr(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName");
    const std::string dispVer = readRegStr(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion");
    const std::string buildNum = readRegStr(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuildNumber");
    DWORD ubr = 0;
    const bool hasUbr = readRegDword(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", ubr);
    outWinBuild = (prod.empty() ? "Windows" : prod);
    if (!dispVer.empty()) outWinBuild += " " + dispVer;
    if (!buildNum.empty()) {
        outWinBuild += " (Build " + buildNum + (hasUbr ? ("." + std::to_string(ubr)) : "") + ")";
    }
}

std::string ReadFileUtf8(const std::wstring& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

bool WriteFileUtf8(const std::wstring& path, const std::string& content) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    return ofs.good();
}

bool AtomicWriteIniFile(const std::wstring& path, const std::string& content) {
    const std::wstring tmpPath = path + L".tmp";
    if (!WriteFileUtf8(tmpPath, content)) {
        return false;
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

bool CopyTextToClipboardW(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* ptr = GlobalLock(hMem);
    if (!ptr) {
        GlobalFree(hMem);
        CloseClipboard();
        return false;
    }
    memcpy(ptr, text.c_str(), bytes);
    GlobalUnlock(hMem);
    if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
        GlobalFree(hMem);
        CloseClipboard();
        return false;
    }
    CloseClipboard();
    return true;
}

std::string ReadClipboardTextUtf8(HWND owner) {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(owner)) return {};
    std::string out;
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    if (hData) {
        const auto* wstr = static_cast<const wchar_t*>(GlobalLock(hData));
        if (wstr) {
            out = WideToUtf8(std::wstring(wstr));
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    return out;
}

bool DetectAcPowerOnline() {
    SYSTEM_POWER_STATUS sps{};
    if (GetSystemPowerStatus(&sps)) {
        return sps.ACLineStatus != 0;
    }
    return true;
}

bool IsProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD retLen = sizeof(elev);
    const bool ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &retLen) != FALSE;
    CloseHandle(token);
    return ok && elev.TokenIsElevated != 0;
}

void ApplyProcessPriority(int prio) {
    DWORD cls = NORMAL_PRIORITY_CLASS;
    switch (prio) {
        case 0: cls = IDLE_PRIORITY_CLASS; break;
        case 1: cls = BELOW_NORMAL_PRIORITY_CLASS; break;
        case 2: cls = NORMAL_PRIORITY_CLASS; break;
        case 3: cls = ABOVE_NORMAL_PRIORITY_CLASS; break;
        case 4: cls = HIGH_PRIORITY_CLASS; break;
        case 5: cls = REALTIME_PRIORITY_CLASS; break;
        default: cls = NORMAL_PRIORITY_CLASS; break;
    }
    SetPriorityClass(GetCurrentProcess(), cls);
}

struct BeepParams {
    DWORD freq;
    DWORD dur;
};

DWORD WINAPI AsyncBeepProc(LPVOID param) {
    auto* p = static_cast<BeepParams*>(param);
    if (p) {
        if (!gAppExiting.load(std::memory_order_acquire)) {
            Beep(p->freq, p->dur);
        }
        delete p;
    }
    gBeepActive.store(false, std::memory_order_release);
    return 0;
}

void TriggerFanBeep(int freqHz, int durMs) {
    if (freqHz < 37 || durMs <= 0 || gAppExiting.load(std::memory_order_acquire)) return;
    if (gBeepActive.exchange(true, std::memory_order_acq_rel)) return;
    auto* params = new BeepParams{
        static_cast<DWORD>(std::clamp(freqHz, 37, 32767)),
        static_cast<DWORD>(std::clamp(durMs, 10, 1500))
    };
    HANDLE hThread = CreateThread(nullptr, 0, AsyncBeepProc, params, 0, nullptr);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        delete params;
        gBeepActive.store(false, std::memory_order_release);
    }
}

void QueryWindowsServiceState(bool& outInstalled, bool& outRunning) {
    outInstalled = false;
    outRunning = false;
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_QUERY_STATUS);
    if (svc) {
        outInstalled = true;
        SERVICE_STATUS_PROCESS ssp{};
        DWORD needed = 0;
        if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &needed)) {
            outRunning = (ssp.dwCurrentState == SERVICE_RUNNING || ssp.dwCurrentState == SERVICE_START_PENDING);
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
}

HANDLE AcquireSingleInstanceMutex(bool& outAlreadyRunning) {
    outAlreadyRunning = false;
    HANDLE h = CreateMutexW(nullptr, FALSE, L"Global\\TPFanControlMutex01");
    DWORD err = GetLastError();
    if (!h && err == ERROR_ACCESS_DENIED) {
        h = CreateMutexW(nullptr, FALSE, L"Local\\TPFanControlMutex01");
        err = GetLastError();
    }
    if (!h) {
        outAlreadyRunning = (err == ERROR_ALREADY_EXISTS);
        return nullptr;
    }
    if (err == ERROR_ALREADY_EXISTS) {
        outAlreadyRunning = true;
        CloseHandle(h);
        return nullptr;
    }
    return h;
}

void FocusExistingAppWindow() {
    static constexpr const wchar_t* kClasses[] = {
        L"TPFanCtrl3ModernWnd", L"TPFanCtrl3ClassicWnd", L"TPFanCtrl3MiniHudWnd"
    };
    for (const wchar_t* cls : kClasses) {
        HWND hw = FindWindowW(cls, nullptr);
        if (hw) {
            if (IsIconic(hw) || !IsWindowVisible(hw)) {
                ShowWindow(hw, SW_RESTORE);
            }
            SetForegroundWindow(hw);
            return;
        }
    }
}

void EmitDebugTrace(tpfan::FileLogger* logger, const std::string& msg) {
    if (!logger || !logger->DebugMode()) return;
    const std::string ts = CurrentTimestampString();
    logger->AppendDebugLine(ts, msg);
    OutputDebugStringW((L"[TPFanCtrl3] " + Utf8ToWide(msg) + L"\n").c_str());
}

void FlushEngineLogsToDisk(tpfan::SmartCurveEngine& engine, tpfan::FileLogger& logger, const tpfan::AppConfig& cfg) {
    const auto logLines = engine.ConsumePendingFileLogs();
    if (!logLines.empty()) {
        logger.AppendLogLines(logLines, cfg.log2File);
    }
    const auto csvRows = engine.ConsumePendingCsvRows();
    if (!csvRows.empty()) {
        logger.AppendCsvRows(csvRows, cfg.log2Csv, cfg.fahrenheit);
    }
}

std::shared_ptr<tpfan::IEcTransport> CreateBestTransportForConfig(
    const tpfan::AppConfig& config,
    const tpfan::ThinkPadModelProfile& model,
    tpfan::FileLogger& logger) {
    std::shared_ptr<tpfan::IEcTransport> out;
    if ((config.transportPreference == tpfan::TransportTier::Auto ||
         config.transportPreference == tpfan::TransportTier::DirectEc) &&
        model.ecPortType != tpfan::EcPortType::WmiAcpiOnly) {
        auto ec = std::make_shared<tpfan::DynamicEcPortTransport>(model);
        ec->SetUseTwr(config.useTwr);
        ec->SetDebugSink([&logger](const std::string& msg) {
            EmitDebugTrace(&logger, msg);
        });
        if (ec->Initialize()) {
            out = ec;
        } else {
            EmitDebugTrace(&logger, "Direct EC init failed: " + ec->LastErrorDetail());
        }
    }
    if (!out && config.transportPreference != tpfan::TransportTier::VirtualDryRun) {
        auto wmi = std::make_shared<tpfan::WinAcpiWmiTransport>(model);
        if (wmi->Initialize()) {
            out = wmi;
            EmitDebugTrace(&logger, "Using Tier 1 Native Windows WMI/ACPI transport.");
        } else {
            EmitDebugTrace(&logger, "WMI/ACPI init failed: " + wmi->LastErrorDetail());
        }
    }
    if (!out) {
        auto virt = std::make_shared<tpfan::VirtualEcTransport>(model);
        virt->Initialize();
        out = virt;
        EmitDebugTrace(&logger, "Using Tier 3 Virtual EC dry-run transport.");
    }
    return out;
}

void SyncEngineSecurityMetadata(
    tpfan::SmartCurveEngine& engine,
    const tpfan::ThinkPadModelProfile& model,
    const std::shared_ptr<tpfan::IEcTransport>& transport,
    const tpfan::AppConfig& config,
    const tpfan::EcOwnershipGuard& ownerGuard) {
    engine.SetModelVerification(model.verified, model.evidence);

    const auto map = tpfan::GetMemoryMapForProfile(model);
    std::string layoutStr = tpfan::LayoutLabel(map.layout);
    if (map.layout == tpfan::EcLayout::Classic) layoutStr += " (0x2F/0x84)";
    else if (map.layout == tpfan::EcLayout::NonStandard) layoutStr += " (0x93/0x95)";
    engine.SetEcLayoutLabel(layoutStr);

    if (auto ec = std::dynamic_pointer_cast<tpfan::DynamicEcPortTransport>(transport)) {
        engine.SetPawnIoVersion(ec->PawnIoVersionString());
    } else {
        engine.SetPawnIoVersion("not installed");
    }

    const bool modelWritable = model.verified || config.allowUnverifiedWrites;
    engine.SetControlOwner(ownerGuard.OwnerLabel());
    engine.SetWritePermission(ownerGuard.OwnsEc() && modelWritable);
}

void InitTransportAndEngine(
    bool debugMode,
    tpfan::HostHardwareInfo& outHwInfo,
    tpfan::AppConfig& outConfig,
    tpfan::ThinkPadModelProfile& outModel,
    std::shared_ptr<tpfan::IEcTransport>& outTransport,
    std::unique_ptr<tpfan::SmartCurveEngine>& outEngine,
    tpfan::FileLogger& logger,
    bool& outHadIniOnDisk,
    bool& outHadAllowUnverifiedKey) {
    logger.SetDirectory(WideToUtf8(GetExeDirectoryW()));
    logger.SetDebugMode(debugMode);

    outHwInfo = tpfan::WinAcpiWmiTransport::DetectHostHardware();
    const auto& detectedModel = tpfan::ModelDatabase::DetectFromSmbios(
        outHwInfo.smbiosVersion, outHwInfo.systemSku, outHwInfo.cpuArch);

    EmitDebugTrace(&logger, "Detected SMBIOS='" + outHwInfo.smbiosVersion + "' SKU='" +
                            tpfan::RedactSerial(outHwInfo.systemSku) +
                            "' CPU='" + outHwInfo.cpuBrand + "' -> Profile='" + detectedModel.id + "'");

    const std::wstring iniPath = GetExeDirectoryW() + L"\\TPFanControl.ini";
    outHadIniOnDisk = (GetFileAttributesW(iniPath.c_str()) != INVALID_FILE_ATTRIBUTES);
    const std::string iniContents = ReadFileUtf8(iniPath);
    outHadAllowUnverifiedKey = !iniContents.empty() && (iniContents.find("AllowUnverifiedWrites") != std::string::npos);

    if (!iniContents.empty()) {
        outConfig = tpfan::IniConfig::Parse(iniContents);
        if (const auto* found = tpfan::ModelDatabase::FindById(outConfig.modelProfileId)) {
            outModel = *found;
        } else {
            outModel = detectedModel;
        }
    } else {
        outConfig = tpfan::IniConfig::CreateDefault();
        outModel = detectedModel;
        tpfan::ModelDatabase::ApplyModelPreset(outConfig, outModel, tpfan::ThermalProfileKind::Balanced);
    }

    outTransport = CreateBestTransportForConfig(outConfig, outModel, logger);
    outEngine = std::make_unique<tpfan::SmartCurveEngine>(outConfig, outTransport);
    outEngine->SetFanCount(outModel.fanCount);
}

// =============================================================================
// SESSION-0 HEADLESS WINDOWS SERVICE RUNTIME (-s)
// =============================================================================
struct ServiceGlobals {
    SERVICE_STATUS_HANDLE statusHandle = nullptr;
    SERVICE_STATUS status{};
    DWORD checkPoint = 1;
    std::mutex statusMutex;
    HANDLE stopEvent = nullptr;
    bool debugMode = false;
    bool suspended = false;
    std::mutex runtimeMutex;
    tpfan::FileLogger* logger = nullptr;
    tpfan::AppConfig* config = nullptr;
    tpfan::ThinkPadModelProfile* model = nullptr;
    std::shared_ptr<tpfan::IEcTransport>* transport = nullptr;
    tpfan::SmartCurveEngine* engine = nullptr;
    tpfan::EcOwnershipGuard* ownership = nullptr;
    tpfan::WatchdogController* watchdog = nullptr;
} gSvc;

void ReportServiceState(DWORD currentState, DWORD exitCode, DWORD waitHintMs) {
    std::lock_guard<std::mutex> lock(gSvc.statusMutex);
    gSvc.status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    gSvc.status.dwCurrentState = currentState;
    gSvc.status.dwWin32ExitCode = exitCode;
    gSvc.status.dwWaitHint = waitHintMs;
    gSvc.status.dwControlsAccepted = (currentState == SERVICE_START_PENDING)
        ? 0
        : (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_POWEREVENT);
    gSvc.status.dwCheckPoint = (currentState == SERVICE_RUNNING || currentState == SERVICE_STOPPED)
        ? 0
        : gSvc.checkPoint++;
    if (gSvc.statusHandle) {
        SetServiceStatus(gSvc.statusHandle, &gSvc.status);
    }
}

DWORD WINAPI ServiceCtrlHandlerEx(DWORD control, DWORD eventType, void* /*eventData*/, void* /*context*/) {
    switch (control) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            ReportServiceState(SERVICE_STOP_PENDING, NO_ERROR, 3000);
            if (gSvc.stopEvent) SetEvent(gSvc.stopEvent);
            return NO_ERROR;
        case SERVICE_CONTROL_POWEREVENT:
            if (eventType == PBT_APMSUSPEND) {
                std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
                gSvc.suspended = true;
                if (gSvc.transport && *gSvc.transport) {
                    const int fc = gSvc.model ? gSvc.model->fanCount : 1;
                    RestoreTransportBiosControl(*gSvc.transport, fc);
                }
                EmitDebugTrace(gSvc.logger, "Service received PBT_APMSUSPEND -> restored BIOS (0x80) control.");
                if (gSvc.engine && gSvc.logger && gSvc.config) {
                    FlushEngineLogsToDisk(*gSvc.engine, *gSvc.logger, *gSvc.config);
                }
            } else if (eventType == PBT_APMRESUMEAUTOMATIC || eventType == PBT_APMRESUMESUSPEND) {
                std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
                gSvc.suspended = false;
                if (gSvc.engine) {
                    gSvc.engine->SetMode(gSvc.engine->Snapshot().currentMode);
                    if (gSvc.model && gSvc.config &&
                        gSvc.engine->SetPowerSource(DetectAcPowerOnline(), *gSvc.model)) {
                        *gSvc.config = gSvc.engine->Config();
                    }
                    gSvc.engine->StepCycle(CurrentTimestampString());
                    if (gSvc.logger && gSvc.config) {
                        FlushEngineLogsToDisk(*gSvc.engine, *gSvc.logger, *gSvc.config);
                    }
                }
                EmitDebugTrace(gSvc.logger, "Service resumed from suspend -> re-synchronizing thermal curve.");
            } else if (eventType == PBT_APMPOWERSTATUSCHANGE) {
                std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
                if (gSvc.engine && gSvc.model && gSvc.config) {
                    const bool onAc = DetectAcPowerOnline();
                    if (gSvc.engine->SetPowerSource(onAc, *gSvc.model)) {
                        *gSvc.config = gSvc.engine->Config();
                        EmitDebugTrace(gSvc.logger, std::string("Service power source changed -> ") + (onAc ? "AC" : "Battery"));
                    }
                }
            }
            return NO_ERROR;
        case SERVICE_CONTROL_INTERROGATE: {
            std::lock_guard<std::mutex> lock(gSvc.statusMutex);
            if (gSvc.statusHandle) {
                SetServiceStatus(gSvc.statusHandle, &gSvc.status);
            }
            return NO_ERROR;
        }
        default:
            return ERROR_CALL_NOT_IMPLEMENTED;
    }
}

void WINAPI ServiceMain(DWORD /*argc*/, LPWSTR* /*argv*/) {
    gSvc.statusHandle = RegisterServiceCtrlHandlerExW(kServiceName, ServiceCtrlHandlerEx, nullptr);
    if (!gSvc.statusHandle) return;

    ReportServiceState(SERVICE_START_PENDING, NO_ERROR, 3000);
    SetCurrentDirectoryW(GetExeDirectoryW().c_str());

    gSvc.stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!gSvc.stopEvent) {
        ReportServiceState(SERVICE_STOPPED, GetLastError(), 0);
        return;
    }

    tpfan::FileLogger logger(WideToUtf8(GetExeDirectoryW()));
    tpfan::HostHardwareInfo hwInfo;
    tpfan::AppConfig config;
    tpfan::ThinkPadModelProfile model;
    std::shared_ptr<tpfan::IEcTransport> transport;
    std::unique_ptr<tpfan::SmartCurveEngine> engine;
    bool hadIni = false;
    bool hadUnverifiedKey = false;

    tpfan::EcOwnershipGuard ownership;
    const bool ownsEc = ownership.TryAcquire("SERVICE");

    InitTransportAndEngine(gSvc.debugMode, hwInfo, config, model, transport, engine, logger, hadIni, hadUnverifiedKey);
    SyncEngineSecurityMetadata(*engine, model, transport, config, ownership);

    if (!ownsEc) {
        EmitDebugTrace(&logger, "EC owned by desktop instance; running read-only");
    }

    tpfan::WatchdogController watchdog;
    const bool needWd = ownsEc && transport && (transport->Tier() == tpfan::TransportTier::DirectEc);
    if (needWd) {
        watchdog.Start(model.fanCount, model.id, true);
    }
    engine->SetRequireWatchdogForDirectEc(needWd);
    engine->SetWatchdogAlive(watchdog.IsAlive());

    gCrashFanCount.store(model.fanCount, std::memory_order_release);
    gCrashSafePhysicalTransport.store(transport.get(), std::memory_order_release);
    SetUnhandledExceptionFilter(EmergencyCrashRestoreBiosHandler);
    if (engine->SetPowerSource(DetectAcPowerOnline(), model)) {
        config = engine->Config();
    }
    {
        std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
        gSvc.logger = &logger;
        gSvc.config = &config;
        gSvc.model = &model;
        gSvc.transport = &transport;
        gSvc.engine = engine.get();
        gSvc.ownership = &ownership;
        gSvc.watchdog = &watchdog;
    }
    EmitDebugTrace(&logger, "Windows Service started in Session 0.");

    ReportServiceState(SERVICE_RUNNING, NO_ERROR, 0);

    const DWORD cycleMs = static_cast<DWORD>(std::clamp(config.cycleSeconds, 1, 60)) * 1000;
    while (true) {
        {
            std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
            if (!gSvc.suspended) {
                if (!ownership.OwnsEc() && ownership.TryAcquire("SERVICE")) {
                    SyncEngineSecurityMetadata(*engine, model, transport, config, ownership);
                    if (transport && transport->Tier() == tpfan::TransportTier::DirectEc) {
                        watchdog.Start(model.fanCount, model.id, true);
                        engine->SetRequireWatchdogForDirectEc(true);
                    }
                    EmitDebugTrace(&logger, "Service acquired EC ownership.");
                }
                if (watchdog.IsAlive()) {
                    watchdog.Pulse();
                }
                engine->SetWatchdogAlive(watchdog.IsAlive());
                engine->StepCycle(CurrentTimestampString());
                FlushEngineLogsToDisk(*engine, logger, config);
            }
        }

        const DWORD waitRes = WaitForSingleObject(gSvc.stopEvent, cycleMs);
        if (waitRes == WAIT_OBJECT_0) {
            break;
        }
    }

    {
        std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
        EmitDebugTrace(&logger, "Windows Service stopping -> restoring BIOS (0x80) control.");
        gCrashSafePhysicalTransport.store(nullptr, std::memory_order_release);
        if (transport) {
            RestoreTransportBiosControl(transport, model.fanCount);
            transport->Shutdown();
        }
        watchdog.StopCleanly();
        ownership.Release();
        FlushEngineLogsToDisk(*engine, logger, config);
        gSvc.logger = nullptr;
        gSvc.config = nullptr;
        gSvc.model = nullptr;
        gSvc.transport = nullptr;
        gSvc.engine = nullptr;
        gSvc.ownership = nullptr;
        gSvc.watchdog = nullptr;
    }

    CloseHandle(gSvc.stopEvent);
    gSvc.stopEvent = nullptr;
    ReportServiceState(SERVICE_STOPPED, NO_ERROR, 0);
}

int InstallWindowsService(bool quiet, HWND owner = nullptr) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) {
        const DWORD err = GetLastError();
        if (!quiet) MessageBoxW(owner, L"Administrator rights required to install or update the Windows service.", L"TPFanCtrl3", MB_ICONERROR);
        return static_cast<int>(err);
    }
    wchar_t exePath[1024]{};
    const DWORD exeLen = GetModuleFileNameW(nullptr, exePath, 1024);
    if (exeLen == 0 || exeLen >= 1024) {
        CloseServiceHandle(scm);
        return ERROR_FILENAME_EXCED_RANGE;
    }
    std::wstring cmd = std::wstring(L"\"") + std::wstring(exePath, exeLen) + L"\" -s";
    SC_HANDLE svc = CreateServiceW(
        scm, kServiceName, L"TPFanCtrl3 ThinkPad Fan Control",
        SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS,
        SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, cmd.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);
    DWORD resErr = svc ? 0 : GetLastError();
    if (!svc && resErr == ERROR_SERVICE_EXISTS) {
        svc = OpenServiceW(scm, kServiceName, SERVICE_CHANGE_CONFIG);
        if (svc) {
            if (ChangeServiceConfigW(
                    svc, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
                    cmd.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr,
                    L"TPFanCtrl3 ThinkPad Fan Control")) {
                resErr = 0;
            } else {
                resErr = GetLastError();
            }
        } else {
            resErr = GetLastError();
        }
    }
    if (svc) {
        wchar_t descText[] = L"Monitors ThinkPad thermal sensors and regulates cooling fans via embedded controller.";
        SERVICE_DESCRIPTIONW desc{};
        desc.lpDescription = descText;
        ChangeServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, &desc);
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return static_cast<int>(resErr);
}

int StartWindowsService(HWND owner = nullptr) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        const DWORD err = GetLastError();
        if (owner) MessageBoxW(owner, L"Administrator rights required to start the Windows service.", L"TPFanCtrl3", MB_ICONERROR);
        return static_cast<int>(err);
    }
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_START | SERVICE_QUERY_STATUS);
    DWORD resErr = 0;
    if (!svc) {
        resErr = GetLastError();
        if (owner) MessageBoxW(owner, L"TPFanCtrl3 service is not installed or access was denied.", L"TPFanCtrl3", MB_ICONWARNING);
    } else {
        if (!StartServiceW(svc, 0, nullptr)) {
            resErr = GetLastError();
            if (resErr == ERROR_SERVICE_ALREADY_RUNNING) resErr = 0;
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return static_cast<int>(resErr);
}

int StopWindowsService(HWND owner = nullptr) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        const DWORD err = GetLastError();
        if (owner) MessageBoxW(owner, L"Administrator rights required to stop the Windows service.", L"TPFanCtrl3", MB_ICONERROR);
        return static_cast<int>(err);
    }
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_STOP | SERVICE_QUERY_STATUS);
    DWORD resErr = 0;
    if (!svc) {
        resErr = GetLastError();
        if (owner) MessageBoxW(owner, L"TPFanCtrl3 service could not be opened.", L"TPFanCtrl3", MB_ICONWARNING);
    } else {
        SERVICE_STATUS st{};
        if (!ControlService(svc, SERVICE_CONTROL_STOP, &st)) {
            resErr = GetLastError();
            if (resErr == ERROR_SERVICE_NOT_ACTIVE) resErr = 0;
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return static_cast<int>(resErr);
}

int UninstallWindowsService(bool quiet, HWND owner = nullptr) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) {
        const DWORD err = GetLastError();
        if (!quiet) MessageBoxW(owner, L"Administrator rights required to uninstall service.", L"TPFanCtrl3", MB_ICONERROR);
        return static_cast<int>(err);
    }
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, DELETE | SERVICE_STOP | SERVICE_QUERY_STATUS);
    DWORD resErr = 0;
    if (!svc) {
        resErr = GetLastError();
        if (resErr == ERROR_SERVICE_DOES_NOT_EXIST) resErr = 0;
    } else {
        SERVICE_STATUS st{};
        ControlService(svc, SERVICE_CONTROL_STOP, &st);
        if (!DeleteService(svc)) {
            resErr = GetLastError();
            if (resErr == ERROR_SERVICE_MARKED_FOR_DELETE) resErr = 0;
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return static_cast<int>(resErr);
}

void WriteStdoutBestEffort(const std::string& text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!hOut || hOut == INVALID_HANDLE_VALUE) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        }
    }
    if (hOut && hOut != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        std::string line = text;
        if (line.empty() || line.back() != '\n') line.push_back('\n');
        WriteFile(hOut, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    }
}

struct AsyncUpdateResult {
    bool interactive = false;
    bool ok = false;
    tpfan::ReleaseInfo info;
    std::string error;
};

// =============================================================================
// DESKTOP TRAY & DIRECT2D CONSOLE RUNTIME
// =============================================================================
struct AppRuntime {
    HINSTANCE hInstance = nullptr;
    HWND msgHostHwnd = nullptr;
    HPOWERNOTIFY lidNotify = nullptr;
    HANDLE singleMutex = nullptr;
    UINT taskbarCreatedMsg = 0;

    tpfan::FileLogger logger{"."};
    tpfan::HostHardwareInfo hwInfo;
    tpfan::AppConfig config;
    tpfan::ThinkPadModelProfile model;
    std::shared_ptr<tpfan::IEcTransport> transport;
    std::shared_ptr<tpfan::IEcTransport> realTransport;
    std::shared_ptr<tpfan::VirtualEcTransport> sandboxTransport;
    std::unique_ptr<tpfan::SmartCurveEngine> engine;
    tpfan::EcOwnershipGuard ecOwnership;
    tpfan::WatchdogController watchdog;
    tpfan::ModernStandbyMonitor standbyMonitor;
    tpfan::ControlPipeServer pipeServer;
    tpfan::TrayIconHost tray;
    tpfan::ModernConsoleWindow modernWnd;
    tpfan::ClassicDialogWindow classicWnd;
    tpfan::MiniHudWindow miniHudWnd;
    tpfan::UiStyle lastFullUiStyle_ = tpfan::UiStyle::ModernDark;
    bool windowVisible = true;
    bool suspended = false;
    bool displayOffStandby = false;
    bool hotkeysRegistered = false;
    bool shutdownDone = false;

    bool hasPrevTelemetry = false;
    bool prevEmergency = false;
    int prevFan1Ctrl = -1;
    int prevReadErrors = 0;

    // W9.1 Per-App auto profile tracking
    bool appRuleActive = false;
    std::string activeRuleName;
    tpfan::FanMode preRuleMode = tpfan::FanMode::Smart;
    tpfan::ThermalProfileKind preRuleProfile = tpfan::ThermalProfileKind::Balanced;
    int appRuleTick = 0;

    std::shared_ptr<std::atomic<bool>> aliveFlag = std::make_shared<std::atomic<bool>>(true);
    std::atomic<bool> updateCheckInFlight{false};

    bool configDirty = true;
    tpfan::ValidationReport cachedValidation;
    std::string cachedIniText;
    void MarkConfigDirty() { configDirty = true; }

    ~AppRuntime() {
        aliveFlag->store(false, std::memory_order_release);
        SafeShutdown();
        if (msgHostHwnd) {
            DestroyWindow(msgHostHwnd);
            msgHostHwnd = nullptr;
        }
        if (singleMutex) {
            CloseHandle(singleMutex);
            singleMutex = nullptr;
        }
    }

    HWND ActiveUiHwnd() const {
        if (config.uiStyle == tpfan::UiStyle::ClassicDialog) return classicWnd.Hwnd();
        if (config.uiStyle == tpfan::UiStyle::MiniHud) return miniHudWnd.Hwnd();
        return modernWnd.Hwnd();
    }

    void ApplyHotkeysFromConfig() {
        if (!msgHostHwnd) return;
        if (hotkeysRegistered) {
            for (int hk = 1; hk <= 5; ++hk) {
                UnregisterHotKey(msgHostHwnd, hk);
            }
            hotkeysRegistered = false;
        }
        if (config.hotkeys) {
            bool anyReg = false;
            auto regParsed = [&](int id, const std::string& spec, UINT defMod, UINT defVk) {
                const auto parsed = tpfan::ParseHotkeySpec(spec);
                UINT mod = defMod;
                UINT vk = defVk;
                if (parsed.valid) {
                    mod = 0;
                    if (parsed.ctrl) mod |= MOD_CONTROL;
                    if (parsed.alt) mod |= MOD_ALT;
                    if (parsed.shift) mod |= MOD_SHIFT;
                    if (parsed.win) mod |= MOD_WIN;
                    vk = parsed.vkCode;
                }
                if (RegisterHotKey(msgHostHwnd, id, mod | MOD_NOREPEAT, vk)) {
                    anyReg = true;
                }
            };
            regParsed(1, config.hotkeyBios, MOD_CONTROL | MOD_ALT, 'B');
            regParsed(2, config.hotkeySmart, MOD_CONTROL | MOD_ALT, 'S');
            regParsed(3, config.hotkeyManual, MOD_CONTROL | MOD_ALT, 'M');
            regParsed(4, config.hotkeyHud, MOD_CONTROL | MOD_ALT, 'H');
            regParsed(5, config.hotkeyQuiet, MOD_CONTROL | MOD_ALT, 'Q');
            hotkeysRegistered = anyReg;
        }
    }

    void RefreshHostStatus() {
        bool svcInstalled = false;
        bool svcRunning = false;
        QueryWindowsServiceState(svcInstalled, svcRunning);
        if (engine) {
            engine->SetHostStatus(IsProcessElevated(), svcInstalled, svcRunning);
        }
    }

    void RefreshWatchdogAndSecurityState() {
        if (!engine) return;
        SyncEngineSecurityMetadata(*engine, model, transport, config, ecOwnership);
        const bool isDirect = transport && (transport->Tier() == tpfan::TransportTier::DirectEc) && ecOwnership.OwnsEc();
        if (isDirect) {
            if (!watchdog.IsAlive()) {
                watchdog.Start(model.fanCount, model.id, false);
            }
            engine->SetRequireWatchdogForDirectEc(true);
            engine->SetWatchdogAlive(watchdog.IsAlive());
        } else {
            if (watchdog.IsAlive()) {
                watchdog.StopCleanly();
            }
            engine->SetRequireWatchdogForDirectEc(false);
            engine->SetWatchdogAlive(false);
        }
    }

    void RefreshStandbyAndConflicts() {
        if (!engine) return;
        const std::string conflicts = tpfan::ScanThermalServiceConflicts();
        engine->SetModernStandbyStatus(standbyMonitor.IsAttached(), conflicts);
    }

    void ApplyTimersFromConfig() {
        if (!msgHostHwnd) return;
        SetTimer(msgHostHwnd, kTimerCycleId,
                 static_cast<UINT>(std::clamp(config.cycleSeconds, 1, 60) * 1000), nullptr);
        SetTimer(msgHostHwnd, kTimerIconId,
                 static_cast<UINT>(std::clamp(config.iconCycleSeconds, 1, 60) * 1000), nullptr);
        SetTimer(msgHostHwnd, kTimerHeartbeatId, kWatchdogHeartbeatIntervalMs, nullptr);
        if (config.reIcCycleSeconds > 0) {
            SetTimer(msgHostHwnd, kTimerReIconId,
                     static_cast<UINT>(std::clamp(config.reIcCycleSeconds, 10, 86400) * 1000), nullptr);
        } else {
            KillTimer(msgHostHwnd, kTimerReIconId);
        }
    }

    void SyncUseTwrSetting() {
        if (auto ec = std::dynamic_pointer_cast<tpfan::DynamicEcPortTransport>(realTransport)) {
            ec->SetUseTwr(config.useTwr);
        }
    }

    void ApplyStayOnTopToWindows() {
        modernWnd.SetStayOnTop(config.stayOnTop);
        classicWnd.SetStayOnTop(config.stayOnTop);
        miniHudWnd.SetStayOnTop(config.stayOnTop);
    }

    void ApplyStayOnTop(bool stayOnTop) {
        config.stayOnTop = stayOnTop;
        ApplyStayOnTopToWindows();
        if (engine) engine->UpdateConfig(config);
        AutoSaveIni();
        SyncAllViews();
    }

    void CheckAlertsAndBeep() {
        if (!engine) return;
        const auto& snap = engine->Snapshot();
        if (hasPrevTelemetry) {
            if (config.fanBeep[0] > 0 && config.fanBeep[1] > 0) {
                if ((snap.emergencyActive && !prevEmergency) || (snap.fan1Ctrl != prevFan1Ctrl)) {
                    TriggerFanBeep(config.fanBeep[0], config.fanBeep[1]);
                }
            }
            if (!config.noBallons) {
                if (snap.emergencyActive && !prevEmergency) {
                    tray.ShowBalloon(
                        L"TPFanCtrl3 Emergency Protocol",
                        Utf8ToWide(snap.emergencyReason.empty() ? "Thermal or fan hardware fault detected." : snap.emergencyReason),
                        NIIF_ERROR);
                } else if (snap.readErrorCount >= config.maxReadErrors && prevReadErrors < config.maxReadErrors) {
                    tray.ShowBalloon(
                        L"TPFanCtrl3 EC Bus Warning",
                        L"Consecutive EC read errors exceeded threshold; BIOS fan control restored.",
                        NIIF_WARNING);
                }
            }
        }
        hasPrevTelemetry = true;
        prevEmergency = snap.emergencyActive;
        prevFan1Ctrl = snap.fan1Ctrl;
        prevReadErrors = snap.readErrorCount;
    }

    void AutoSaveIni() {
        const std::wstring iniPath = GetExeDirectoryW() + L"\\TPFanControl.ini";
        const std::string content = tpfan::IniConfig::Serialize(config, &model);
        cachedIniText = content;
        cachedValidation = tpfan::IniConfig::Validate(config, &model);
        configDirty = false;
        if (AtomicWriteIniFile(iniPath, content)) {
            if (engine) {
                engine->SetLastSavedIniTime(CurrentTimestampString());
            }
        }
    }

    void SyncAllViews() {
        if (!engine) return;
        FlushEngineLogsToDisk(*engine, logger, config);
        RefreshHostStatus();
        CheckAlertsAndBeep();
        const auto& snap = engine->Snapshot();
        if (configDirty || cachedIniText.empty()) {
            cachedValidation = tpfan::IniConfig::Validate(config, &model);
            cachedIniText = tpfan::IniConfig::Serialize(config, &model);
            configDirty = false;
        }

        modernWnd.SyncFromState(snap, config, model, cachedValidation, cachedIniText);
        classicWnd.SyncFromState(snap, config, model);
        miniHudWnd.SyncFromState(snap, config, model);
        tray.Update(snap, config, model.maxSafeRpm1);
    }

    void ApplyVisibility() {
        if (!windowVisible) {
            modernWnd.Show(false);
            classicWnd.Show(false);
            miniHudWnd.Show(false);
            return;
        }
        const bool showClassic = (config.uiStyle == tpfan::UiStyle::ClassicDialog);
        const bool showMini = (config.uiStyle == tpfan::UiStyle::MiniHud);
        modernWnd.Show(!showClassic && !showMini);
        classicWnd.Show(showClassic);
        miniHudWnd.Show(showMini);
    }

    void OpenAppFolder() {
        ShellExecuteW(ActiveUiHwnd(), L"explore", GetExeDirectoryW().c_str(), nullptr, nullptr, SW_SHOW);
    }

    void EvaluatePerAppProcessRules() {
        if (!engine || config.appRules.empty()) {
            if (appRuleActive) {
                appRuleActive = false;
                activeRuleName.clear();
                engine->SetActiveProcessRule("");
            }
            return;
        }
        if (engine->Snapshot().calibrationActive) return;

        // Throttle Toolhelp snapshots to every >= ~10 s
        ++appRuleTick;
        const int intervalCycles = std::max(1, 10 / std::max(1, config.cycleSeconds));
        if (appRuleTick < intervalCycles) return;
        appRuleTick = 0;

        const auto parsedRules = tpfan::ParseProcessRules(config.appRules);
        if (parsedRules.empty()) return;

        const auto running = tpfan::EnumerateRunningProcessNamesLower();
        std::string matchedExe;
        std::string matchedAction;
        for (const auto& r : parsedRules) {
            for (const auto& proc : running) {
                if (proc == r.exeNameLower) {
                    matchedExe = r.exeNameLower;
                    matchedAction = r.targetAction;
                    break;
                }
            }
            if (!matchedAction.empty()) break;
        }

        if (!matchedAction.empty()) {
            const std::string label = matchedExe + " -> " + matchedAction;
            if (!appRuleActive || activeRuleName != label) {
                if (!appRuleActive) {
                    preRuleMode = engine->Snapshot().currentMode;
                    preRuleProfile = config.thermalProfile;
                }
                appRuleActive = true;
                activeRuleName = label;
                if (matchedAction == "whisper") {
                    tpfan::ModelDatabase::SwitchThermalProfile(config, model, tpfan::ThermalProfileKind::Whisper);
                    MarkConfigDirty();
                    engine->UpdateConfig(config);
                    engine->SetMode(tpfan::FanMode::Smart);
                    engine->SetSmartProfile(0);
                } else if (matchedAction == "balanced") {
                    tpfan::ModelDatabase::SwitchThermalProfile(config, model, tpfan::ThermalProfileKind::Balanced);
                    MarkConfigDirty();
                    engine->UpdateConfig(config);
                    engine->SetMode(tpfan::FanMode::Smart);
                    engine->SetSmartProfile(0);
                } else if (matchedAction == "performance") {
                    tpfan::ModelDatabase::SwitchThermalProfile(config, model, tpfan::ThermalProfileKind::Performance);
                    MarkConfigDirty();
                    engine->UpdateConfig(config);
                    engine->SetMode(tpfan::FanMode::Smart);
                    engine->SetSmartProfile(0);
                } else if (matchedAction == "bios") {
                    engine->SetMode(tpfan::FanMode::Bios);
                } else if (matchedAction == "smart") {
                    engine->SetMode(tpfan::FanMode::Smart);
                } else if (matchedAction == "manual") {
                    engine->SetMode(tpfan::FanMode::Manual);
                }
                engine->SetActiveProcessRule(label);
            }
        } else if (appRuleActive) {
            appRuleActive = false;
            activeRuleName.clear();
            tpfan::ModelDatabase::SwitchThermalProfile(config, model, preRuleProfile);
            MarkConfigDirty();
            engine->UpdateConfig(config);
            engine->SetMode(preRuleMode);
            engine->SetActiveProcessRule("");
        }
    }

    void RunEcDiagnosticsReportFlow() {
        HWND owner = ActiveUiHwnd() ? ActiveUiHwnd() : msgHostHwnd;
        const int proceed = MessageBoxW(
            owner,
            L"TPFanCtrl3 will read EC thermal/fan registers and generate a text diagnostic file next to TPFanCtrl3.exe.\n\n"
            L"SKU/serial values are redacted after 4 characters and no personal filenames or IP addresses are collected.\n\n"
            L"Proceed with read-only EC probe?",
            L"Report My ThinkPad — EC Diagnostics",
            MB_YESNO | MB_ICONQUESTION);
        if (proceed != IDYES) return;

        tpfan::EcReportInput in;
        in.appVersion = tpfan::kAppVersion;
        in.modelId = model.id;
        in.modelName = model.modelName;
        in.smbios = hwInfo.smbiosVersion;
        in.sku = tpfan::RedactSerial(hwInfo.systemSku);
        in.cpu = hwInfo.cpuBrand;
        QueryBiosEcWindowsMetadata(in.biosVersion, in.ecVersion, in.windowsBuild);
        in.generatedUtc = CurrentUtcIsoTimestamp();
        in.sensorNames = config.sensorNames;

        if (auto ec = std::dynamic_pointer_cast<tpfan::DynamicEcPortTransport>(realTransport)) {
            in.pawnioVersion = ec->PawnIoVersionString();
            in.transportLabel = ec->Name();
            in.sample.ctrlPort = ec->ActualCtrlPort();
            in.sample.dataPort = ec->ActualDataPort();

            std::array<uint8_t, 256> tmp{};
            bool allZero = true;
            tpfan::EcRawState raw{};
            if (ec->ReadTelemetry(raw) && raw.valid) {
                in.sample.readable = true;
                in.sample.temps = raw.rawSensors;
            }
            const auto memMap = ec->MemoryMap();
            if (ec->DumpEcRange(memMap.fanCtrlReg, 1, tmp, allZero)) {
                in.sample.fanCtrlReg = tmp[memMap.fanCtrlReg];
                in.sample.readable = true;
            } else {
                in.sample.fanCtrlReg = engine ? engine->Snapshot().fan1Ctrl : 0x80;
            }
            if (ec->DumpEcRange(memMap.fanSwitchReg, 1, tmp, allZero)) {
                in.sample.fanSwitchReg = tmp[memMap.fanSwitchReg];
            }
            if (ec->DumpEcRange(memMap.fanSpeedLowReg, 2, tmp, allZero)) {
                in.sample.tachLo = tmp[memMap.fanSpeedLowReg];
                in.sample.tachHi = tmp[static_cast<size_t>(memMap.fanSpeedLowReg + 1)];
            }
            if (ec->DumpEcRange(0x93, 3, tmp, allZero)) {
                in.sample.reg93 = tmp[0x93];
                in.sample.reg95 = tmp[0x95];
            }

            const int fullConfirm = MessageBoxW(
                owner,
                L"Include a full 0x00-0xFF EC register scan?\n\n"
                L"Caution: Reading all 256 EC registers touches reserved vendor offsets which may briefly stall or have side effects on unverified firmware.\n"
                L"Choose No unless a GitHub issue maintainer requested a full dump.",
                L"Optional Full 256-Byte EC Scan",
                MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
            if (fullConfirm == IDYES) {
                bool scanAllZero = true;
                if (ec->DumpEcRange(0x00, 0, in.fullScan, scanAllZero)) {
                    in.includeFullScan = !scanAllZero;
                }
            }
        } else {
            in.pawnioVersion = "not installed";
            in.transportLabel = transport ? transport->Name() : "(none)";
            const auto& snap = engine->Snapshot();
            in.sample.ctrlPort = snap.activeCtrlPort;
            in.sample.dataPort = snap.activeDataPort;
            in.sample.fanCtrlReg = snap.fan1Ctrl;
            in.sample.readable = (snap.sensors[0].rawTempC > 0);
            for (size_t i = 0; i < 12; ++i) {
                in.sample.temps[i] = snap.sensors[i].rawTempC;
            }
        }

        const std::string reportText = tpfan::BuildReportText(in);
        const std::wstring fileName = L"TPFanCtrl3-ECREPORT-" + CurrentReportFileStamp() + L".txt";
        const std::wstring fullPath = GetExeDirectoryW() + L"\\" + fileName;
        if (!WriteFileUtf8(fullPath, reportText)) {
            MessageBoxW(owner, L"Failed to write diagnostic report file.", L"TPFanCtrl3", MB_ICONERROR);
            return;
        }

        const std::string issueUrl = tpfan::BuildIssueUrl(in, reportText);
        const std::wstring msg =
            L"EC diagnostic report saved:\n" + fullPath + L"\n\n"
            L"Click YES to open the pre-filled GitHub issue template in your browser.\n"
            L"Click NO to open the folder containing the report file.\n"
            L"Click CANCEL to close.";
        const int action = MessageBoxW(owner, msg.c_str(), L"EC Report Ready", MB_YESNOCANCEL | MB_ICONINFORMATION);
        if (action == IDYES) {
            CopyTextToClipboardW(owner, Utf8ToWide(reportText));
            ShellExecuteW(owner, L"open", Utf8ToWide(issueUrl).c_str(), nullptr, nullptr, SW_SHOW);
        } else if (action == IDNO) {
            ShellExecuteW(owner, L"explore", GetExeDirectoryW().c_str(), nullptr, nullptr, SW_SHOW);
        }
    }

    bool RunWizardFlow(bool isFirstRun) {
        tpfan::SetupWizardInput wizIn;
        wizIn.model = model;
        wizIn.config = config;

        const auto map = tpfan::GetMemoryMapForProfile(model);
        wizIn.layoutVerdict = tpfan::LayoutLabel(map.layout);
        if (auto ec = std::dynamic_pointer_cast<tpfan::DynamicEcPortTransport>(realTransport)) {
            wizIn.pawnioPresent = (ec->PawnIoVersionString() != "not installed");
            wizIn.pawnioStatus = ec->PawnIoVersionString();
        }
        wizIn.watchdogAlive = watchdog.IsAlive();

        auto probeEc = std::dynamic_pointer_cast<tpfan::DynamicEcPortTransport>(realTransport);
        const auto res = tpfan::RunSetupWizardModal(hInstance, ActiveUiHwnd(), wizIn, probeEc);

        // Refresh transport/watchdog cleanly in case PawnIO was installed in step 2.
        if (probeEc && probeEc->SupportsRawEcWrite() && transport != probeEc) {
            realTransport = probeEc;
            transport = realTransport;
            if (engine) engine->SetTransport(transport, false);
        }
        RefreshWatchdogAndSecurityState();

        if (!res.completed) {
            if (isFirstRun) {
                AutoSaveIni();
            }
            return false;
        }

        if (!model.verified) {
            config.allowUnverifiedWrites = res.allowUnverifiedWrites;
        }
        if (config.modelProfileId == model.id) {
            tpfan::ModelDatabase::SwitchThermalProfile(config, model, res.selectedProfile);
        } else {
            tpfan::ModelDatabase::ApplyModelPreset(config, model, res.selectedProfile);
        }
        config.startMinimized = !res.openConsole;
        if (res.startWithWindows != tpfan::IsAutoStartEnabled()) {
            tpfan::SetAutoStart(res.startWithWindows, ActiveUiHwnd());
        }
        config.startWithWindows = tpfan::IsAutoStartEnabled();
        MarkConfigDirty();
        if (engine) {
            engine->UpdateConfig(config);
            RefreshWatchdogAndSecurityState();
            engine->StepCycle(CurrentTimestampString());
        }
        AutoSaveIni();
        windowVisible = res.openConsole;
        ApplyVisibility();
        SyncAllViews();
        return true;
    }

    void StartAsyncUpdateCheck(bool interactive) {
        if (updateCheckInFlight.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        HWND hwnd = msgHostHwnd;
        auto alive = aliveFlag;
        const std::string curVer = tpfan::kAppVersion;
        std::thread([hwnd, alive, curVer, interactive]() {
            auto* res = new AsyncUpdateResult();
            res->interactive = interactive;
            res->ok = tpfan::FetchLatestRelease(curVer, res->info, res->error);
            if (!alive->load(std::memory_order_acquire) || !hwnd ||
                !PostMessageW(hwnd, WM_APP_UPDATE_READY, 0, reinterpret_cast<LPARAM>(res))) {
                delete res;
            }
        }).detach();
    }

    void HandleUpdateReady(AsyncUpdateResult* res) {
        updateCheckInFlight.store(false, std::memory_order_release);
        if (!res) return;
        std::unique_ptr<AsyncUpdateResult> guard(res);
        HWND owner = ActiveUiHwnd() ? ActiveUiHwnd() : msgHostHwnd;

        if (!res->ok || !res->info.valid) {
            if (res->interactive) {
                MessageBoxW(
                    owner,
                    Utf8ToWide("Update check failed: " + (res->error.empty() ? "No response from GitHub." : res->error)).c_str(),
                    L"TPFanCtrl3 Updates",
                    MB_ICONWARNING);
            }
            return;
        }

        const int cmp = tpfan::CompareSemver(res->info.version, tpfan::kAppVersion);
        if (cmp <= 0) {
            if (res->interactive) {
                const std::string msg = "TPFanCtrl3 v" + std::string(tpfan::kAppVersion) +
                                        " is already up to date (latest release: " + res->info.tagName + ").";
                MessageBoxW(owner, Utf8ToWide(msg).c_str(), L"TPFanCtrl3 Updates", MB_ICONINFORMATION);
            }
            return;
        }

        std::string prompt =
            "A newer release of TPFanCtrl3 is available: " + res->info.tagName +
            " (current: " + std::string(tpfan::kAppVersion) + ").\n\n" +
            (res->info.bodyExcerpt.empty() ? "" : (res->info.bodyExcerpt + "\n\n")) +
            "Asset: " + (res->info.preferredAssetName.empty() ? "(release page)" : res->info.preferredAssetName) + "\n\n"
            "YES = Download to %TEMP% and verify SHA-256 / Authenticode signature\n"
            "NO  = Open GitHub release page in browser\n"
            "CANCEL = Dismiss";
        const int choice = MessageBoxW(owner, Utf8ToWide(prompt).c_str(), L"TPFanCtrl3 Update Available", MB_YESNOCANCEL | MB_ICONINFORMATION);
        if (choice == IDNO && !res->info.htmlUrl.empty()) {
            ShellExecuteW(owner, L"open", Utf8ToWide(res->info.htmlUrl).c_str(), nullptr, nullptr, SW_SHOW);
        } else if (choice == IDYES) {
            if (res->info.preferredAssetUrl.empty()) {
                if (!res->info.htmlUrl.empty()) {
                    ShellExecuteW(owner, L"open", Utf8ToWide(res->info.htmlUrl).c_str(), nullptr, nullptr, SW_SHOW);
                }
                return;
            }
            wchar_t tempDir[1024]{};
            const DWORD tempLen = GetTempPathW(1024, tempDir);
            if (tempLen == 0 || tempLen >= 1024) {
                MessageBoxW(owner, L"Unable to resolve %TEMP% directory path.", L"TPFanCtrl3 Update Error", MB_ICONERROR);
                return;
            }
            const std::wstring destW = std::wstring(tempDir, tempLen) + Utf8ToWide(res->info.preferredAssetName);
            bool signedValid = false;
            std::string status;
            if (!tpfan::DownloadAndVerifyReleaseAsset(res->info, tpfan::kAppVersion, WideToUtf8(destW), signedValid, status)) {
                MessageBoxW(owner, Utf8ToWide("Download/verification failed:\n" + status).c_str(), L"TPFanCtrl3 Update Error", MB_ICONERROR);
                return;
            }
            if (!signedValid) {
                const int consent = MessageBoxW(
                    owner,
                    Utf8ToWide(status + "\n\nThe downloaded binary has no valid Authenticode signature. Reveal file in Explorer anyway?").c_str(),
                    L"Unsigned Download Warning",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
                if (consent != IDYES) return;
            } else {
                MessageBoxW(owner, Utf8ToWide(status + "\n\nSaved to:\n" + WideToUtf8(destW)).c_str(),
                            L"Verified Update Ready", MB_ICONINFORMATION);
            }
            ShellExecuteW(owner, L"open", L"explorer.exe", (L"/select,\"" + destW + L"\"").c_str(), nullptr, SW_SHOW);
        }
    }

    std::string HandleControlPipeCommand(const std::string& rawCmd) {
        if (!engine) return "ERROR: engine unavailable";
        std::string cmd = LowerAscii(rawCmd);
        while (!cmd.empty() && (cmd.back() == '\r' || cmd.back() == '\n' || cmd.back() == ' ')) {
            cmd.pop_back();
        }

        if (cmd == "--status") {
            const auto& s = engine->Snapshot();
            std::ostringstream oss;
            oss << "OK: mode=" << (s.currentMode == tpfan::FanMode::Bios ? "bios" :
                                   (s.currentMode == tpfan::FanMode::Smart ? "smart" : "manual"))
                << " max_c=" << s.maxTempC
                << " f1_rpm=" << s.fan1Rpm
                << " f2_rpm=" << s.fan2Rpm
                << " ctrl=0x" << std::hex << static_cast<int>(s.fan1Ctrl) << std::dec
                << " verified=" << (s.modelVerified ? "1" : "0")
                << " owner=" << s.controlOwner
                << " watchdog=" << (s.watchdogAlive ? "ALIVE" : "OFF");
            return oss.str();
        }

        auto startsWith = [&](const std::string& pfx) -> bool {
            return cmd.size() >= pfx.size() && cmd.compare(0, pfx.size(), pfx) == 0;
        };

        if (startsWith("--set-mode ")) {
            const std::string arg = cmd.substr(11);
            if (arg == "bios") engine->SetMode(tpfan::FanMode::Bios);
            else if (arg == "smart") engine->SetMode(tpfan::FanMode::Smart);
            else if (arg == "manual") engine->SetMode(tpfan::FanMode::Manual);
            else return "ERROR: invalid mode (use bios|smart|manual)";
        } else if (startsWith("--set-level ")) {
            if (!model.verified && !config.allowUnverifiedWrites) {
                return "ERROR: model unverified (read-only)";
            }
            const std::string arg = cmd.substr(12);
            int lvl = 0;
            const auto [ptr, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), lvl);
            if (ec != std::errc{} || ptr != arg.data() + arg.size()) {
                return "ERROR: non-numeric fan level";
            }
            if (!tpfan::IsWritableFanLevel(lvl)) {
                return "ERROR: fan level outside allowlist {0..7, 64, 128}";
            }
            engine->SetManualLevel(lvl);
            engine->SetMode(tpfan::FanMode::Manual);
            config.manFanSpeed = engine->Snapshot().manualSpeedFan1;
            config.manFanSpeed2 = engine->Snapshot().manualSpeedFan2;
            MarkConfigDirty();
        } else if (startsWith("--set-profile ")) {
            const std::string arg = cmd.substr(14);
            if (arg == "whisper") tpfan::ModelDatabase::SwitchThermalProfile(config, model, tpfan::ThermalProfileKind::Whisper);
            else if (arg == "balanced") tpfan::ModelDatabase::SwitchThermalProfile(config, model, tpfan::ThermalProfileKind::Balanced);
            else if (arg == "performance") tpfan::ModelDatabase::SwitchThermalProfile(config, model, tpfan::ThermalProfileKind::Performance);
            else return "ERROR: invalid profile (use whisper|balanced|performance)";
            MarkConfigDirty();
            engine->UpdateConfig(config);
            engine->SetMode(tpfan::FanMode::Smart);
            engine->SetSmartProfile(0);
        } else if (startsWith("--quiet-timer ")) {
            const std::string arg = cmd.substr(14);
            int mins = 0;
            const auto [ptr, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), mins);
            if (ec != std::errc{} || ptr != arg.data() + arg.size()) {
                return "ERROR: non-numeric minutes";
            }
            if (mins < 0 || mins > 240) return "ERROR: quiet timer must be 0..240 minutes";
            engine->StartQuietTimer(mins);
            config.quietTimerMins = mins;
            MarkConfigDirty();
        } else {
            return "ERROR: unsupported pipe command";
        }

        AutoSaveIni();
        engine->StepCycle(CurrentTimestampString());
        SyncAllViews();
        return "OK";
    }

    void TakeControlFromService() {
        HWND owner = ActiveUiHwnd() ? ActiveUiHwnd() : msgHostHwnd;
        StopWindowsService(owner);
        for (int i = 0; i < 10; ++i) {
            if (ecOwnership.TryAcquire("GUI")) break;
            Sleep(200);
        }
        RefreshWatchdogAndSecurityState();
        if (engine) {
            engine->StepCycle(CurrentTimestampString());
        }
        SyncAllViews();
    }

    void ReprobeTransports() {
        gCrashSafePhysicalTransport.store(nullptr, std::memory_order_release);
        if (realTransport) {
            RestoreTransportBiosControl(realTransport, model.fanCount);
            realTransport->Shutdown();
        }
        realTransport = CreateBestTransportForConfig(config, model, logger);
        transport = realTransport;
        gCrashFanCount.store(model.fanCount, std::memory_order_release);
        gCrashSafePhysicalTransport.store(realTransport.get(), std::memory_order_release);
        if (engine) {
            engine->SetTransport(transport, false);
            RefreshWatchdogAndSecurityState();
            RefreshStandbyAndConflicts();
            if (transport && transport->Tier() != tpfan::TransportTier::VirtualDryRun) {
                engine->SetMode(engine->Snapshot().currentMode);
            }
            engine->StepCycle(CurrentTimestampString());
        }
        SyncAllViews();
    }

    void RestartElevated() {
        if (IsProcessElevated()) return;
        AutoSaveIni();
        wchar_t exePath[1024]{};
        const DWORD exeLen = GetModuleFileNameW(nullptr, exePath, 1024);
        if (exeLen == 0 || exeLen >= 1024) return;

        gCrashSafePhysicalTransport.store(nullptr, std::memory_order_release);
        RestoreTransportBiosControl(transport, model.fanCount);
        if (realTransport && realTransport != transport) {
            RestoreTransportBiosControl(realTransport, model.fanCount);
        }
        watchdog.StopCleanly();
        ecOwnership.Release();
        if (singleMutex) {
            CloseHandle(singleMutex);
            singleMutex = nullptr;
        }

        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.hwnd = ActiveUiHwnd();
        sei.lpVerb = L"runas";
        sei.lpFile = exePath;
        sei.nShow = SW_SHOWNORMAL;

        if (ShellExecuteExW(&sei)) {
            SafeShutdown();
            return;
        }

        bool already = false;
        singleMutex = AcquireSingleInstanceMutex(already);
        ecOwnership.TryAcquire("GUI");
        gCrashSafePhysicalTransport.store(realTransport.get(), std::memory_order_release);
        RefreshWatchdogAndSecurityState();
        if (engine) {
            engine->SetMode(engine->Snapshot().currentMode);
            engine->StepCycle(CurrentTimestampString());
        }
        SyncAllViews();
    }

    void ManageServiceAction(int action) {
        HWND owner = ActiveUiHwnd();
        int err = 0;
        if (action == 0) err = InstallWindowsService(false, owner);
        else if (action == 1) err = StartWindowsService(owner);
        else if (action == 2) err = StopWindowsService(owner);
        else if (action == 3) err = UninstallWindowsService(false, owner);

        if (err != 0) {
            EmitDebugTrace(&logger, "Service action " + std::to_string(action) + " failed err=" + std::to_string(err));
        }
        SyncAllViews();
    }

    void ExportIniInteractive() {
        const auto report = tpfan::IniConfig::Validate(config, &model);
        if (!report.valid) {
            const int choice = MessageBoxW(
                msgHostHwnd,
                L"The current configuration contains validation errors.\nExport TPFanControl.ini anyway?",
                L"TPFanCtrl3 INI Validator",
                MB_YESNO | MB_ICONWARNING);
            if (choice != IDYES) return;
        }

        wchar_t filePath[1024] = L"TPFanControl.ini";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = ActiveUiHwnd();
        ofn.lpstrFilter = L"INI Configuration (*.ini)\0*.ini\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = filePath;
        ofn.nMaxFile = 1024;
        ofn.lpstrDefExt = L"ini";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

        if (GetSaveFileNameW(&ofn)) {
            const std::string content = tpfan::IniConfig::Serialize(config, &model);
            if (WriteFileUtf8(filePath, content)) {
                if (engine) engine->SetLastSavedIniTime(CurrentTimestampString());
                SyncAllViews();
                MessageBoxW(ofn.hwndOwner, L"TPFanControl.ini exported successfully.", L"TPFanCtrl3", MB_OK | MB_ICONINFORMATION);
            } else {
                MessageBoxW(ofn.hwndOwner, L"Failed to write TPFanControl.ini.", L"TPFanCtrl3", MB_OK | MB_ICONERROR);
            }
        }
    }

    void SafeShutdown() {
        if (shutdownDone) return;
        shutdownDone = true;
        gAppExiting.store(true, std::memory_order_release);
        gCrashSafePhysicalTransport.store(nullptr, std::memory_order_release);

        pipeServer.Stop();
        standbyMonitor.Detach();

        if (transport) {
            RestoreTransportBiosControl(transport, model.fanCount);
            transport->Shutdown();
        }
        if (realTransport && realTransport != transport) {
            RestoreTransportBiosControl(realTransport, model.fanCount);
            realTransport->Shutdown();
        }
        watchdog.StopCleanly();
        ecOwnership.Release();

        if (engine) {
            FlushEngineLogsToDisk(*engine, logger, config);
        }
        tray.Detach();
        if (msgHostHwnd && hotkeysRegistered) {
            for (int hk = 1; hk <= 5; ++hk) {
                UnregisterHotKey(msgHostHwnd, hk);
            }
            hotkeysRegistered = false;
        }
        if (lidNotify) {
            UnregisterPowerSettingNotification(lidNotify);
            lidNotify = nullptr;
        }
        PostQuitMessage(0);
    }
};

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<AppRuntime*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        app = static_cast<AppRuntime*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        return TRUE;
    }
    if (!app) return DefWindowProcW(hwnd, msg, wp, lp);

    if (msg == app->taskbarCreatedMsg && app->taskbarCreatedMsg != 0) {
        app->tray.RebuildOnTaskbarRestart();
        return 0;
    }

    switch (msg) {
        case WM_APP_PIPE_CMD:
            app->pipeServer.ProcessPendingOnUiThread();
            return 0;

        case WM_APP_UPDATE_READY:
            app->HandleUpdateReady(reinterpret_cast<AsyncUpdateResult*>(lp));
            return 0;

        case WM_TIMER:
            if (wp == kTimerCycleId) {
                if (!app->suspended && !app->displayOffStandby) {
                    if (app->watchdog.IsAlive()) {
                        app->watchdog.Pulse();
                    }
                    app->engine->SetWatchdogAlive(app->watchdog.IsAlive());
                    app->EvaluatePerAppProcessRules();
                    app->engine->StepCycle(CurrentTimestampString());
                    if (app->engine->HasCompletedCalibrationUpdate()) {
                        auto cal = app->engine->ConsumeCompletedCalibration();
                        app->config.calibratedRpm1 = cal.first;
                        app->config.calibratedRpm2 = cal.second;
                        app->engine->UpdateConfig(app->config);
                        app->AutoSaveIni();
                    }
                    app->SyncAllViews();
                }
            } else if (wp == kTimerIconId) {
                app->tray.Update(app->engine->Snapshot(), app->config, app->model.maxSafeRpm1);
            } else if (wp == kTimerReIconId) {
                app->tray.RebuildOnTaskbarRestart();
                app->tray.Update(app->engine->Snapshot(), app->config, app->model.maxSafeRpm1);
            } else if (wp == kTimerHeartbeatId) {
                if (!app->suspended && !app->displayOffStandby) {
                    if (app->watchdog.IsAlive()) {
                        app->watchdog.Pulse();
                    } else {
                        // Watchdog exited (for example after a startup stall): re-arm it and
                        // retract write permission until it is alive again (S8).
                        app->RefreshWatchdogAndSecurityState();
                        app->engine->SetWatchdogAlive(app->watchdog.IsAlive());
                    }
                }
            }
            return 0;

        case WM_HOTKEY:
            if (app->suspended) return 0;
            switch (wp) {
                case 1:
                    app->engine->SetMode(tpfan::FanMode::Bios);
                    break;
                case 2:
                    if (app->engine->Snapshot().currentMode == tpfan::FanMode::Smart) {
                        app->engine->SetSmartProfile(1 - app->engine->Snapshot().smartProfileIndex);
                    } else {
                        app->engine->SetMode(tpfan::FanMode::Smart);
                    }
                    break;
                case 3:
                    app->engine->SetMode(tpfan::FanMode::Manual);
                    break;
                case 4:
                    if (app->config.uiStyle == tpfan::UiStyle::MiniHud) {
                        app->config.uiStyle = app->lastFullUiStyle_;
                    } else {
                        app->lastFullUiStyle_ = app->config.uiStyle;
                        app->config.uiStyle = tpfan::UiStyle::MiniHud;
                    }
                    app->engine->UpdateConfig(app->config);
                    app->AutoSaveIni();
                    app->windowVisible = true;
                    app->ApplyVisibility();
                    app->SyncAllViews();
                    return 0;
                case 5: {
                    const int nextMins = (app->engine->Snapshot().quietTimerRemainingSec > 0) ? 0 : 15;
                    app->engine->StartQuietTimer(nextMins);
                    app->config.quietTimerMins = nextMins;
                    app->AutoSaveIni();
                    break;
                }
                default:
                    break;
            }
            app->engine->StepCycle(CurrentTimestampString());
            app->SyncAllViews();
            return 0;

        case WM_POWERBROADCAST:
            if (wp == PBT_POWERSETTINGCHANGE && lp != 0) {
                auto* pbs = reinterpret_cast<POWERBROADCAST_SETTING*>(lp);
                if (pbs->PowerSetting == kGuidLidSwitchStateChange && pbs->DataLength >= sizeof(BYTE)) {
                    const BYTE state = pbs->Data[0];
                    app->engine->OnLidStateChanged(state == 0);
                    app->SyncAllViews();
                } else if (pbs->PowerSetting == kGuidConsoleDisplayState && pbs->DataLength >= sizeof(DWORD) &&
                           app->config.modernStandbyGuard) {
                    const DWORD dispState = *reinterpret_cast<const DWORD*>(pbs->Data);
                    if (dispState == 0) {
                        if (!app->displayOffStandby) {
                            app->displayOffStandby = true;
                            RestoreTransportBiosControl(app->transport, app->model.fanCount);
                            if (app->realTransport && app->realTransport != app->transport) {
                                RestoreTransportBiosControl(app->realTransport, app->model.fanCount);
                            }
                            EmitDebugTrace(&app->logger, "S0ix display off -> restored BIOS (0x80) control.");
                        }
                    } else if (app->displayOffStandby) {
                        app->displayOffStandby = false;
                        if (!app->suspended) {
                            app->engine->SetMode(app->engine->Snapshot().currentMode);
                            app->engine->StepCycle(CurrentTimestampString());
                            app->SyncAllViews();
                        }
                        EmitDebugTrace(&app->logger, "S0ix display active -> resumed fan curve.");
                    }
                }
            } else if (wp == PBT_APMSUSPEND) {
                app->suspended = true;
                RestoreTransportBiosControl(app->transport, app->model.fanCount);
                if (app->realTransport && app->realTransport != app->transport) {
                    RestoreTransportBiosControl(app->realTransport, app->model.fanCount);
                }
                if (app->engine) {
                    FlushEngineLogsToDisk(*app->engine, app->logger, app->config);
                }
                EmitDebugTrace(&app->logger, "Desktop PBT_APMSUSPEND -> restored BIOS (0x80) control.");
            } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                app->suspended = false;
                app->displayOffStandby = false;
                app->engine->SetMode(app->engine->Snapshot().currentMode);
                if (app->engine->SetPowerSource(DetectAcPowerOnline(), app->model)) {
                    app->config = app->engine->Config();
                    app->MarkConfigDirty();
                }
                app->engine->StepCycle(CurrentTimestampString());
                app->SyncAllViews();
            } else if (wp == PBT_APMPOWERSTATUSCHANGE) {
                if (!app->suspended) {
                    if (app->engine->SetPowerSource(DetectAcPowerOnline(), app->model)) {
                        app->config = app->engine->Config();
                        app->MarkConfigDirty();
                    }
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                }
            }
            return TRUE;

        case WM_APP_TRAY_CALLBACK:
            if (lp == WM_LBUTTONUP) {
                app->windowVisible = !app->windowVisible;
                app->ApplyVisibility();
            } else if (lp == WM_RBUTTONUP) {
                app->RefreshHostStatus();
                app->tray.ShowContextMenu(hwnd, app->engine->Snapshot(), app->config);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDM_TRAY_SHOW:
                    app->windowVisible = true;
                    app->ApplyVisibility();
                    break;
                case IDM_TRAY_HIDE:
                    app->windowVisible = false;
                    app->ApplyVisibility();
                    break;
                case IDM_TRAY_TOGGLE_UI:
                    if (app->config.uiStyle == tpfan::UiStyle::MiniHud) {
                        app->config.uiStyle = app->lastFullUiStyle_;
                    } else {
                        app->config.uiStyle = (app->config.uiStyle == tpfan::UiStyle::ModernDark)
                            ? tpfan::UiStyle::ClassicDialog
                            : tpfan::UiStyle::ModernDark;
                        app->lastFullUiStyle_ = app->config.uiStyle;
                    }
                    app->engine->UpdateConfig(app->config);
                    app->AutoSaveIni();
                    app->windowVisible = true;
                    app->ApplyVisibility();
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_MINI_HUD:
                    if (app->config.uiStyle == tpfan::UiStyle::MiniHud) {
                        app->config.uiStyle = app->lastFullUiStyle_;
                    } else {
                        app->lastFullUiStyle_ = app->config.uiStyle;
                        app->config.uiStyle = tpfan::UiStyle::MiniHud;
                    }
                    app->engine->UpdateConfig(app->config);
                    app->AutoSaveIni();
                    app->windowVisible = true;
                    app->ApplyVisibility();
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_STAY_ON_TOP:
                    app->ApplyStayOnTop(!app->config.stayOnTop);
                    break;
                case IDM_TRAY_ELEVATE:
                    app->RestartElevated();
                    break;
                case IDM_TRAY_REPROBE:
                    app->ReprobeTransports();
                    break;
                case IDM_TRAY_REPORT:
                    app->RunEcDiagnosticsReportFlow();
                    break;
                case IDM_TRAY_WIZARD:
                    app->RunWizardFlow(false);
                    break;
                case IDM_TRAY_AUTOSTART:
                    tpfan::SetAutoStart(!app->config.startWithWindows, app->ActiveUiHwnd());
                    app->config.startWithWindows = tpfan::IsAutoStartEnabled();
                    app->engine->UpdateConfig(app->config);
                    app->AutoSaveIni();
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_CHECK_UPDATES:
                    app->StartAsyncUpdateCheck(true);
                    break;
                case IDM_TRAY_CALIBRATE:
                    if (app->engine->Snapshot().calibrationActive) {
                        app->engine->AbortCalibration("Calibration aborted from tray.");
                    } else {
                        app->engine->StartCalibration();
                    }
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_QUIET_15:
                case IDM_TRAY_QUIET_30:
                case IDM_TRAY_QUIET_OFF: {
                    const int mins = (LOWORD(wp) == IDM_TRAY_QUIET_15) ? 15 : ((LOWORD(wp) == IDM_TRAY_QUIET_30) ? 30 : 0);
                    app->engine->StartQuietTimer(mins);
                    app->config.quietTimerMins = mins;
                    app->AutoSaveIni();
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                    break;
                }
                case IDM_TRAY_ICON_MODE_0:
                case IDM_TRAY_ICON_MODE_1:
                case IDM_TRAY_ICON_MODE_2:
                    app->config.trayIconMode = static_cast<int>(LOWORD(wp) - IDM_TRAY_ICON_MODE_0);
                    app->engine->UpdateConfig(app->config);
                    app->AutoSaveIni();
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_BIOS:
                    app->engine->SetMode(tpfan::FanMode::Bios);
                    app->AutoSaveIni();
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_SMART1:
                    app->engine->SetSmartProfile(0);
                    app->AutoSaveIni();
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_SMART2:
                    app->engine->SetSmartProfile(1);
                    app->AutoSaveIni();
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_MANUAL:
                    app->engine->SetMode(tpfan::FanMode::Manual);
                    app->AutoSaveIni();
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_BLUETOOTH:
                    app->engine->ToggleBluetooth();
                    app->SyncAllViews();
                    break;
                case IDM_TRAY_EXPORT_INI:
                    app->ExportIniInteractive();
                    break;
                case IDM_TRAY_OPEN_DIR:
                    app->OpenAppFolder();
                    break;
                case IDM_TRAY_EXIT:
                    app->SafeShutdown();
                    break;
                default:
                    break;
            }
            return 0;

        case WM_QUERYENDSESSION:
            return TRUE;

        case WM_ENDSESSION:
            if (wp) app->SafeShutdown();
            return 0;

        case WM_DESTROY:
            app->SafeShutdown();
            return 0;

        case WM_NCDESTROY:
            app->msgHostHwnd = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            return DefWindowProcW(hwnd, msg, wp, lp);

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR cmdLine, int) {
    const std::wstring args = cmdLine ? std::wstring(cmdLine) : std::wstring();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> tokens;
    if (argv && argc > 1) {
        for (int i = 1; i < argc; ++i) {
            tokens.emplace_back(argv[i]);
        }
        LocalFree(argv);
    }

    auto hasToken = [&](const wchar_t* tok) -> bool {
        for (const auto& t : tokens) {
            if (_wcsicmp(t.c_str(), tok) == 0) return true;
        }
        return false;
    };
    auto tokenValue = [&](const wchar_t* tok) -> std::wstring {
        for (size_t i = 0; i + 1 < tokens.size(); ++i) {
            if (_wcsicmp(tokens[i].c_str(), tok) == 0) return tokens[i + 1];
        }
        return {};
    };

    // W0.4: Separate external watchdog child process mode
    if (hasToken(L"--watchdog") || HasCliFlag(args, L'w')) {
        const std::wstring pidStr = tokenValue(L"--pid");
        const std::wstring fcStr = tokenValue(L"--fan-count");
        const std::wstring profStr = tokenValue(L"--profile");
        const unsigned long parentPid = pidStr.empty() ? 0UL : std::wcstoul(pidStr.c_str(), nullptr, 10);
        const int fanCount = fcStr.empty() ? 1 : std::clamp(static_cast<int>(std::wcstol(fcStr.c_str(), nullptr, 10)), 1, 2);
        const std::string modelId = profStr.empty() ? "p1-gen7-9-ultra" : WideToUtf8(profStr);
        return tpfan::RunWatchdogProcess(parentPid, fanCount, modelId, WideToUtf8(GetExeDirectoryW()));
    }

    // W9.2: CLI Pipe forwarding commands (talk to active GUI instance cleanly)
    {
        std::string ipcCmd;
        if (hasToken(L"--status")) {
            ipcCmd = "--status";
        } else if (hasToken(L"--set-mode")) {
            ipcCmd = "--set-mode " + WideToUtf8(tokenValue(L"--set-mode"));
        } else if (hasToken(L"--set-level")) {
            ipcCmd = "--set-level " + WideToUtf8(tokenValue(L"--set-level"));
        } else if (hasToken(L"--set-profile")) {
            ipcCmd = "--set-profile " + WideToUtf8(tokenValue(L"--set-profile"));
        } else if (hasToken(L"--quiet-timer")) {
            ipcCmd = "--quiet-timer " + WideToUtf8(tokenValue(L"--quiet-timer"));
        }
        if (!ipcCmd.empty()) {
            std::string resp;
            if (!tpfan::SendControlPipeCommand(ipcCmd, resp)) {
                WriteStdoutBestEffort("ERROR: TPFanCtrl3 desktop instance is not running.");
                return 1;
            }
            WriteStdoutBestEffort(resp);
            return resp.starts_with("OK") ? 0 : 1;
        }
    }

    const bool quiet = HasCliFlag(args, L'q');
    const bool debugMode = HasCliFlag(args, L'd');
    const bool serviceMode = HasCliFlag(args, L's');
    const bool forceWizard = hasToken(L"--setup");

    if (HasCliFlag(args, L'i')) {
        return InstallWindowsService(quiet);
    }
    if (HasCliFlag(args, L'u')) {
        return UninstallWindowsService(quiet);
    }
    if (serviceMode) {
        gSvc.debugMode = debugMode;
        wchar_t svcNameBuf[] = L"TPFanCtrl3";
        SERVICE_TABLE_ENTRYW dispatchTable[] = {
            {svcNameBuf, ServiceMain},
            {nullptr, nullptr}
        };
        if (!StartServiceCtrlDispatcherW(dispatchTable)) {
            return static_cast<int>(GetLastError());
        }
        return 0;
    }

    bool alreadyRunning = false;
    HANDLE singleMutex = AcquireSingleInstanceMutex(alreadyRunning);
    if (!singleMutex) {
        if (alreadyRunning) {
            FocusExistingAppWindow();
            if (!quiet) {
                MessageBoxW(nullptr, L"TPFanCtrl3 is already running in the system tray.", L"TPFanCtrl3", MB_OK | MB_ICONINFORMATION);
            }
        }
        return 0;
    }

    InitCommonControls();
    SetCurrentDirectoryW(GetExeDirectoryW().c_str());

    AppRuntime app;
    app.hInstance = hInstance;
    app.singleMutex = singleMutex;

    bool hadIniOnDisk = false;
    bool hadAllowUnverifiedKey = false;
    app.ecOwnership.TryAcquire("GUI");

    InitTransportAndEngine(
        debugMode, app.hwInfo, app.config, app.model, app.transport, app.engine,
        app.logger, hadIniOnDisk, hadAllowUnverifiedKey);

    app.config.startWithWindows = tpfan::IsAutoStartEnabled();
    app.engine->UpdateConfig(app.config);
    ApplyProcessPriority(app.config.processPriority);
    app.realTransport = app.transport;
    app.RefreshWatchdogAndSecurityState();

    gCrashFanCount.store(app.model.fanCount, std::memory_order_release);
    gCrashSafePhysicalTransport.store(app.realTransport.get(), std::memory_order_release);
    SetUnhandledExceptionFilter(EmergencyCrashRestoreBiosHandler);

    if (auto virtPtr = std::dynamic_pointer_cast<tpfan::VirtualEcTransport>(app.transport)) {
        app.sandboxTransport = virtPtr;
        app.engine->SetSandboxWorkloadState(
            app.sandboxTransport->CpuLoadPct(),
            app.sandboxTransport->GpuLoadPct(),
            app.sandboxTransport->AmbientC());
    }
    if (app.engine->SetPowerSource(DetectAcPowerOnline(), app.model)) {
        app.config = app.engine->Config();
        app.MarkConfigDirty();
    }
    app.lastFullUiStyle_ = (app.config.uiStyle == tpfan::UiStyle::ClassicDialog)
        ? tpfan::UiStyle::ClassicDialog
        : tpfan::UiStyle::ModernDark;

    WNDCLASSEXW hostWc{};
    hostWc.cbSize = sizeof(hostWc);
    hostWc.lpfnWndProc = HostWndProc;
    hostWc.hInstance = hInstance;
    hostWc.lpszClassName = L"TPFanCtrl3HostMsgWnd";
    RegisterClassExW(&hostWc);

    app.taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");
    app.msgHostHwnd = CreateWindowExW(0, hostWc.lpszClassName, L"TPFanCtrl3Host", 0,
                                      0, 0, 0, 0, HWND_MESSAGE, nullptr, hInstance, &app);
    if (app.msgHostHwnd) {
        EmitDebugTrace(&app.logger, "Host message-only window ready (tray, hotkeys, lid & power events).");
        app.lidNotify = RegisterPowerSettingNotification(app.msgHostHwnd, &kGuidLidSwitchStateChange, DEVICE_NOTIFY_WINDOW_HANDLE);
        app.standbyMonitor.Attach(app.msgHostHwnd);
        app.RefreshStandbyAndConflicts();
        app.pipeServer.Start(app.msgHostHwnd, WM_APP_PIPE_CMD, [&app](const std::string& cmd) {
            return app.HandleControlPipeCommand(cmd);
        });
        app.ApplyHotkeysFromConfig();
    } else {
        EmitDebugTrace(&app.logger, "Host message-only window creation FAILED, GetLastError=" +
                                        std::to_string(GetLastError()) +
                                        " - tray/hotkey/lid/power handling unavailable.");
    }

    tpfan::WindowCallbacks cb;
    cb.onSetMode = [&](tpfan::FanMode m) {
        app.engine->SetMode(m);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetSmartProfile = [&](int idx) {
        app.engine->SetSmartProfile(idx);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetManualLevel = [&](int lvl) {
        app.engine->SetManualLevel(lvl);
        app.config.manFanSpeed = app.engine->Snapshot().manualSpeedFan1;
        app.config.manFanSpeed2 = app.engine->Snapshot().manualSpeedFan2;
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onSetFanManualLevel = [&](int fanIndex, int lvl) {
        app.engine->SetFanManualLevel(fanIndex, lvl);
        app.config.manFanSpeed = app.engine->Snapshot().manualSpeedFan1;
        app.config.manFanSpeed2 = app.engine->Snapshot().manualSpeedFan2;
        app.engine->SetMode(tpfan::FanMode::Manual);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetManualFansLinked = [&](bool linked) {
        app.engine->SetManualFansLinked(linked);
        app.config.manualFansLinked = linked;
        app.config.manFanSpeed2 = app.engine->Snapshot().manualSpeedFan2;
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onSetShowAll = [&](bool showAll) {
        app.config.showAll = showAll;
        app.engine->SetShowAll(showAll);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onToggleIgnoreSensor = [&](const std::string& sensorName) {
        app.config.ignoreSensors = app.engine->ToggleIgnoreSensor(sensorName);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onAdjustSensorOffset = [&](int sensorIdx, int delta) {
        app.engine->AdjustSensorOffset(sensorIdx, delta);
        app.config = app.engine->Config();
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onResetPeaks = [&]() {
        app.engine->ResetPeaks();
        app.SyncAllViews();
    };
    cb.onSetAutoPowerSwitch = [&](bool enabled) {
        app.config.autoPowerSwitch = enabled;
        app.engine->UpdateConfig(app.config);
        if (enabled && app.engine->SetPowerSource(DetectAcPowerOnline(), app.model)) {
            app.config = app.engine->Config();
        }
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onToggleMiniHud = [&]() {
        if (app.config.uiStyle == tpfan::UiStyle::MiniHud) {
            app.config.uiStyle = app.lastFullUiStyle_;
        } else {
            app.lastFullUiStyle_ = app.config.uiStyle;
            app.config.uiStyle = tpfan::UiStyle::MiniHud;
        }
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.windowVisible = true;
        app.ApplyVisibility();
        app.SyncAllViews();
    };
    cb.onToggleDryRunSandbox = [&](bool enabled) {
        if (enabled) {
            if (!app.sandboxTransport) {
                app.sandboxTransport = std::make_shared<tpfan::VirtualEcTransport>(app.model);
                app.sandboxTransport->Initialize();
            } else {
                app.sandboxTransport->SetModelProfile(app.model);
            }
            if (app.realTransport && app.realTransport != app.sandboxTransport) {
                RestoreTransportBiosControl(app.realTransport, app.model.fanCount);
            }
            app.transport = app.sandboxTransport;
            app.engine->SetTransport(app.transport, true);
            app.engine->SetSandboxWorkloadState(
                app.sandboxTransport->CpuLoadPct(),
                app.sandboxTransport->GpuLoadPct(),
                app.sandboxTransport->AmbientC());
        } else {
            if (app.realTransport) {
                app.transport = app.realTransport;
            }
            const bool isVirtualPrimary =
                app.transport && (app.transport->Tier() == tpfan::TransportTier::VirtualDryRun);
            app.engine->SetTransport(app.transport, false);
            if (!isVirtualPrimary) {
                app.engine->SetMode(app.engine->Snapshot().currentMode);
            }
        }
        app.RefreshWatchdogAndSecurityState();
        app.engine->ResetPeaks();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetSandboxWorkload = [&](int cpuPct, int gpuPct, int ambientC) {
        if (!app.sandboxTransport) {
            if (auto virtPtr = std::dynamic_pointer_cast<tpfan::VirtualEcTransport>(app.transport)) {
                app.sandboxTransport = virtPtr;
            }
        }
        if (app.sandboxTransport) {
            app.sandboxTransport->SetWorkload(cpuPct, gpuPct, ambientC);
            app.engine->SetSandboxWorkloadState(
                app.sandboxTransport->CpuLoadPct(),
                app.sandboxTransport->GpuLoadPct(),
                app.sandboxTransport->AmbientC());
            app.engine->StepCycle(CurrentTimestampString());
            app.SyncAllViews();
        }
    };
    cb.onInjectEcReadError = [&]() {
        if (!app.engine->Snapshot().sandboxActive &&
            app.transport && app.transport->Tier() != tpfan::TransportTier::VirtualDryRun) {
            cb.onToggleDryRunSandbox(true);
        }
        if (!app.sandboxTransport) {
            if (auto virtPtr = std::dynamic_pointer_cast<tpfan::VirtualEcTransport>(app.transport)) {
                app.sandboxTransport = virtPtr;
            }
        }
        if (app.sandboxTransport && app.transport == app.sandboxTransport) {
            app.sandboxTransport->InjectReadError(true);
            app.engine->StepCycle(CurrentTimestampString());
            app.SyncAllViews();
        }
    };
    cb.onToggleSimFanStall = [&]() {
        if (!app.engine->Snapshot().sandboxActive &&
            app.transport && app.transport->Tier() != tpfan::TransportTier::VirtualDryRun) {
            cb.onToggleDryRunSandbox(true);
        }
        if (!app.sandboxTransport) {
            if (auto virtPtr = std::dynamic_pointer_cast<tpfan::VirtualEcTransport>(app.transport)) {
                app.sandboxTransport = virtPtr;
            }
        }
        if (app.sandboxTransport && app.transport == app.sandboxTransport) {
            const bool nextStall = !app.sandboxTransport->FanFaultInjected();
            app.sandboxTransport->InjectFanFault(nextStall);
            if (nextStall && app.engine->Snapshot().fan1Ctrl == 0) {
                app.engine->SetFanManualLevel(0, 4);
                app.engine->SetMode(tpfan::FanMode::Manual);
            }
            app.engine->StepCycle(CurrentTimestampString());
            if (nextStall) {
                app.engine->StepCycle(CurrentTimestampString());
            }
            app.SyncAllViews();
        }
    };
    cb.onSetFahrenheit = [&](bool fahrenheit) {
        tpfan::IniConfig::ConvertTemperatureUnit(app.config, fahrenheit);
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetLog2File = [&](bool enabled) {
        app.config.log2File = enabled;
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onSetLog2Csv = [&](bool enabled) {
        app.config.log2Csv = enabled;
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onToggleUiStyle = [&]() {
        if (app.config.uiStyle == tpfan::UiStyle::MiniHud) {
            app.config.uiStyle = app.lastFullUiStyle_;
        } else {
            app.config.uiStyle = (app.config.uiStyle == tpfan::UiStyle::ModernDark)
                ? tpfan::UiStyle::ClassicDialog
                : tpfan::UiStyle::ModernDark;
            app.lastFullUiStyle_ = app.config.uiStyle;
        }
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.ApplyVisibility();
        app.SyncAllViews();
    };
    cb.onExportIni = [&]() {
        app.ExportIniInteractive();
    };
    cb.onSaveIniToDisk = [&]() -> bool {
        const std::wstring iniPath = GetExeDirectoryW() + L"\\TPFanControl.ini";
        const std::string content = tpfan::IniConfig::Serialize(app.config, &app.model);
        if (!AtomicWriteIniFile(iniPath, content)) return false;
        app.cachedIniText = content;
        app.cachedValidation = tpfan::IniConfig::Validate(app.config, &app.model);
        app.configDirty = false;
        if (app.engine) app.engine->SetLastSavedIniTime(CurrentTimestampString());
        app.SyncAllViews();
        return true;
    };
    cb.onReloadIniFromDisk = [&]() -> bool {
        const std::wstring iniPath = GetExeDirectoryW() + L"\\TPFanControl.ini";
        const std::string iniContents = ReadFileUtf8(iniPath);
        if (iniContents.empty()) return false;
        app.config = tpfan::IniConfig::Parse(iniContents);
        if (const auto* found = tpfan::ModelDatabase::FindById(app.config.modelProfileId)) {
            app.model = *found;
            gCrashFanCount.store(app.model.fanCount, std::memory_order_release);
            app.engine->SetFanCount(app.model.fanCount);
            if (app.sandboxTransport) app.sandboxTransport->SetModelProfile(app.model);
        }
        app.MarkConfigDirty();
        app.engine->UpdateConfig(app.config);
        app.RefreshWatchdogAndSecurityState();
        app.SyncUseTwrSetting();
        ApplyProcessPriority(app.config.processPriority);
        app.ApplyStayOnTopToWindows();
        app.ApplyHotkeysFromConfig();
        app.ApplyTimersFromConfig();
        app.engine->StepCycle(CurrentTimestampString());
        app.ApplyVisibility();
        app.SyncAllViews();
        return true;
    };
    cb.onCopyIniToClipboard = [&]() -> bool {
        const std::string iniText = tpfan::IniConfig::Serialize(app.config, &app.model);
        return CopyTextToClipboardW(app.ActiveUiHwnd() ? app.ActiveUiHwnd() : app.msgHostHwnd, Utf8ToWide(iniText));
    };
    cb.onImportIniFromClipboard = [&]() -> std::string {
        const std::string raw = ReadClipboardTextUtf8(app.ActiveUiHwnd() ? app.ActiveUiHwnd() : app.msgHostHwnd);
        if (raw.empty() || (!raw.contains('=') && !raw.contains("Level="))) {
            return {};
        }
        tpfan::AppConfig parsed = tpfan::IniConfig::Parse(raw);
        if (parsed.smartLevels1.empty()) {
            return {};
        }
        app.config = parsed;
        if (const auto* found = tpfan::ModelDatabase::FindById(app.config.modelProfileId)) {
            app.model = *found;
            gCrashFanCount.store(app.model.fanCount, std::memory_order_release);
            app.engine->SetFanCount(app.model.fanCount);
            if (app.sandboxTransport) app.sandboxTransport->SetModelProfile(app.model);
        }
        app.engine->UpdateConfig(app.config);
        app.RefreshWatchdogAndSecurityState();
        app.SyncUseTwrSetting();
        ApplyProcessPriority(app.config.processPriority);
        app.ApplyStayOnTopToWindows();
        app.ApplyHotkeysFromConfig();
        app.AutoSaveIni();
        app.ApplyTimersFromConfig();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
        const auto rep = tpfan::IniConfig::Validate(app.config, &app.model);
        return rep.valid ? "Imported INI cleanly" : "Imported INI (check warnings)";
    };
    cb.onAutoFixIniIssue = [&](const std::string& issueCode) -> bool {
        if (!tpfan::IniConfig::AutoFix(app.config, &app.model, issueCode)) return false;
        app.engine->UpdateConfig(app.config);
        app.ApplyHotkeysFromConfig();
        app.AutoSaveIni();
        app.ApplyTimersFromConfig();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
        return true;
    };
    cb.onResetPresetDefaults = [&]() {
        tpfan::ModelDatabase::ApplyModelPreset(app.config, app.model, app.config.thermalProfile);
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetFanSensorSource = [&](int fanIndex, const std::string& source) {
        app.engine->SetFanSensorSource(fanIndex, source);
        app.config = app.engine->Config();
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onAdjustSafetyLimits = [&](int manExitDelta, int critTempDelta, int cycleDelta) {
        const int minT = app.config.fahrenheit ? 122 : 50;
        const int maxT = app.config.fahrenheit ? 221 : 105;
        if (manExitDelta != 0) {
            app.config.manModeExit = std::clamp(app.config.manModeExit + manExitDelta, minT, maxT);
        }
        if (critTempDelta != 0) {
            app.config.criticalTempC = std::clamp(app.config.criticalTempC + critTempDelta, minT, maxT);
        }
        if (cycleDelta != 0) {
            app.config.cycleSeconds = std::clamp(app.config.cycleSeconds + cycleDelta, 1, 60);
            if (app.msgHostHwnd) {
                SetTimer(app.msgHostHwnd, kTimerCycleId, static_cast<UINT>(app.config.cycleSeconds * 1000), nullptr);
            }
        }
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onCycleAutoPowerProfile = [&](bool isAc) {
        auto nextProf = [](tpfan::ThermalProfileKind p) {
            if (p == tpfan::ThermalProfileKind::Whisper) return tpfan::ThermalProfileKind::Balanced;
            if (p == tpfan::ThermalProfileKind::Balanced) return tpfan::ThermalProfileKind::Performance;
            return tpfan::ThermalProfileKind::Whisper;
        };
        if (isAc) app.config.acThermalProfile = nextProf(app.config.acThermalProfile);
        else app.config.batteryThermalProfile = nextProf(app.config.batteryThermalProfile);
        if (app.config.autoPowerSwitch && (isAc == app.engine->Snapshot().onAcPower)) {
            tpfan::ModelDatabase::SwitchThermalProfile(
                app.config, app.model, isAc ? app.config.acThermalProfile : app.config.batteryThermalProfile);
        }
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onApplyModelPreset = [&](const std::string& modelId, tpfan::ThermalProfileKind prof) {
        if (const auto* m = tpfan::ModelDatabase::FindById(modelId)) {
            const bool sameModel = (m->id == app.model.id) && (app.config.modelProfileId == m->id);
            app.model = *m;
            gCrashFanCount.store(app.model.fanCount, std::memory_order_release);
            if (sameModel) {
                tpfan::ModelDatabase::SwitchThermalProfile(app.config, app.model, prof);
            } else {
                tpfan::ModelDatabase::ApplyModelPreset(app.config, app.model, prof);
            }
            if (app.sandboxTransport) {
                app.sandboxTransport->SetModelProfile(app.model);
            }
            app.engine->SetFanCount(app.model.fanCount);
            app.engine->UpdateConfig(app.config);
            app.RefreshWatchdogAndSecurityState();
            app.AutoSaveIni();
            app.engine->StepCycle(CurrentTimestampString());
            app.SyncAllViews();
        }
    };
    cb.onToggleDualFanIndependent = [&](bool ind) {
        app.config.dualFanIndependent = ind && app.model.independentDualFanControl;
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onEditCurvePoint = [&](int fanIndex, int ptIdx, tpfan::SmartLevelPoint updated) {
        auto& curve = (fanIndex == 1 && app.config.dualFanIndependent)
            ? (app.engine->Snapshot().smartProfileIndex == 0 ? app.config.fan2SmartLevels1 : app.config.fan2SmartLevels2)
            : (app.engine->Snapshot().smartProfileIndex == 0 ? app.config.smartLevels1 : app.config.smartLevels2);
        if (ptIdx >= 0 && ptIdx < static_cast<int>(curve.size())) {
            curve[static_cast<size_t>(ptIdx)] = updated;
            tpfan::IniConfig::SanitizeCurve(curve, app.config.fahrenheit);
            app.engine->UpdateConfig(app.config);
            app.AutoSaveIni();
            app.SyncAllViews();
        }
    };
    cb.onAddCurvePoint = [&](int fanIndex) {
        auto& curve = (fanIndex == 1 && app.config.dualFanIndependent)
            ? (app.engine->Snapshot().smartProfileIndex == 0 ? app.config.fan2SmartLevels1 : app.config.fan2SmartLevels2)
            : (app.engine->Snapshot().smartProfileIndex == 0 ? app.config.smartLevels1 : app.config.smartLevels2);
        const int maxTemp = app.config.fahrenheit ? 220 : 105;
        const int defaultTemp = app.config.fahrenheit ? 122 : 50;
        const int stepDelta = app.config.fahrenheit ? 9 : 5;
        int nextTemp = curve.empty() ? defaultTemp : std::min(maxTemp, curve.back().tempC + stepDelta);
        int nextLvl = curve.empty() ? 1 : tpfan::StepDiscreteFanStop(curve.back().fanLevel, +1);
        curve.push_back({nextTemp, nextLvl, 0, 2});
        tpfan::IniConfig::SanitizeCurve(curve, app.config.fahrenheit);
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onRemoveCurvePoint = [&](int fanIndex, int ptIdx) {
        auto& curve = (fanIndex == 1 && app.config.dualFanIndependent)
            ? (app.engine->Snapshot().smartProfileIndex == 0 ? app.config.fan2SmartLevels1 : app.config.fan2SmartLevels2)
            : (app.engine->Snapshot().smartProfileIndex == 0 ? app.config.smartLevels1 : app.config.smartLevels2);
        if (curve.size() > 2 && ptIdx >= 0 && ptIdx < static_cast<int>(curve.size())) {
            curve.erase(curve.begin() + ptIdx);
            app.engine->UpdateConfig(app.config);
            app.AutoSaveIni();
            app.SyncAllViews();
        }
    };
    cb.onMinimizeToTray = [&]() {
        app.windowVisible = false;
        app.ApplyVisibility();
    };
    cb.onRequestExit = [&]() {
        app.SafeShutdown();
    };
    cb.onFlushFrameBudgetLogs = [&](const std::vector<std::string>& lines) {
        app.logger.AppendFrameBudgetLogs(lines);
    };
    cb.onRestartElevated = [&]() {
        app.RestartElevated();
    };
    cb.onReprobeTransports = [&]() {
        app.ReprobeTransports();
    };
    cb.onManageService = [&](int action) {
        app.ManageServiceAction(action);
    };
    cb.onSetStayOnTop = [&](bool stayOnTop) {
        app.ApplyStayOnTop(stayOnTop);
    };
    cb.onSetNoBallons = [&](bool noBallons) {
        app.config.noBallons = noBallons;
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onSetUseTwr = [&](bool useTwr) {
        app.config.useTwr = useTwr;
        app.SyncUseTwrSetting();
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onSetProcessPriority = [&](int prio) {
        app.config.processPriority = std::clamp(prio, 0, 5);
        ApplyProcessPriority(app.config.processPriority);
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onOpenAppFolder = [&]() {
        app.OpenAppFolder();
    };
    cb.onEcReport = [&]() {
        app.RunEcDiagnosticsReportFlow();
    };
    cb.onTakeOwnership = [&]() {
        app.TakeControlFromService();
    };
    cb.onToggleAutoStart = [&]() {
        tpfan::SetAutoStart(!app.config.startWithWindows, app.ActiveUiHwnd());
        app.config.startWithWindows = tpfan::IsAutoStartEnabled();
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.SyncAllViews();
    };
    cb.onRunWizard = [&]() {
        app.RunWizardFlow(false);
    };
    cb.onCheckUpdates = [&]() {
        app.StartAsyncUpdateCheck(true);
    };
    cb.onStartCalibration = [&]() {
        if (app.engine->Snapshot().calibrationActive) {
            app.engine->AbortCalibration("Calibration aborted by user.");
        } else {
            app.engine->StartCalibration();
        }
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onToggleQuietTimer = [&](int mins) {
        app.engine->StartQuietTimer(mins);
        app.config.quietTimerMins = mins;
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onToggleSmoothing = [&]() {
        const bool enable = !(app.config.tempSmoothingAlpha < 0.99);
        app.config.tempSmoothingAlpha = enable ? 0.35 : 1.0;
        app.config.rampUpDwellSec = enable ? 5 : 0;
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };

    app.modernWnd.Create(hInstance, cb, app.config.stayOnTop);
    app.classicWnd.Create(hInstance, cb, app.config.stayOnTop, app.config.slimDialog);
    app.miniHudWnd.Create(hInstance, cb, app.config.stayOnTop);
    if (app.msgHostHwnd) {
        app.tray.Attach(app.msgHostHwnd, hInstance);
    }

    // W5.1 + W1.3: First-run setup wizard or missing-AllowUnverifiedWrites confirmation
    bool wizardRanAndCompleted = false;
    if (!hadIniOnDisk || forceWizard) {
        wizardRanAndCompleted = app.RunWizardFlow(!hadIniOnDisk);
    }
    if (!app.model.verified && !app.config.allowUnverifiedWrites &&
        ((hadIniOnDisk && !hadAllowUnverifiedKey) || (!hadIniOnDisk && !wizardRanAndCompleted))) {
        const std::wstring warnMsg =
            L"Detected ThinkPad profile '" + Utf8ToWide(app.model.modelName) +
            L"' does NOT have verified hardware EC write evidence in TPFanCtrl3 v3.1.\n\n"
            L"By default, TPFanCtrl3 keeps fan control READ-ONLY (sensors + RPM only) so BIOS manages fans safely.\n\n"
            L"Enable AllowUnverifiedWrites=1 at your own risk? (Default is No / Keep read-only)";
        HWND activeOwner = app.ActiveUiHwnd();
        HWND promptOwner = (activeOwner && IsWindowVisible(activeOwner)) ? activeOwner : nullptr;
        const int allow = MessageBoxW(
            promptOwner, warnMsg.c_str(),
            L"Unverified ThinkPad Model — Read-Only Default",
            MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
        if (allow == IDYES) {
            app.config.allowUnverifiedWrites = true;
            app.engine->UpdateConfig(app.config);
            app.RefreshWatchdogAndSecurityState();
        }
        app.AutoSaveIni();
    }

    app.engine->StepCycle(CurrentTimestampString());
    app.windowVisible = !app.config.startMinimized;
    app.ApplyVisibility();
    app.SyncAllViews();
    app.ApplyTimersFromConfig();

    if (app.config.checkForUpdates) {
        app.StartAsyncUpdateCheck(false);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (app.classicWnd.Hwnd() && IsWindowVisible(app.classicWnd.Hwnd()) &&
            IsDialogMessageW(app.classicWnd.Hwnd(), &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    app.SafeShutdown();
    return static_cast<int>(msg.wParam);
}

#else

int main() {
    return 0;
}

#endif
