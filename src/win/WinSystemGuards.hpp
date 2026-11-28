#pragma once

#include <functional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

// W7.2: Non-fatal thermal conflict scanner (LITSSVC / Lenovo Vantage services).
std::string ScanThermalServiceConflicts();

// W9.1: Enumerates running process executable filenames (lowercase, e.g. "blender.exe").
std::vector<std::string> EnumerateRunningProcessNamesLower();

#ifdef _WIN32

// W7.1: Dual Modern Standby (S0ix) notifications (PowerRegisterSuspendResumeNotification +
// GUID_CONSOLE_DISPLAY_STATE) posting PBT_APMSUSPEND / PBT_APMRESUMEAUTOMATIC / display state
// to host HWND without touching legacy code.
class ModernStandbyMonitor {
public:
    ModernStandbyMonitor() = default;
    ~ModernStandbyMonitor();

    bool Attach(HWND hostHwnd);
    void Detach();
    bool IsAttached() const noexcept { return attached_; }

private:
    static ULONG CALLBACK SuspendResumeCallback(PVOID context, ULONG type, PVOID setting);

    HWND hostHwnd_ = nullptr;
    void* suspendNotifyHandle_ = nullptr;
    HPOWERNOTIFY displayNotifyHandle_ = nullptr;
    bool attached_ = false;
};

// W9.2: ACL-restricted Named Pipe IPC Server & CLI Client (\\.\pipe\TPFanCtrl3Control).
class ControlPipeServer {
public:
    using CommandHandler = std::function<std::string(const std::string& commandLine)>;

    ControlPipeServer() = default;
    ~ControlPipeServer();

    bool Start(HWND dispatchHwnd, UINT dispatchMsg, CommandHandler handler);
    void Stop();

    // Invoked on the main UI thread when dispatchMsg arrives.
    void ProcessPendingOnUiThread();

private:
    static DWORD WINAPI ServerThreadProc(LPVOID param);

    HANDLE thread_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    HANDLE reqEvent_ = nullptr;
    HANDLE doneEvent_ = nullptr;
    CRITICAL_SECTION cs_{};
    bool csInit_ = false;
    HWND dispatchHwnd_ = nullptr;
    UINT dispatchMsg_ = 0;
    CommandHandler handler_;
    std::string pendingRequest_;
    std::string pendingResponse_;
};

bool SendControlPipeCommand(
    const std::string& commandLine,
    std::string& outResponse,
    unsigned long timeoutMs = 2000);

#endif

} // namespace tpfan
