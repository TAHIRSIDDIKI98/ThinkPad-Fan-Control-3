#pragma once

#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

class WatchdogController {
public:
    WatchdogController() = default;
    ~WatchdogController();

#ifdef _WIN32
    bool Start(int fanCount, const std::string& modelId, bool isService = false);
    void Pulse();
    void StopCleanly();
    bool IsAlive() const;
#else
    bool Start(int, const std::string&, bool = false) { return false; }
    void Pulse() {}
    void StopCleanly() {}
    bool IsAlive() const { return false; }
#endif

private:
#ifdef _WIN32
    HANDLE heartbeatEvent_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    HANDLE childProcess_ = nullptr;
    DWORD parentPid_ = 0;
#endif
};

// Child process entrypoint invoked for `--watchdog` / `-w`.
int RunWatchdogProcess(
    unsigned long parentPid,
    int fanCount,
    const std::string& modelId,
    const std::string& logDirUtf8);

} // namespace tpfan
