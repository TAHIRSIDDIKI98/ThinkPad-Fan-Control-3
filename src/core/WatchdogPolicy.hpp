#pragma once

namespace tpfan {

struct WatchdogDecisionInput {
    long long nowMs = 0;
    long long lastHeartbeatMs = 0;
    bool cleanExit = false;
    bool parentAlive = true;
    int timeoutMs = 5000;
};

enum class WatchdogAction {
    KeepWaiting,
    RestoreAndExit,
    ExitCleanly
};

[[nodiscard]] constexpr WatchdogAction DecideWatchdogAction(const WatchdogDecisionInput& in) noexcept {
    if (in.cleanExit) {
        return WatchdogAction::ExitCleanly;
    }
    if (!in.parentAlive) {
        return WatchdogAction::RestoreAndExit;
    }
    const long long elapsed = in.nowMs - in.lastHeartbeatMs;
    if (elapsed >= static_cast<long long>(in.timeoutMs)) {
        return WatchdogAction::RestoreAndExit;
    }
    return WatchdogAction::KeepWaiting;
}

} // namespace tpfan
