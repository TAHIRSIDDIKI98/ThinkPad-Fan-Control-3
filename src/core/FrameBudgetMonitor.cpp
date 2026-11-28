#include "FrameBudgetMonitor.hpp"

#include <algorithm>
#include <cstdio>

namespace tpfan {

void FrameBudgetMonitor::RecordFrame(
    double frameMs,
    double renderMs,
    double presentMs,
    const std::string& timestampStr,
    const std::string& contextTag) {
    const double safeFrame = std::max(0.01, frameMs);
    const double safeRender = std::max(0.0, renderMs);
    const double safePresent = std::max(0.0, presentMs);

    lastFrameMs_ = safeFrame;
    lastRenderMs_ = safeRender;
    lastPresentMs_ = safePresent;
    totalFrames_++;

    windowMs_[windowCursor_] = safeFrame;
    windowCursor_ = (windowCursor_ + 1) % kWindowSize;
    if (windowCount_ < kWindowSize) {
        windowCount_++;
    }

    if (safeFrame > kBudgetMs) {
        droppedFrames_++;
        const double instFps = 1000.0 / safeFrame;
        char buf[256];
        std::snprintf(
            buf, sizeof(buf),
            "[%s] FRAME_DROP total=%.2fms (budget=%.2fms) render=%.2fms present=%.2fms fps=%.1f [%s]",
            timestampStr.empty() ? "-" : timestampStr.c_str(),
            safeFrame, kBudgetMs, safeRender, safePresent, instFps,
            contextTag.empty() ? "HUD" : contextTag.c_str());
        pendingDropLogs_.emplace_back(buf);
        if (pendingDropLogs_.size() > 128) {
            pendingDropLogs_.erase(pendingDropLogs_.begin());
        }
    }
}

void FrameBudgetMonitor::Reset() {
    windowMs_.fill(0.0);
    windowCount_ = 0;
    windowCursor_ = 0;
    lastFrameMs_ = 0.0;
    lastRenderMs_ = 0.0;
    lastPresentMs_ = 0.0;
    totalFrames_ = 0;
    droppedFrames_ = 0;
    pendingDropLogs_.clear();
}

FrameBudgetStats FrameBudgetMonitor::Stats() const noexcept {
    FrameBudgetStats st;
    st.lastFrameMs = lastFrameMs_;
    st.lastRenderMs = lastRenderMs_;
    st.lastPresentMs = lastPresentMs_;
    st.totalFrames = totalFrames_;
    st.droppedFrames = droppedFrames_;

    if (windowCount_ == 0) {
        st.fps = 60.0;
        st.avgFrameMs = 0.0;
        st.maxFrameMs = 0.0;
        return st;
    }

    double sum = 0.0;
    double maxV = 0.0;
    for (size_t i = 0; i < windowCount_; ++i) {
        sum += windowMs_[i];
        if (windowMs_[i] > maxV) maxV = windowMs_[i];
    }
    st.avgFrameMs = sum / static_cast<double>(windowCount_);
    st.maxFrameMs = maxV;
    // Direct2D SwapChain Present(0, 0) measures active pipeline frame work; cap reported
    // display-budget rate at 60.0 FPS when work stays inside the 16.67 ms 60Hz budget.
    st.fps = (st.avgFrameMs <= kBudgetMs) ? 60.0 : (1000.0 / st.avgFrameMs);
    return st;
}

std::vector<std::string> FrameBudgetMonitor::ConsumePendingDropLogs() {
    std::vector<std::string> out;
    out.swap(pendingDropLogs_);
    return out;
}

} // namespace tpfan
