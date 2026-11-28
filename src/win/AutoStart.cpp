#include "AutoStart.hpp"

#include <string>

namespace tpfan {

#ifdef _WIN32

namespace {

constexpr wchar_t kTaskName[] = L"TPFanCtrl3";

bool RunSchtasks(const std::wstring& args, DWORD& outExitCode) {
    outExitCode = 1;
    wchar_t sysDir[MAX_PATH]{};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    std::wstring exe = std::wstring(sysDir) + L"\\schtasks.exe";
    std::wstring cmd = L"\"" + exe + L"\" " + args;

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        outExitCode = GetLastError();
        return false;
    }

    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    outExitCode = code;
    return code == 0;
}

void ReportFailure(HWND owner, const wchar_t* verb, DWORD code) {
    if (!owner) return;
    const std::wstring msg =
        std::wstring(L"Failed to ") + verb +
        L" Windows logon auto-start task (TPFanCtrl3).\n\nschtasks.exe exit code: " +
        std::to_wstring(code) +
        L"\nAdministrator privileges are required for Highest-Privileges scheduled tasks.";
    MessageBoxW(owner, msg.c_str(), L"TPFanCtrl3 Auto-Start", MB_OK | MB_ICONERROR);
}

} // namespace

bool IsAutoStartEnabled() {
    DWORD code = 1;
    return RunSchtasks(std::wstring(L"/Query /TN ") + kTaskName, code);
}

bool SetAutoStart(bool enable, HWND owner) {
    DWORD code = 1;
    if (enable) {
        wchar_t exePath[1024]{};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
        if (len == 0 || len >= static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0]))) {
            ReportFailure(owner, L"locate", GetLastError());
            return false;
        }
        const std::wstring args =
            std::wstring(L"/Create /F /TN ") + kTaskName +
            L" /SC ONLOGON /RL HIGHEST /TR \"\\\"" + exePath + L"\\\"\"";
        if (!RunSchtasks(args, code)) {
            ReportFailure(owner, L"create", code);
            return false;
        }
        if (!IsAutoStartEnabled()) {
            ReportFailure(owner, L"verify", 1);
            return false;
        }
        return true;
    } else {
        if (!IsAutoStartEnabled()) {
            return true;
        }
        const std::wstring args = std::wstring(L"/Delete /F /TN ") + kTaskName;
        if (!RunSchtasks(args, code)) {
            ReportFailure(owner, L"remove", code);
            return false;
        }
        if (IsAutoStartEnabled()) {
            ReportFailure(owner, L"verify removal of", 1);
            return false;
        }
        return true;
    }
}

#else

bool IsAutoStartEnabled() {
    return false;
}

#endif

} // namespace tpfan
