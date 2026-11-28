#pragma once

#include "Types.hpp"
#include "../hal/IEcTransport.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace tpfan {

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

    // Executes one polling + evaluation + EC/WMI write cycle
    bool StepCycle(const std::string& timestampStr);

    const TelemetrySnapshot& Snapshot() const { return snapshot_; }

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
    TelemetrySnapshot snapshot_;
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
};

} // namespace tpfan
