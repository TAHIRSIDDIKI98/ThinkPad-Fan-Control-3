#include "WinSystemGuards.hpp"

#ifdef _WIN32
#include <powrprof.h>
#include <sddl.h>
#include <tlhelp32.h>
#endif

#include <algorithm>
#include <cctype>
#include <utility>

namespace tpfan {

namespace {

std::string LowerAscii(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

} // namespace

std::string ScanThermalServiceConflicts() {
#ifdef _WIN32
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return {};

    static constexpr const wchar_t* kSuspectServices[] = {
        L"LITSSVC",
        L"LenovoVantageService",
        L"LenovoFnAndFunctionKeys"
    };

    std::string found;
    for (const wchar_t* svcName : kSuspectServices) {
        SC_HANDLE svc = OpenServiceW(scm, svcName, SERVICE_QUERY_STATUS);
        if (!svc) continue;
        SERVICE_STATUS_PROCESS ssp{};
        DWORD needed = 0;
        if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO,
                                 reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &needed)) {
            if (ssp.dwCurrentState == SERVICE_RUNNING || ssp.dwCurrentState == SERVICE_START_PENDING) {
                int len = WideCharToMultiByte(CP_UTF8, 0, svcName, -1, nullptr, 0, nullptr, nullptr);
                std::string utf8(static_cast<size_t>(std::max(0, len - 1)), '\0');
                if (len > 1) WideCharToMultiByte(CP_UTF8, 0, svcName, -1, utf8.data(), len, nullptr, nullptr);
                if (!found.empty()) found += ", ";
                found += utf8;
            }
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);

    if (!found.empty()) {
        return "Thermal conflict advisory: " + found + " running (may race EC writes)";
    }
#endif
    return {};
}

std::vector<std::string> EnumerateRunningProcessNamesLower() {
    std::vector<std::string> names;
#ifdef _WIN32
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return names;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            int len = WideCharToMultiByte(CP_UTF8, 0, pe.szExeFile, -1, nullptr, 0, nullptr, nullptr);
            if (len > 1) {
                std::string utf8(static_cast<size_t>(len - 1), '\0');
                WideCharToMultiByte(CP_UTF8, 0, pe.szExeFile, -1, utf8.data(), len, nullptr, nullptr);
                names.push_back(LowerAscii(std::move(utf8)));
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
#endif
    return names;
}

#ifdef _WIN32

namespace {

constexpr wchar_t kControlPipeName[] = L"\\\\.\\pipe\\TPFanCtrl3Control";

const GUID kGuidConsoleDisplayStateLocal = {
    0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}
};

using PowerRegFn = DWORD(WINAPI*)(ULONG, HANDLE, PVOID*);
using PowerUnregFn = DWORD(WINAPI*)(PVOID);
using SuspendCallbackFn = ULONG(CALLBACK*)(PVOID, ULONG, PVOID);

#ifndef DEVICE_NOTIFY_CALLBACK
constexpr ULONG kDeviceNotifyCallbackFlag = 2u;
#else
constexpr ULONG kDeviceNotifyCallbackFlag = DEVICE_NOTIFY_CALLBACK;
#endif

struct LocalSuspendRegParams {
    SuspendCallbackFn Callback;
    PVOID Context;
};

} // namespace

ModernStandbyMonitor::~ModernStandbyMonitor() {
    Detach();
}

ULONG CALLBACK ModernStandbyMonitor::SuspendResumeCallback(PVOID context, ULONG type, PVOID /*setting*/) {
    auto* self = static_cast<ModernStandbyMonitor*>(context);
    if (self && self->hostHwnd_) {
        if (type == PBT_APMSUSPEND || type == PBT_APMRESUMEAUTOMATIC || type == PBT_APMRESUMESUSPEND) {
            PostMessageW(self->hostHwnd_, WM_POWERBROADCAST, static_cast<WPARAM>(type), 0);
        }
    }
    return ERROR_SUCCESS;
}

bool ModernStandbyMonitor::Attach(HWND hostHwnd) {
    Detach();
    if (!hostHwnd) return false;
    hostHwnd_ = hostHwnd;

    displayNotifyHandle_ = RegisterPowerSettingNotification(
        hostHwnd_, &kGuidConsoleDisplayStateLocal, DEVICE_NOTIFY_WINDOW_HANDLE);

    if (HMODULE hPowr = GetModuleHandleW(L"powrprof.dll"); hPowr || (hPowr = LoadLibraryW(L"powrprof.dll")) != nullptr) {
        auto regFn = reinterpret_cast<PowerRegFn>(
            reinterpret_cast<void*>(GetProcAddress(hPowr, "PowerRegisterSuspendResumeNotification")));
        if (regFn) {
            LocalSuspendRegParams params{SuspendResumeCallback, this};
            regFn(kDeviceNotifyCallbackFlag, &params, &suspendNotifyHandle_);
        }
    }

    attached_ = (displayNotifyHandle_ != nullptr) || (suspendNotifyHandle_ != nullptr);
    return attached_;
}

void ModernStandbyMonitor::Detach() {
    if (suspendNotifyHandle_) {
        if (HMODULE hPowr = GetModuleHandleW(L"powrprof.dll")) {
            auto unregFn = reinterpret_cast<PowerUnregFn>(
                reinterpret_cast<void*>(GetProcAddress(hPowr, "PowerUnregisterSuspendResumeNotification")));
            if (unregFn) {
                unregFn(suspendNotifyHandle_);
            }
        }
        suspendNotifyHandle_ = nullptr;
    }
    if (displayNotifyHandle_) {
        UnregisterPowerSettingNotification(displayNotifyHandle_);
        displayNotifyHandle_ = nullptr;
    }
    hostHwnd_ = nullptr;
    attached_ = false;
}

ControlPipeServer::~ControlPipeServer() {
    Stop();
}

bool ControlPipeServer::Start(HWND dispatchHwnd, UINT dispatchMsg, CommandHandler handler) {
    Stop();
    dispatchHwnd_ = dispatchHwnd;
    dispatchMsg_ = dispatchMsg;
    handler_ = std::move(handler);
    InitializeCriticalSection(&cs_);
    csInit_ = true;

    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    reqEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    doneEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!stopEvent_ || !reqEvent_ || !doneEvent_) {
        Stop();
        return false;
    }

    thread_ = CreateThread(nullptr, 0, ServerThreadProc, this, 0, nullptr);
    if (!thread_) {
        Stop();
        return false;
    }
    return true;
}

void ControlPipeServer::Stop() {
    if (stopEvent_) {
        SetEvent(stopEvent_);
    }
    if (doneEvent_) {
        SetEvent(doneEvent_);
    }
    // Wake ConnectNamedPipe by performing a quick dummy open if thread still active.
    if (thread_) {
        HANDLE dummy = CreateFileW(kControlPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
        if (dummy != INVALID_HANDLE_VALUE) CloseHandle(dummy);
        if (WaitForSingleObject(thread_, 2000) == WAIT_TIMEOUT) {
            TerminateThread(thread_, 0);
        }
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (stopEvent_) { CloseHandle(stopEvent_); stopEvent_ = nullptr; }
    if (reqEvent_) { CloseHandle(reqEvent_); reqEvent_ = nullptr; }
    if (doneEvent_) { CloseHandle(doneEvent_); doneEvent_ = nullptr; }
    if (csInit_) { DeleteCriticalSection(&cs_); csInit_ = false; }
}

void ControlPipeServer::ProcessPendingOnUiThread() {
    if (!csInit_) return;
    std::string req;
    EnterCriticalSection(&cs_);
    req = pendingRequest_;
    LeaveCriticalSection(&cs_);

    std::string resp = handler_ ? handler_(req) : "ERROR: no handler";
    EnterCriticalSection(&cs_);
    pendingResponse_ = std::move(resp);
    LeaveCriticalSection(&cs_);
    if (doneEvent_) SetEvent(doneEvent_);
}

DWORD WINAPI ControlPipeServer::ServerThreadProc(LPVOID param) {
    auto* self = static_cast<ControlPipeServer*>(param);
    if (!self) return 0;

    // Restrict pipe access to Administrators (BA), SYSTEM (SY), and Creator Owner (CO).
    PSECURITY_DESCRIPTOR pSd = nullptr;
    SECURITY_ATTRIBUTES sa{};
    LPSECURITY_ATTRIBUTES pSa = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;GA;;;BA)(A;;GA;;;SY)(A;;GRGW;;;CO)",
            SDDL_REVISION_1, &pSd, nullptr)) {
        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = pSd;
        sa.bInheritHandle = FALSE;
        pSa = &sa;
    }

    while (WaitForSingleObject(self->stopEvent_, 0) == WAIT_TIMEOUT) {
        HANDLE pipe = CreateNamedPipeW(
            kControlPipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            1, 4096, 4096, 1000, pSa);
        if (pipe == INVALID_HANDLE_VALUE) {
            Sleep(250);
            continue;
        }

        const BOOL connected = ConnectNamedPipe(pipe, nullptr) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
        if (connected && WaitForSingleObject(self->stopEvent_, 0) == WAIT_TIMEOUT) {
            char buf[2048]{};
            DWORD readBytes = 0;
            if (ReadFile(pipe, buf, sizeof(buf) - 1, &readBytes, nullptr) && readBytes > 0) {
                EnterCriticalSection(&self->cs_);
                self->pendingRequest_.assign(buf, readBytes);
                self->pendingResponse_.clear();
                LeaveCriticalSection(&self->cs_);

                ResetEvent(self->doneEvent_);
                if (self->dispatchHwnd_ && PostMessageW(self->dispatchHwnd_, self->dispatchMsg_, 0, 0)) {
                    HANDLE waiters[2]{self->stopEvent_, self->doneEvent_};
                    const DWORD wr = WaitForMultipleObjects(2, waiters, FALSE, 3000);
                    std::string out = "ERROR: command timeout";
                    if (wr == WAIT_OBJECT_0 + 1) {
                        EnterCriticalSection(&self->cs_);
                        out = self->pendingResponse_;
                        LeaveCriticalSection(&self->cs_);
                    }
                    DWORD written = 0;
                    (void)WriteFile(pipe, out.data(), static_cast<DWORD>(out.size()), &written, nullptr);
                }
            }
        }
        FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }

    if (pSd) LocalFree(pSd);
    return 0;
}

bool SendControlPipeCommand(const std::string& commandLine, std::string& outResponse, unsigned long timeoutMs) {
    outResponse.clear();
    if (!WaitNamedPipeW(kControlPipeName, timeoutMs)) {
        return false;
    }
    HANDLE pipe = CreateFileW(kControlPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD mode = PIPE_READMODE_MESSAGE;
    SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr);

    DWORD written = 0;
    if (!WriteFile(pipe, commandLine.data(), static_cast<DWORD>(commandLine.size()), &written, nullptr)) {
        CloseHandle(pipe);
        return false;
    }
    char buf[4096]{};
    DWORD readBytes = 0;
    const BOOL ok = ReadFile(pipe, buf, sizeof(buf) - 1, &readBytes, nullptr);
    CloseHandle(pipe);
    if (!ok) return false;
    outResponse.assign(buf, readBytes);
    return true;
}

#endif

} // namespace tpfan
