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

#include "../core/EcMemoryMap.hpp"
#include "../core/FileLogger.hpp"
#include "../core/IniConfig.hpp"
#include "../core/ModelDatabase.hpp"
#include "../core/SmartCurveEngine.hpp"
#include "../hal/DynamicEcPortTransport.hpp"
#include "../hal/VirtualEcTransport.hpp"
#include "../hal/WinAcpiWmiTransport.hpp"
#include "../../res/resource.h"
#include "ClassicDialogWindow.hpp"
#include "MiniHudWindow.hpp"
#include "ModernConsoleWindow.hpp"
#include "TrayIconHost.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {

constexpr wchar_t kServiceName[] = L"TPFanCtrl3";
constexpr UINT_PTR kTimerCycleId = 1;
constexpr UINT_PTR kTimerIconId = 2;
constexpr UINT_PTR kTimerReIconId = 3;

const GUID kGuidLidSwitchStateChange = {
    0xba3e0f4d, 0xb817, 0x4094, {0xa2, 0xd1, 0xd5, 0x63, 0x79, 0xe6, 0xa0, 0xf3}
};

std::atomic<tpfan::IEcTransport*> gCrashSafePhysicalTransport{nullptr};
std::atomic<int> gCrashFanCount{1};
std::atomic<bool> gBeepActive{false};
std::atomic<bool> gAppExiting{false};

LONG WINAPI EmergencyCrashRestoreBiosHandler(EXCEPTION_POINTERS*) {
    if (auto* phys = gCrashSafePhysicalTransport.exchange(nullptr, std::memory_order_acq_rel)) {
        phys->WriteFanLevel(0, 0x80);
        if (gCrashFanCount.load(std::memory_order_acquire) >= 2) {
            phys->WriteFanLevel(1, 0x80);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

std::string CurrentTimestampString() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d:%02d",
                  st.wMonth, st.wDay, st.wYear, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::wstring GetExeDirectoryW() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring s(path);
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
    // Tiered Hardware Transport Selection:
    // PawnIO -> TVicPort (inside DynamicEcPortTransport) -> Native WMI/ACPI -> Virtual Dry-Run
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

void InitTransportAndEngine(
    bool debugMode,
    tpfan::AppConfig& outConfig,
    tpfan::ThinkPadModelProfile& outModel,
    std::shared_ptr<tpfan::IEcTransport>& outTransport,
    std::unique_ptr<tpfan::SmartCurveEngine>& outEngine,
    tpfan::FileLogger& logger) {
    logger.SetDirectory(WideToUtf8(GetExeDirectoryW()));
    logger.SetDebugMode(debugMode);

    const auto hwInfo = tpfan::WinAcpiWmiTransport::DetectHostHardware();
    const auto& detectedModel = tpfan::ModelDatabase::DetectFromSmbios(
        hwInfo.smbiosVersion, hwInfo.systemSku, hwInfo.cpuArch);

    EmitDebugTrace(&logger, "Detected SMBIOS='" + hwInfo.smbiosVersion + "' SKU='" + hwInfo.systemSku +
                            "' CPU='" + hwInfo.cpuBrand + "' -> Profile='" + detectedModel.id + "'");

    const std::wstring iniPath = GetExeDirectoryW() + L"\\TPFanControl.ini";
    const std::string iniContents = ReadFileUtf8(iniPath);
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
    HANDLE stopEvent = nullptr;
    bool debugMode = false;
    bool suspended = false;
    std::mutex runtimeMutex;
    tpfan::FileLogger* logger = nullptr;
    tpfan::AppConfig* config = nullptr;
    tpfan::ThinkPadModelProfile* model = nullptr;
    std::shared_ptr<tpfan::IEcTransport>* transport = nullptr;
    tpfan::SmartCurveEngine* engine = nullptr;
} gSvc;

void ReportServiceState(DWORD currentState, DWORD exitCode, DWORD waitHintMs) {
    static DWORD checkPoint = 1;
    gSvc.status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    gSvc.status.dwCurrentState = currentState;
    gSvc.status.dwWin32ExitCode = exitCode;
    gSvc.status.dwWaitHint = waitHintMs;
    gSvc.status.dwControlsAccepted = (currentState == SERVICE_START_PENDING)
        ? 0
        : (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_POWEREVENT);
    gSvc.status.dwCheckPoint = (currentState == SERVICE_RUNNING || currentState == SERVICE_STOPPED)
        ? 0
        : checkPoint++;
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
                    (*gSvc.transport)->WriteFanLevel(0, 0x80);
                    if (gSvc.model && gSvc.model->fanCount >= 2) {
                        (*gSvc.transport)->WriteFanLevel(1, 0x80);
                    }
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
        case SERVICE_CONTROL_INTERROGATE:
            ReportServiceState(gSvc.status.dwCurrentState, NO_ERROR, 0);
            return NO_ERROR;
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
    tpfan::AppConfig config;
    tpfan::ThinkPadModelProfile model;
    std::shared_ptr<tpfan::IEcTransport> transport;
    std::unique_ptr<tpfan::SmartCurveEngine> engine;

    InitTransportAndEngine(gSvc.debugMode, config, model, transport, engine, logger);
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
    }
    EmitDebugTrace(&logger, "Windows Service started in Session 0.");

    ReportServiceState(SERVICE_RUNNING, NO_ERROR, 0);

    const DWORD cycleMs = static_cast<DWORD>(std::clamp(config.cycleSeconds, 1, 60)) * 1000;
    while (true) {
        {
            std::lock_guard<std::mutex> lock(gSvc.runtimeMutex);
            if (!gSvc.suspended) {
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
            transport->WriteFanLevel(0, 0x80);
            if (model.fanCount >= 2) {
                transport->WriteFanLevel(1, 0x80);
            }
            transport->Shutdown();
        }
        FlushEngineLogsToDisk(*engine, logger, config);
        gSvc.logger = nullptr;
        gSvc.config = nullptr;
        gSvc.model = nullptr;
        gSvc.transport = nullptr;
        gSvc.engine = nullptr;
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
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring cmd = std::wstring(L"\"") + exePath + L"\" -s";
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
    tpfan::AppConfig config;
    tpfan::ThinkPadModelProfile model;
    std::shared_ptr<tpfan::IEcTransport> transport;
    std::shared_ptr<tpfan::IEcTransport> realTransport;
    std::shared_ptr<tpfan::VirtualEcTransport> sandboxTransport;
    std::unique_ptr<tpfan::SmartCurveEngine> engine;
    tpfan::TrayIconHost tray;
    tpfan::ModernConsoleWindow modernWnd;
    tpfan::ClassicDialogWindow classicWnd;
    tpfan::MiniHudWindow miniHudWnd;
    tpfan::UiStyle lastFullUiStyle_ = tpfan::UiStyle::ModernDark;
    bool windowVisible = true;
    bool suspended = false;
    bool hotkeysRegistered = false;
    bool shutdownDone = false;

    bool hasPrevTelemetry = false;
    bool prevEmergency = false;
    int prevFan1Ctrl = -1;
    int prevReadErrors = 0;

    ~AppRuntime() {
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
            anyReg = RegisterHotKey(msgHostHwnd, 1, MOD_CONTROL | MOD_SHIFT, 'B') || anyReg;
            anyReg = RegisterHotKey(msgHostHwnd, 2, MOD_CONTROL | MOD_SHIFT, 'S') || anyReg;
            anyReg = RegisterHotKey(msgHostHwnd, 3, MOD_CONTROL | MOD_SHIFT, 'M') || anyReg;
            anyReg = RegisterHotKey(msgHostHwnd, 4, MOD_CONTROL | MOD_SHIFT, '1') || anyReg;
            anyReg = RegisterHotKey(msgHostHwnd, 5, MOD_CONTROL | MOD_SHIFT, '2') || anyReg;
            hotkeysRegistered = anyReg;
        }
    }

    HWND ActiveUiHwnd() const {
        if (config.uiStyle == tpfan::UiStyle::ClassicDialog) return classicWnd.Hwnd();
        if (config.uiStyle == tpfan::UiStyle::MiniHud) return miniHudWnd.Hwnd();
        return modernWnd.Hwnd();
    }

    void RefreshHostStatus() {
        bool svcInstalled = false;
        bool svcRunning = false;
        QueryWindowsServiceState(svcInstalled, svcRunning);
        if (engine) {
            engine->SetHostStatus(IsProcessElevated(), svcInstalled, svcRunning);
        }
    }

    void ApplyTimersFromConfig() {
        if (!msgHostHwnd) return;
        SetTimer(msgHostHwnd, kTimerCycleId,
                 static_cast<UINT>(std::clamp(config.cycleSeconds, 1, 60) * 1000), nullptr);
        SetTimer(msgHostHwnd, kTimerIconId,
                 static_cast<UINT>(std::clamp(config.iconCycleSeconds, 1, 60) * 1000), nullptr);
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
        if (AtomicWriteIniFile(iniPath, content)) {
            if (engine) {
                engine->SetLastSavedIniTime(CurrentTimestampString());
            }
        }
    }

    void SyncAllViews() {
        FlushEngineLogsToDisk(*engine, logger, config);
        RefreshHostStatus();
        CheckAlertsAndBeep();
        const auto& snap = engine->Snapshot();
        const auto report = tpfan::IniConfig::Validate(config, &model);
        const std::string iniText = tpfan::IniConfig::Serialize(config, &model);

        modernWnd.SyncFromState(snap, config, model, report, iniText);
        classicWnd.SyncFromState(snap, config, model);
        miniHudWnd.SyncFromState(snap, config, model);
        tray.Update(snap, config);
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

    void ReprobeTransports() {
        gCrashSafePhysicalTransport.store(nullptr, std::memory_order_release);
        if (realTransport) {
            realTransport->WriteFanLevel(0, 0x80);
            if (model.fanCount >= 2) {
                realTransport->WriteFanLevel(1, 0x80);
            }
            realTransport->Shutdown();
        }
        realTransport = CreateBestTransportForConfig(config, model, logger);
        transport = realTransport;
        gCrashFanCount.store(model.fanCount, std::memory_order_release);
        gCrashSafePhysicalTransport.store(realTransport.get(), std::memory_order_release);
        if (engine) {
            engine->SetTransport(transport, false);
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
        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);

        gCrashSafePhysicalTransport.store(nullptr, std::memory_order_release);
        if (transport) {
            transport->WriteFanLevel(0, 0x80);
            if (model.fanCount >= 2) transport->WriteFanLevel(1, 0x80);
        }
        if (realTransport && realTransport != transport) {
            realTransport->WriteFanLevel(0, 0x80);
            if (model.fanCount >= 2) realTransport->WriteFanLevel(1, 0x80);
        }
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

        // User cancelled UAC or launch failed -> cleanly re-acquire mutex & resume
        bool already = false;
        singleMutex = AcquireSingleInstanceMutex(already);
        gCrashSafePhysicalTransport.store(realTransport.get(), std::memory_order_release);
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

        wchar_t filePath[MAX_PATH] = L"TPFanControl.ini";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = ActiveUiHwnd();
        ofn.lpstrFilter = L"INI Configuration (*.ini)\0*.ini\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = filePath;
        ofn.nMaxFile = MAX_PATH;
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
        if (transport) {
            transport->WriteFanLevel(0, 0x80);
            if (model.fanCount >= 2) {
                transport->WriteFanLevel(1, 0x80);
            }
            transport->Shutdown();
        }
        if (realTransport && realTransport != transport) {
            realTransport->WriteFanLevel(0, 0x80);
            if (model.fanCount >= 2) {
                realTransport->WriteFanLevel(1, 0x80);
            }
            realTransport->Shutdown();
        }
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
        case WM_TIMER:
            if (wp == kTimerCycleId) {
                if (!app->suspended) {
                    app->engine->StepCycle(CurrentTimestampString());
                    app->SyncAllViews();
                }
            } else if (wp == kTimerIconId) {
                app->tray.Update(app->engine->Snapshot(), app->config);
            } else if (wp == kTimerReIconId) {
                app->tray.RebuildOnTaskbarRestart();
                app->tray.Update(app->engine->Snapshot(), app->config);
            }
            return 0;

        case WM_HOTKEY:
            if (app->suspended) return 0;
            switch (wp) {
                case 1: app->engine->SetMode(tpfan::FanMode::Bios); break;
                case 2: app->engine->SetMode(tpfan::FanMode::Smart); break;
                case 3: app->engine->SetMode(tpfan::FanMode::Manual); break;
                case 4: app->engine->SetSmartProfile(0); break;
                case 5: app->engine->SetSmartProfile(1); break;
                default: break;
            }
            app->engine->StepCycle(CurrentTimestampString());
            app->SyncAllViews();
            return 0;

        case WM_POWERBROADCAST:
            if (wp == PBT_POWERSETTINGCHANGE) {
                auto* pbs = reinterpret_cast<POWERBROADCAST_SETTING*>(lp);
                if (pbs && pbs->PowerSetting == kGuidLidSwitchStateChange &&
                    pbs->DataLength >= sizeof(BYTE)) {
                    const BYTE state = pbs->Data[0];
                    app->engine->OnLidStateChanged(state == 0);
                    app->SyncAllViews();
                }
            } else if (wp == PBT_APMSUSPEND) {
                app->suspended = true;
                if (app->transport) {
                    app->transport->WriteFanLevel(0, 0x80);
                    if (app->model.fanCount >= 2) {
                        app->transport->WriteFanLevel(1, 0x80);
                    }
                }
                if (app->realTransport && app->realTransport != app->transport) {
                    app->realTransport->WriteFanLevel(0, 0x80);
                    if (app->model.fanCount >= 2) {
                        app->realTransport->WriteFanLevel(1, 0x80);
                    }
                }
                if (app->engine) {
                    FlushEngineLogsToDisk(*app->engine, app->logger, app->config);
                }
                EmitDebugTrace(&app->logger, "Desktop PBT_APMSUSPEND -> restored BIOS (0x80) control.");
            } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                app->suspended = false;
                app->engine->SetMode(app->engine->Snapshot().currentMode);
                if (app->engine->SetPowerSource(DetectAcPowerOnline(), app->model)) {
                    app->config = app->engine->Config();
                }
                app->engine->StepCycle(CurrentTimestampString());
                app->SyncAllViews();
            } else if (wp == PBT_APMPOWERSTATUSCHANGE) {
                if (!app->suspended) {
                    if (app->engine->SetPowerSource(DetectAcPowerOnline(), app->model)) {
                        app->config = app->engine->Config();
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
    const bool quiet = HasCliFlag(args, L'q');
    const bool debugMode = HasCliFlag(args, L'd');
    const bool serviceMode = HasCliFlag(args, L's');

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
    InitTransportAndEngine(debugMode, app.config, app.model, app.transport, app.engine, app.logger);
    ApplyProcessPriority(app.config.processPriority);
    app.realTransport = app.transport;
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
                app.realTransport->WriteFanLevel(0, 0x80);
                if (app.model.fanCount >= 2) {
                    app.realTransport->WriteFanLevel(1, 0x80);
                }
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
        app.engine->UpdateConfig(app.config);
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
            tpfan::ModelDatabase::ApplyModelPreset(
                app.config, app.model, isAc ? app.config.acThermalProfile : app.config.batteryThermalProfile);
        }
        app.engine->UpdateConfig(app.config);
        app.AutoSaveIni();
        app.engine->StepCycle(CurrentTimestampString());
        app.SyncAllViews();
    };
    cb.onApplyModelPreset = [&](const std::string& modelId, tpfan::ThermalProfileKind prof) {
        if (const auto* m = tpfan::ModelDatabase::FindById(modelId)) {
            app.model = *m;
            gCrashFanCount.store(app.model.fanCount, std::memory_order_release);
            tpfan::ModelDatabase::ApplyModelPreset(app.config, app.model, prof);
            if (app.sandboxTransport) {
                app.sandboxTransport->SetModelProfile(app.model);
            }
            app.engine->SetFanCount(app.model.fanCount);
            app.engine->UpdateConfig(app.config);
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

    app.modernWnd.Create(hInstance, cb, app.config.stayOnTop);
    app.classicWnd.Create(hInstance, cb, app.config.stayOnTop, app.config.slimDialog);
    app.miniHudWnd.Create(hInstance, cb, app.config.stayOnTop);
    if (app.msgHostHwnd) {
        app.tray.Attach(app.msgHostHwnd, hInstance);
    }

    app.engine->StepCycle(CurrentTimestampString());
    app.windowVisible = !app.config.startMinimized;
    app.ApplyVisibility();
    app.SyncAllViews();
    app.ApplyTimersFromConfig();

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
