#include "WatchdogProcess.hpp"
#include "../core/FileLogger.hpp"
#include "../core/ModelDatabase.hpp"
#include "../core/WatchdogPolicy.hpp"
#include "../hal/DynamicEcPortTransport.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

namespace tpfan {

#ifdef _WIN32

namespace {

std::wstring MakeEventName(const wchar_t* prefix, DWORD pid, bool useLocal) {
    return std::wstring(useLocal ? L"Local\\" : L"Global\\") + prefix + std::to_wstring(pid);
}

HANDLE CreateNamedWatchdogEvent(const wchar_t* prefix, DWORD pid, BOOL manualReset) {
    HANDLE h = CreateEventW(nullptr, manualReset, FALSE, MakeEventName(prefix, pid, false).c_str());
    if (!h && GetLastError() == ERROR_ACCESS_DENIED) {
        h = CreateEventW(nullptr, manualReset, FALSE, MakeEventName(prefix, pid, true).c_str());
    }
    return h;
}

HANDLE OpenNamedWatchdogEvent(const wchar_t* prefix, DWORD pid, DWORD access) {
    HANDLE h = OpenEventW(access, FALSE, MakeEventName(prefix, pid, false).c_str());
    if (!h) {
        h = OpenEventW(access, FALSE, MakeEventName(prefix, pid, true).c_str());
    }
    return h;
}

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(0, len - 1)), L'\0');
    if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

std::string CurrentTimestampNow() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d:%02d",
                  st.wMonth, st.wDay, st.wYear, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

long long NowMillis() {
    return static_cast<long long>(GetTickCount64());
}

} // namespace

WatchdogController::~WatchdogController() {
    StopCleanly();
}

bool WatchdogController::Start(int fanCount, const std::string& modelId, bool /*isService*/) {
    StopCleanly();

    parentPid_ = GetCurrentProcessId();
    heartbeatEvent_ = CreateNamedWatchdogEvent(L"TPFanCtrl3Heartbeat_", parentPid_, FALSE);
    stopEvent_ = CreateNamedWatchdogEvent(L"TPFanCtrl3Stop_", parentPid_, TRUE);
    if (!heartbeatEvent_ || !stopEvent_) {
        StopCleanly();
        return false;
    }

    ResetEvent(stopEvent_);
    SetEvent(heartbeatEvent_);

    wchar_t exePath[1024]{};
    const DWORD exeLen = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
    if (exeLen == 0 || exeLen >= static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0]))) {
        StopCleanly();
        return false;
    }
    std::wstring cmd = L"\"" + std::wstring(exePath) + L"\" --watchdog --pid " +
                       std::to_wstring(parentPid_) +
                       L" --fan-count " + std::to_wstring(std::clamp(fanCount, 1, 2)) +
                       L" --profile " + ToWide(modelId.empty() ? "default" : modelId);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exePath, cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        StopCleanly();
        return false;
    }

    CloseHandle(pi.hThread);
    childProcess_ = pi.hProcess;
    return true;
}

void WatchdogController::Pulse() {
    if (heartbeatEvent_) {
        SetEvent(heartbeatEvent_);
    }
}

bool WatchdogController::IsAlive() const {
    if (!childProcess_) return false;
    return WaitForSingleObject(childProcess_, 0) == WAIT_TIMEOUT;
}

void WatchdogController::StopCleanly() {
    if (stopEvent_) {
        SetEvent(stopEvent_);
    }
    if (childProcess_) {
        if (WaitForSingleObject(childProcess_, 2000) == WAIT_TIMEOUT) {
            TerminateProcess(childProcess_, 0);
            WaitForSingleObject(childProcess_, 1000);
        }
        CloseHandle(childProcess_);
        childProcess_ = nullptr;
    }
    if (heartbeatEvent_) {
        CloseHandle(heartbeatEvent_);
        heartbeatEvent_ = nullptr;
    }
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    parentPid_ = 0;
}

int RunWatchdogProcess(
    unsigned long parentPid,
    int fanCount,
    const std::string& modelId,
    const std::string& logDirUtf8) {
    FileLogger logger(logDirUtf8.empty() ? "." : logDirUtf8);
    if (parentPid == 0) {
        return 1;
    }

    HANDLE hbEvent = OpenNamedWatchdogEvent(L"TPFanCtrl3Heartbeat_", parentPid, SYNCHRONIZE);
    HANDLE stopEvent = OpenNamedWatchdogEvent(L"TPFanCtrl3Stop_", parentPid, SYNCHRONIZE);
    HANDLE parentProc = OpenProcess(SYNCHRONIZE, FALSE, parentPid);

    if (!hbEvent || !stopEvent) {
        if (hbEvent) CloseHandle(hbEvent);
        if (stopEvent) CloseHandle(stopEvent);
        if (parentProc) CloseHandle(parentProc);
        return 1;
    }

    constexpr int kTimeoutMs = 5000;
    long long lastHeartbeatMs = NowMillis();
    bool shouldRestore = false;

    while (true) {
        HANDLE handles[3]{};
        DWORD count = 0;
        handles[count++] = stopEvent;
        handles[count++] = hbEvent;
        if (parentProc) {
            handles[count++] = parentProc;
        }

        const DWORD waitRes = WaitForMultipleObjects(count, handles, FALSE, 500);
        const long long nowMs = NowMillis();
        const bool cleanExit = (waitRes == WAIT_OBJECT_0);
        const bool gotHeartbeat = (waitRes == WAIT_OBJECT_0 + 1);
        const bool parentSignaled = (parentProc && waitRes == WAIT_OBJECT_0 + 2);
        const bool parentAlive = !parentSignaled &&
            (!parentProc || WaitForSingleObject(parentProc, 0) == WAIT_TIMEOUT);

        if (gotHeartbeat) {
            lastHeartbeatMs = nowMs;
        }

        const WatchdogAction act = DecideWatchdogAction({
            nowMs,
            lastHeartbeatMs,
            cleanExit,
            parentAlive,
            kTimeoutMs
        });

        if (act == WatchdogAction::ExitCleanly) {
            shouldRestore = false;
            break;
        }
        if (act == WatchdogAction::RestoreAndExit) {
            shouldRestore = true;
            break;
        }
    }

    CloseHandle(hbEvent);
    CloseHandle(stopEvent);
    if (parentProc) CloseHandle(parentProc);

    if (!shouldRestore) {
        return 0;
    }

    // Acquire Global\Access_EC before touching hardware (wait up to 2s per spec).
    HANDLE ecMutex = OpenMutexW(SYNCHRONIZE, FALSE, L"Global\\Access_EC");
    if (!ecMutex) {
        ecMutex = CreateMutexW(nullptr, FALSE, L"Global\\Access_EC");
    }
    if (!ecMutex) {
        logger.AppendLogLines({"[" + CurrentTimestampNow() + "] watchdog: cannot access Global\\Access_EC; aborting write."}, true);
        return 1;
    }
    const DWORD mtxRes = WaitForSingleObject(ecMutex, 2000);
    if (mtxRes != WAIT_OBJECT_0 && mtxRes != WAIT_ABANDONED) {
        CloseHandle(ecMutex);
        logger.AppendLogLines({"[" + CurrentTimestampNow() + "] watchdog: Global\\Access_EC timeout after 2000 ms; aborting write."}, true);
        return 1;
    }
    ReleaseMutex(ecMutex);
    CloseHandle(ecMutex);

    const ThinkPadModelProfile* found = ModelDatabase::FindById(modelId);
    const ThinkPadModelProfile profile = found ? *found : ModelDatabase::DefaultModel();
    DynamicEcPortTransport ec(profile);
    if (ec.Initialize()) {
        ec.RestoreBiosControl(std::clamp(fanCount, 1, 2));
        ec.Shutdown();
    }

    logger.AppendLogLines({
        "[" + CurrentTimestampNow() + "] watchdog: heartbeat lost after 5000 ms — restored BIOS control"
    }, true);
    return 0;
}

#else

int RunWatchdogProcess(unsigned long, int, const std::string&, const std::string&) {
    return 1;
}

#endif

} // namespace tpfan
