#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tpfan {

struct FrameBudgetStats {
    double fps = 60.0;
    double lastFrameMs = 0.0;
    double lastRenderMs = 0.0;
    double lastPresentMs = 0.0;
    double avgFrameMs = 0.0;
    double maxFrameMs = 0.0;
    std::uint64_t totalFrames = 0;
    std::uint64_t droppedFrames = 0;
};

// Monitors Direct2D frame work against the 60fps (16.67ms) frame budget
// and queues formatted diagnostic records whenever an active frame overruns.
class FrameBudgetMonitor {
public:
    static constexpr double kBudgetMs = 1000.0 / 60.0; // 16.6667 ms

    void RecordFrame(
        double frameMs,
        double renderMs,
        double presentMs,
        const std::string& timestampStr,
        const std::string& contextTag);

    void Reset();

    FrameBudgetStats Stats() const noexcept;
    std::vector<std::string> ConsumePendingDropLogs();

private:
    static constexpr size_t kWindowSize = 60;

    std::array<double, kWindowSize> windowMs_{};
    size_t windowCount_ = 0;
    size_t windowCursor_ = 0;

    double lastFrameMs_ = 0.0;
    double lastRenderMs_ = 0.0;
    double lastPresentMs_ = 0.0;
    std::uint64_t totalFrames_ = 0;
    std::uint64_t droppedFrames_ = 0;
    std::vector<std::string> pendingDropLogs_;
};

} // namespace tpfan
