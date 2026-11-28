#pragma once

#include "Types.hpp"
#include "ThermalFeatures.hpp"
#include "../hal/IEcTransport.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace tpfan {

inline constexpr size_t kTelemetryLogHistoryLimit = 100;

class TelemetryLogRingBuffer {
public:
    void Push(std::string entry) {
        slots_[writeIndex_] = std::move(entry);
        writeIndex_ = (writeIndex_ + 1) % kTelemetryLogHistoryLimit;
        if (count_ < kTelemetryLogHistoryLimit) {
            ++count_;
        }
    }

    [[nodiscard]] size_t Size() const noexcept { return count_; }

    void CopyChronological(std::vector<std::string>& out) const {
        out.clear();
        if (out.capacity() < count_) {
            out.reserve(kTelemetryLogHistoryLimit);
        }
        const size_t start = (count_ < kTelemetryLogHistoryLimit) ? 0 : writeIndex_;
        for (size_t i = 0; i < count_; ++i) {
            out.push_back(slots_[(start + i) % kTelemetryLogHistoryLimit]);
        }
    }

private:
    std::array<std::string, kTelemetryLogHistoryLimit> slots_{};
    size_t writeIndex_ = 0;
    size_t count_ = 0;
};

class SmartCurveEngine {
public:
    SmartCurveEngine(AppConfig config, std::shared_ptr<IEcTransport> transport);

    void UpdateConfig(const AppConfig& config);
    const AppConfig& Config() const { return config_; }

    void SetMode(FanMode mode);
    void SetSmartProfile(int index); // 0 = SM1, 1 = SM2
    void SetManualLevel(int level);
    void SetFanManualLevel(int fanIndex, int level);
    void SetManualFansLinked(bool linked);
    void SetShowAll(bool showAll);
    std::string ToggleIgnoreSensor(const std::string& sensorName);
    void AdjustSensorOffset(int sensorIndex, int delta);
    void ResetPeaks();
    void SetFanCount(int fanCount);
    bool SetPowerSource(bool onAcPower, const ThinkPadModelProfile& model);
    void SetTransport(std::shared_ptr<IEcTransport> transport, bool sandboxActive);
    void SetSandboxWorkloadState(int cpuPct, int gpuPct, int ambientC);
    void SetLastSavedIniTime(const std::string& ts);
    void SetFanSensorSource(int fanIndex, const std::string& source);
    void SetHostStatus(bool isElevated, bool serviceInstalled, bool serviceRunning);
    void OnLidStateChanged(bool closed);
    void ToggleBluetooth();

    // v3.1 safety, ownership, status strip & intelligence hooks
    void SetModelVerification(bool verified, const std::string& evidence);
    void SetEcLayoutLabel(const std::string& label);
    void SetWritePermission(bool allowed);
    void SetWatchdogAlive(bool alive);
    void SetRequireWatchdogForDirectEc(bool required);
    void SetControlOwner(const std::string& owner);
    void SetPawnIoVersion(const std::string& version);
    void SetModernStandbyStatus(bool ready, const std::string& conflictWarning);
    void SetActiveProcessRule(const std::string& ruleLabel);
    void StartQuietTimer(int minutes);
    bool StartCalibration();
    void AbortCalibration(const std::string& reason);
    bool HasCompletedCalibrationUpdate();
    std::pair<std::array<int, 10>, std::array<int, 10>> ConsumeCompletedCalibration();

    // Executes one polling + evaluation + EC/WMI write cycle
    bool StepCycle(const std::string& timestampStr);

    const TelemetrySnapshot& Snapshot() const {
        if (logsDirty_) {
            logBuffer_.CopyChronological(snapshot_.logs);
            logsDirty_ = false;
        }
        return snapshot_;
    }

    // Drains newly generated log/CSV lines since last flush to disk
    std::vector<std::string> ConsumePendingFileLogs();
    std::vector<std::string> ConsumePendingCsvRows();

    static int EvaluateCurveStep(
        int targetTempC,
        int currentFanCtrl,
        int& lastLevelIdx,
        const std::vector<SmartLevelPoint>& curve,
        bool lev64Norm,
        bool forceResetToZero);

private:
    void RebuildCaches();
    void AppendLog(const std::string& timestampStr, const std::string& text);
    void AppendEmergencyLog(const std::string& timestampStr, const std::string& text);
    bool WriteFanCommand(const std::string& source, int fanIndex, int level, const std::string& timestampStr);
    static int ToInternalCelsius(int value, bool isFahrenheit);
    static int FromInternalCelsius(int celsius, bool isFahrenheit);

    AppConfig config_;
    std::shared_ptr<IEcTransport> transport_;
    mutable TelemetrySnapshot snapshot_;
    TelemetryLogRingBuffer logBuffer_;
    mutable bool logsDirty_ = false;
    std::array<int, 12> prevSensorTemps_{};
    std::array<bool, 12> cachedIgnoredSensors_{};
    std::array<bool, 12> cachedIsCpu_{};
    std::array<bool, 12> cachedIsGpu_{};
    std::vector<SmartLevelPoint> cachedCurve1_;
    std::vector<SmartLevelPoint> cachedCurve2_;
    std::vector<SmartLevelPoint> cachedFan2Curve1_;
    std::vector<SmartLevelPoint> cachedFan2Curve2_;
    int fanCount_ = 2;
    int fanStallCycles_ = 0;
    bool wasEmergencyActive_ = false;
    bool hasPowerState_ = false;
    bool finalSeen_ = false;

    // v3.1 safety gates & intelligence state
    bool cpuHoldArmed_ = false;
    bool modelVerified_ = false;
    bool writePermitted_ = true;
    bool requireWatchdogForDirectEc_ = false;
    bool unverifiedBlockLogged_ = false;
    bool watchdogBlockLogged_ = false;
    int driftStableCycles_ = 0;
    SmoothingState fan1Smoothing_{};
    SmoothingState fan2Smoothing_{};
    FanCalibrator calibrator_{};
    bool calibrationResultsPending_ = false;
};

} // namespace tpfan
