#include "SmartCurveEngine.hpp"
#include "EcMemoryMap.hpp"
#include "ModelDatabase.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <ranges>
#include <sstream>

namespace tpfan {

namespace {

constexpr std::array<uint8_t, 12> kSensorAddresses = {
    0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F, 0xC0, 0xC1, 0xC2, 0xC3
};

std::string ToLower(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool IsIgnoredSensor(const std::string& ignoreCsv, const std::string& sensorName) {
    if (sensorName.empty() || ignoreCsv.empty()) return false;
    std::string paddedList = "|" + ToLower(ignoreCsv) + "|";
    std::ranges::replace(paddedList, ',', '|');
    const std::string needle = "|" + ToLower(sensorName) + "|";
    return paddedList.contains(needle);
}

std::string FormatHexByte(uint8_t v) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "0x%02x", v);
    return buf;
}

} // namespace

SmartCurveEngine::SmartCurveEngine(AppConfig config, std::shared_ptr<IEcTransport> transport)
    : config_(std::move(config)), transport_(std::move(transport)) {
    if (config_.activeMode == 3) {
        snapshot_.currentMode = FanMode::Manual;
    } else if (config_.activeMode == 2) {
        snapshot_.currentMode = FanMode::Smart;
    } else {
        snapshot_.currentMode = FanMode::Bios;
    }
    snapshot_.previousMode = snapshot_.currentMode;
    snapshot_.manualSpeedFan1 = std::clamp(config_.manFanSpeed, 0, 255);
    snapshot_.manualSpeedFan2 = config_.manualFansLinked
        ? snapshot_.manualSpeedFan1
        : std::clamp(config_.manFanSpeed2, 0, 255);
    snapshot_.manualSpeedInput = snapshot_.manualSpeedFan1;
    snapshot_.manualFansLinked = config_.manualFansLinked;

    for (int i = 0; i < 12; ++i) {
        snapshot_.sensors[static_cast<size_t>(i)].index = i;
        snapshot_.sensors[static_cast<size_t>(i)].ecAddr = kSensorAddresses[static_cast<size_t>(i)];
        snapshot_.sensors[static_cast<size_t>(i)].name = config_.sensorNames[static_cast<size_t>(i)];
    }

    if (transport_) {
        snapshot_.activeTransport = transport_->Tier();
        snapshot_.transportLabel = transport_->Name();
        snapshot_.activeCtrlPort = transport_->ActualCtrlPort();
        snapshot_.activeDataPort = transport_->ActualDataPort();
        snapshot_.bluetoothSupported = transport_->SupportsBluetoothControl();
        snapshot_.lastHardwareDetail = transport_->LastErrorDetail();
    }
    snapshot_.tempHistory.reserve(61);
    snapshot_.fan1RpmHistory.reserve(61);
    snapshot_.fan2RpmHistory.reserve(61);
    snapshot_.logs.reserve(152);
    snapshot_.emergencyLog.reserve(42);
    snapshot_.csvRows.reserve(502);
    RebuildCaches();
}

void SmartCurveEngine::RebuildCaches() {
    auto eqAsciiCI = [](std::string_view a, std::string_view b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) !=
                std::tolower(static_cast<unsigned char>(b[i]))) {
                return false;
            }
        }
        return true;
    };

    for (size_t i = 0; i < 12; ++i) {
        const auto& sname = config_.sensorNames[i];
        cachedIgnoredSensors_[i] = IsIgnoredSensor(config_.ignoreSensors, sname);
        cachedIsCpu_[i] = eqAsciiCI(sname, "cpu");
        cachedIsGpu_[i] = eqAsciiCI(sname, "gpu");
    }

    auto convertCurve = [&](const std::vector<SmartLevelPoint>& src, std::vector<SmartLevelPoint>& dst) {
        dst.clear();
        dst.reserve(src.size());
        for (const auto& pt : src) {
            SmartLevelPoint c = pt;
            if (config_.fahrenheit) {
                c.tempC = ToInternalCelsius(pt.tempC, true);
                c.hystUp = tpfan::ToInternalDeltaC(pt.hystUp, true);
                c.hystDown = tpfan::ToInternalDeltaC(pt.hystDown, true);
            }
            dst.push_back(c);
        }
    };

    convertCurve(config_.smartLevels1, cachedCurve1_);
    convertCurve(config_.smartLevels2, cachedCurve2_);
    convertCurve(config_.fan2SmartLevels1, cachedFan2Curve1_);
    convertCurve(config_.fan2SmartLevels2, cachedFan2Curve2_);
}

void SmartCurveEngine::UpdateConfig(const AppConfig& config) {
    config_ = config;
    snapshot_.lastSmartLevel1 = -1;
    snapshot_.lastSmartLevel2 = -1;
    snapshot_.manualSpeedFan1 = std::clamp(config_.manFanSpeed, 0, 255);
    snapshot_.manualSpeedFan2 = config_.manualFansLinked
        ? snapshot_.manualSpeedFan1
        : std::clamp(config_.manFanSpeed2, 0, 255);
    snapshot_.manualSpeedInput = snapshot_.manualSpeedFan1;
    snapshot_.manualFansLinked = config_.manualFansLinked;
    for (int i = 0; i < 12; ++i) {
        snapshot_.sensors[static_cast<size_t>(i)].name = config_.sensorNames[static_cast<size_t>(i)];
    }
    RebuildCaches();
}

void SmartCurveEngine::SetMode(FanMode mode) {
    if (config_.activeMode == 0 && !finalSeen_) {
        config_.activeMode = (mode == FanMode::Manual) ? 3 : ((mode == FanMode::Smart) ? 2 : 1);
        AppendLog("", "Passive monitor mode (Active=0) -> promoted to active fan control.");
    }
    snapshot_.currentMode = mode;
    snapshot_.lastSmartLevel1 = -1;
    snapshot_.lastSmartLevel2 = -1;
}

void SmartCurveEngine::SetSmartProfile(int index) {
    if (config_.activeMode == 0 && !finalSeen_) {
        config_.activeMode = 2;
        AppendLog("", "Passive monitor mode (Active=0) -> promoted to Smart Mode.");
    }
    const int clamped = (index == 1) ? 1 : 0;
    if (snapshot_.smartProfileIndex != clamped) {
        snapshot_.smartProfileIndex = clamped;
        snapshot_.lastSmartLevel1 = -1;
        snapshot_.lastSmartLevel2 = -1;
        AppendLog("", std::string("Activation of Fan Control Profile '") +
                        (clamped == 0 ? config_.menuLabelSm1 : config_.menuLabelSm2) + "'");
    }
    snapshot_.currentMode = FanMode::Smart;
}

void SmartCurveEngine::SetManualLevel(int level) {
    SetFanManualLevel(0, level);
}

void SmartCurveEngine::SetFanManualLevel(int fanIndex, int level) {
    if (config_.activeMode == 0 && !finalSeen_) {
        config_.activeMode = 3;
        AppendLog("", "Passive monitor mode (Active=0) -> promoted to Manual Mode.");
    }
    const int clamped = std::clamp(level, 0, 255);
    if (snapshot_.manualFansLinked || fanIndex == 0) {
        snapshot_.manualSpeedFan1 = clamped;
        snapshot_.manualSpeedInput = clamped;
        config_.manFanSpeed = clamped;
        if (snapshot_.manualFansLinked) {
            snapshot_.manualSpeedFan2 = clamped;
            config_.manFanSpeed2 = clamped;
        }
    } else {
        snapshot_.manualSpeedFan2 = clamped;
        config_.manFanSpeed2 = clamped;
    }
}

void SmartCurveEngine::SetManualFansLinked(bool linked) {
    snapshot_.manualFansLinked = linked;
    config_.manualFansLinked = linked;
    if (linked) {
        snapshot_.manualSpeedFan2 = snapshot_.manualSpeedFan1;
        config_.manFanSpeed2 = snapshot_.manualSpeedFan1;
    }
}

void SmartCurveEngine::SetShowAll(bool showAll) {
    config_.showAll = showAll;
}

std::string SmartCurveEngine::ToggleIgnoreSensor(const std::string& sensorName) {
    const std::string target = ToLower(sensorName);
    if (target.empty()) return config_.ignoreSensors;

    std::vector<std::string> tokens;
    std::stringstream ss(config_.ignoreSensors);
    std::string tok;
    bool removed = false;
    while (std::getline(ss, tok, ',')) {
        std::string clean = ToLower(tok);
        clean.erase(std::remove_if(clean.begin(), clean.end(), [](unsigned char c) {
            return std::isspace(c) != 0;
        }), clean.end());
        if (clean.empty()) continue;
        if (clean == target) {
            removed = true;
            continue;
        }
        tokens.push_back(clean);
    }
    if (!removed) {
        tokens.push_back(target);
    }

    std::string joined;
    for (size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0) joined += ",";
        joined += tokens[i];
    }
    config_.ignoreSensors = joined;
    RebuildCaches();
    AppendLog("", std::string("Sensor '") + target + "' " + (removed ? "restored to thermal max" : "ignored in IgnoreSensors"));
    return config_.ignoreSensors;
}

void SmartCurveEngine::AdjustSensorOffset(int sensorIndex, int delta) {
    if (sensorIndex < 0 || sensorIndex >= 12) return;
    auto& off = config_.sensorOffsets[static_cast<size_t>(sensorIndex)];
    off.offs = std::clamp(off.offs + delta, -15, 15);
    snapshot_.sensors[static_cast<size_t>(sensorIndex)].appliedOffset = off.offs;
    AppendLog("", "Sensor " + config_.sensorNames[static_cast<size_t>(sensorIndex)] +
                  " offset -> " + std::to_string(off.offs) + (config_.fahrenheit ? " F" : " C"));
}

void SmartCurveEngine::ResetPeaks() {
    snapshot_.fan1PeakRpm = snapshot_.fan1Rpm;
    snapshot_.fan2PeakRpm = snapshot_.fan2Rpm;
    for (auto& s : snapshot_.sensors) {
        s.peakTempC = s.active ? s.biasedTempC : 0;
    }
    AppendLog("", "Session thermal & RPM peak-hold counters reset.");
}

void SmartCurveEngine::SetFanCount(int fanCount) {
    fanCount_ = std::clamp(fanCount, 1, 2);
}

bool SmartCurveEngine::SetPowerSource(bool onAcPower, const ThinkPadModelProfile& model) {
    fanCount_ = std::clamp(model.fanCount, 1, 2);
    const bool changed = !hasPowerState_ || (snapshot_.onAcPower != onAcPower);
    hasPowerState_ = true;
    snapshot_.onAcPower = onAcPower;
    if (!changed || !config_.autoPowerSwitch) return false;

    const ThermalProfileKind targetProf = onAcPower
        ? config_.acThermalProfile
        : config_.batteryThermalProfile;
    if (config_.thermalProfile == targetProf) return false;

    // Preserve user sensor customizations, logging, UI style & transport preferences
    const auto savedOffsets = config_.sensorOffsets;
    const auto savedIgnore = config_.ignoreSensors;
    const auto savedLogFile = config_.log2File;
    const auto savedLogCsv = config_.log2Csv;
    const auto savedAutoPower = config_.autoPowerSwitch;
    const auto savedAcProf = config_.acThermalProfile;
    const auto savedBatProf = config_.batteryThermalProfile;
    const auto savedFahr = config_.fahrenheit;
    const auto savedUi = config_.uiStyle;
    const auto savedTransport = config_.transportPreference;
    const auto savedCriticalTemp = config_.criticalTempC;
    const auto savedUseTwr = config_.useTwr;

    ModelDatabase::ApplyModelPreset(config_, model, targetProf);
    config_.sensorOffsets = savedOffsets;
    config_.ignoreSensors = savedIgnore;
    config_.log2File = savedLogFile;
    config_.log2Csv = savedLogCsv;
    config_.autoPowerSwitch = savedAutoPower;
    config_.acThermalProfile = savedAcProf;
    config_.batteryThermalProfile = savedBatProf;
    config_.fahrenheit = savedFahr;
    config_.uiStyle = savedUi;
    config_.transportPreference = savedTransport;
    config_.criticalTempC = savedCriticalTemp;
    config_.useTwr = savedUseTwr;

    snapshot_.lastSmartLevel1 = -1;
    snapshot_.lastSmartLevel2 = -1;
    RebuildCaches();
    AppendLog("", std::string("Power source -> ") + (onAcPower ? "AC Mains" : "Battery") +
                  " · Switched profile to " + ThermalProfileToString(targetProf));
    return true;
}

void SmartCurveEngine::SetTransport(std::shared_ptr<IEcTransport> transport, bool sandboxActive) {
    transport_ = std::move(transport);
    snapshot_.sandboxActive = sandboxActive;
    snapshot_.lastSmartLevel1 = -1;
    snapshot_.lastSmartLevel2 = -1;
    if (transport_) {
        snapshot_.activeTransport = transport_->Tier();
        snapshot_.transportLabel = transport_->Name();
        snapshot_.activeCtrlPort = transport_->ActualCtrlPort();
        snapshot_.activeDataPort = transport_->ActualDataPort();
        snapshot_.bluetoothSupported = transport_->SupportsBluetoothControl();
        snapshot_.lastHardwareDetail = transport_->LastErrorDetail();
        AppendLog("", std::string("Transport switched -> ") + snapshot_.transportLabel);
    }
}

void SmartCurveEngine::SetSandboxWorkloadState(int cpuPct, int gpuPct, int ambientC) {
    snapshot_.simCpuLoadPct = std::clamp(cpuPct, 0, 100);
    snapshot_.simGpuLoadPct = std::clamp(gpuPct, 0, 100);
    snapshot_.simAmbientC = std::clamp(ambientC, 15, 40);
}

void SmartCurveEngine::SetLastSavedIniTime(const std::string& ts) {
    snapshot_.lastSavedIniTime = ts;
}

void SmartCurveEngine::SetHostStatus(bool isElevated, bool serviceInstalled, bool serviceRunning) {
    snapshot_.isElevated = isElevated;
    snapshot_.serviceInstalled = serviceInstalled;
    snapshot_.serviceRunning = serviceRunning;
}

void SmartCurveEngine::SetFanSensorSource(int fanIndex, const std::string& source) {
    std::string norm = ToLower(source);
    if (norm != "cpu" && norm != "gpu" && norm != "max") {
        norm = "max";
    }
    if (fanIndex == 0) {
        config_.fan1SensorSource = norm;
        snapshot_.lastSmartLevel1 = -1;
        AppendLog("", "Fan 1 thermal probe source -> " + norm);
    } else {
        config_.fan2SensorSource = norm;
        snapshot_.lastSmartLevel2 = -1;
        AppendLog("", "Fan 2 thermal probe source -> " + norm);
    }
}

void SmartCurveEngine::OnLidStateChanged(bool closed) {
    if (closed && !snapshot_.isLidClosed) {
        snapshot_.isLidClosed = true;
        snapshot_.modeBeforeLidClose = snapshot_.currentMode;
        snapshot_.currentMode = FanMode::Bios;
        snapshot_.previousMode = FanMode::Bios;
        AppendLog("", "Lid closed detected -> switching to BIOS Mode (0x80).");
        WriteFanCommand("Lid close", 0, 0x80, "");
        if (fanCount_ >= 2) {
            WriteFanCommand("Lid close", 1, 0x80, "");
        }
    } else if (!closed && snapshot_.isLidClosed) {
        snapshot_.isLidClosed = false;
        snapshot_.currentMode = snapshot_.modeBeforeLidClose;
        snapshot_.lastSmartLevel1 = -1;
        snapshot_.lastSmartLevel2 = -1;
        AppendLog("", "Lid opened detected -> restoring previous fan mode.");
    }
}

void SmartCurveEngine::ToggleBluetooth() {
    if (!transport_) return;
    if (!transport_->SupportsBluetoothControl()) {
        const std::string detail = transport_->LastErrorDetail();
        AppendLog("", "Bluetooth control unavailable on active transport" +
                      (detail.empty() ? "." : (" (" + detail + ")")));
        return;
    }
    snapshot_.bluetoothEnabled = transport_->ToggleBluetooth(config_.bluetoothEdr);
    AppendLog("", std::string("Bluetooth radio toggle -> ") + (snapshot_.bluetoothEnabled ? "ON" : "OFF"));
}

std::vector<std::string> SmartCurveEngine::ConsumePendingFileLogs() {
    std::vector<std::string> out;
    out.swap(snapshot_.pendingFileLogs);
    return out;
}

std::vector<std::string> SmartCurveEngine::ConsumePendingCsvRows() {
    std::vector<std::string> out;
    out.swap(snapshot_.pendingCsvRows);
    return out;
}

int SmartCurveEngine::ToInternalCelsius(int value, bool isFahrenheit) {
    return tpfan::ToInternalCelsius(value, isFahrenheit);
}

int SmartCurveEngine::FromInternalCelsius(int celsius, bool isFahrenheit) {
    return tpfan::FromInternalCelsius(celsius, isFahrenheit);
}

int SmartCurveEngine::EvaluateCurveStep(
    int targetTempC,
    int currentFanCtrl,
    int& lastLevelIdx,
    const std::vector<SmartLevelPoint>& curve,
    bool lev64Norm,
    bool forceResetToZero) {
    if (curve.empty()) return -1;

    int fanctrl = currentFanCtrl;
    int newfanctrl = -1;
    int levelIndex = -1;

    if ((fanctrl > 7 && (fanctrl != 64 || !lev64Norm)) || forceResetToZero) {
        newfanctrl = 0;
        levelIndex = 0;
        fanctrl = 0;
    }

    // Ramp upwards check
    for (int i = 0; i < static_cast<int>(curve.size()); ++i) {
        if (targetTempC >= curve[static_cast<size_t>(i)].tempC &&
            curve[static_cast<size_t>(i)].fanLevel >= fanctrl) {
            newfanctrl = curve[static_cast<size_t>(i)].fanLevel;
            levelIndex = i;
        }
    }

    // Ramp downwards check
    if (newfanctrl == -1) {
        for (int i = 0; i < static_cast<int>(curve.size()); ++i) {
            if (targetTempC <= curve[static_cast<size_t>(i)].tempC &&
                curve[static_cast<size_t>(i)].fanLevel < fanctrl) {
                newfanctrl = curve[static_cast<size_t>(i)].fanLevel;
                levelIndex = i;
                break;
            }
        }
    }

    if (newfanctrl != -1 && newfanctrl != currentFanCtrl && levelIndex >= 0) {
        const auto& newLevel = curve[static_cast<size_t>(levelIndex)];
        if (lastLevelIdx < 0 || lastLevelIdx >= static_cast<int>(curve.size())) {
            lastLevelIdx = levelIndex;
            return newfanctrl;
        }

        if (targetTempC < curve[static_cast<size_t>(lastLevelIdx)].tempC) {
            if (targetTempC > newLevel.tempC - newLevel.hystDown) {
                return -1; // still inside cooling hysteresis band
            }
        } else {
            if (targetTempC < newLevel.tempC + newLevel.hystUp) {
                return -1; // still inside rising hysteresis band
            }
        }

        lastLevelIdx = levelIndex;
        return newfanctrl;
    }

    return -1;
}

bool SmartCurveEngine::StepCycle(const std::string& timestampStr) {
    if (!transport_) return false;

    EcRawState raw;
    const bool readOk = transport_->ReadTelemetry(raw);
    snapshot_.activeCtrlPort = transport_->ActualCtrlPort();
    snapshot_.activeDataPort = transport_->ActualDataPort();
    snapshot_.bluetoothSupported = transport_->SupportsBluetoothControl();
    snapshot_.lastHardwareDetail = transport_->LastErrorDetail();

    if (!readOk || !raw.valid) {
        snapshot_.readErrorCount++;
        const int emergencyErrThresh = std::min(3, std::max(1, config_.maxReadErrors));
        AppendLog(timestampStr, "EC read error #" + std::to_string(snapshot_.readErrorCount) +
                                    "/" + std::to_string(config_.maxReadErrors));
        if (snapshot_.readErrorCount >= emergencyErrThresh) {
            snapshot_.fanHardwareFailure = true;
            snapshot_.emergencyActive = true;
            snapshot_.emergencyReason = "EC TELEMETRY READ FAILURE (#" +
                                        std::to_string(snapshot_.readErrorCount) + "/" +
                                        std::to_string(config_.maxReadErrors) + ")";
            AppendEmergencyLog(timestampStr, "EC-BUS FAULT: Telemetry read failed (#" +
                                                 std::to_string(snapshot_.readErrorCount) + ") — standby fail-safe armed");
            wasEmergencyActive_ = true;
        }
        if (snapshot_.readErrorCount >= config_.maxReadErrors) {
            AppendLog(timestampStr, "MaxReadErrors reached -> reverting to BIOS mode (0x80).");
            AppendEmergencyLog(timestampStr, "EMERGENCY: MaxReadErrors exceeded -> forcing BIOS 0x80 recovery");
            snapshot_.currentMode = FanMode::Bios;
            snapshot_.previousMode = FanMode::Bios;
            WriteFanCommand("ErrorFailSafe", 0, 0x80, timestampStr);
            if (fanCount_ >= 2) {
                WriteFanCommand("ErrorFailSafe", 1, 0x80, timestampStr);
            }
            snapshot_.readErrorCount = 0;
        }
        return false;
    }

    snapshot_.readErrorCount = 0;
    snapshot_.fan1Ctrl = raw.fan1Ctrl;
    snapshot_.fan2Ctrl = raw.fan2Ctrl;
    snapshot_.fan1Rpm = raw.fan1Rpm;
    snapshot_.fan2Rpm = raw.fan2Rpm;
    snapshot_.fan1PeakRpm = std::max(snapshot_.fan1PeakRpm, raw.fan1Rpm);
    snapshot_.fan2PeakRpm = std::max(snapshot_.fan2PeakRpm, raw.fan2Rpm);

    int maxTemp = 0;
    int imaxTemp = 0;
    int cpuTemp = 0;
    int gpuTemp = 0;

    for (int i = 0; i < 12; ++i) {
        auto& s = snapshot_.sensors[static_cast<size_t>(i)];
        s.ecAddr = kSensorAddresses[static_cast<size_t>(i)];
        s.name = config_.sensorNames[static_cast<size_t>(i)];
        s.rawTempC = (config_.noExtSensor && i >= 8) ? 0 : raw.rawSensors[static_cast<size_t>(i)];
        s.active = (s.rawTempC > 0 && s.rawTempC < 128);
        s.ignored = cachedIgnoredSensors_[static_cast<size_t>(i)];

        if (s.active) {
            const auto& off = config_.sensorOffsets[static_cast<size_t>(i)];
            int effectiveOffset = off.offs;
            if (off.hystMin != -1 && off.hystMax != -1 &&
                s.rawTempC >= off.hystMin && s.rawTempC <= off.hystMax) {
                effectiveOffset = 0;
            }
            s.appliedOffset = effectiveOffset;
            s.biasedTempC = config_.showBiasedTemps
                ? std::clamp(s.rawTempC - effectiveOffset, 1, 127)
                : s.rawTempC;
            if (prevSensorTemps_[static_cast<size_t>(i)] > 0) {
                if (s.biasedTempC > prevSensorTemps_[static_cast<size_t>(i)]) s.trendDir = 1;
                else if (s.biasedTempC < prevSensorTemps_[static_cast<size_t>(i)]) s.trendDir = -1;
                else s.trendDir = 0;
            } else {
                s.trendDir = 0;
            }
            prevSensorTemps_[static_cast<size_t>(i)] = s.biasedTempC;
            s.peakTempC = std::max(s.peakTempC, s.biasedTempC);
        } else {
            s.appliedOffset = config_.sensorOffsets[static_cast<size_t>(i)].offs;
            s.biasedTempC = 0;
            s.trendDir = 0;
        }

        if (s.active && !s.ignored && s.biasedTempC < 128) {
            if (s.biasedTempC > maxTemp) {
                maxTemp = s.biasedTempC;
                imaxTemp = i;
            }
            if (cachedIsCpu_[static_cast<size_t>(i)]) cpuTemp = s.biasedTempC;
            if (cachedIsGpu_[static_cast<size_t>(i)]) gpuTemp = s.biasedTempC;
        }
    }

    snapshot_.maxTempC = maxTemp;
    snapshot_.iMaxTemp = imaxTemp;
    auto selectProbeTemp = [&](const std::string& src) {
        if (src == "cpu" && cpuTemp > 0) return cpuTemp;
        if (src == "gpu" && gpuTemp > 0) return gpuTemp;
        return maxTemp;
    };
    snapshot_.fan1TargetTempC = selectProbeTemp(config_.fan1SensorSource);
    snapshot_.fan2TargetTempC = selectProbeTemp(config_.fan2SensorSource);

    const int highWarnInternalC = ToInternalCelsius(config_.iconLevels[1], config_.fahrenheit);
    const int criticalThreshC = ToInternalCelsius(config_.criticalTempC, config_.fahrenheit);

    snapshot_.overheatAlert = (maxTemp > 0) && (maxTemp >= criticalThreshC);
    snapshot_.criticalThermalEvent = snapshot_.overheatAlert;

    // Screen-space glitch threshold (triggers at high temp threshold iconLevels[1] and scales up)
    if (maxTemp > 0 && maxTemp >= highWarnInternalC) {
        snapshot_.glitchActive = true;
        const float denom = static_cast<float>(std::max(5, (criticalThreshC + 8) - highWarnInternalC));
        const float norm = std::clamp(static_cast<float>(maxTemp - highWarnInternalC) / denom, 0.0f, 1.0f);
        snapshot_.glitchIntensity = 0.28f + 0.72f * norm;
    } else {
        snapshot_.glitchActive = false;
        snapshot_.glitchIntensity = 0.0f;
    }

    // Fan hardware stall detection: active fan command (or high temp under BIOS) reporting 0 RPM
    const bool f1ShouldSpin = (raw.fan1Ctrl > 0 && raw.fan1Ctrl != 0x80) ||
                              (raw.fan1Ctrl == 0x80 && maxTemp >= highWarnInternalC);
    const bool f2ShouldSpin = (fanCount_ >= 2) &&
                              (!snapshot_.manualFansLinked || config_.dualFanIndependent) &&
                              ((raw.fan2Ctrl > 0 && raw.fan2Ctrl != 0x80) ||
                               (raw.fan2Ctrl == 0x80 && maxTemp >= highWarnInternalC));
    // A transport without a tachometer (WMI/ACPI tier) reports rpmValid == false, where 0 RPM
    // means "unknown" rather than "stalled", so it must never raise a fan-failure alarm.
    const bool f1Stalled = raw.rpmValid && f1ShouldSpin && (raw.fan1Rpm == 0);
    const bool f2Stalled = raw.rpmValid && f2ShouldSpin && (raw.fan2Rpm == 0);
    if (f1Stalled || f2Stalled) {
        fanStallCycles_++;
    } else {
        fanStallCycles_ = 0;
    }

    snapshot_.fanHardwareFailure = (fanStallCycles_ >= 2);
    snapshot_.emergencyActive = snapshot_.criticalThermalEvent || snapshot_.fanHardwareFailure;
    if (snapshot_.emergencyActive) {
        const int dispCrit = FromInternalCelsius(criticalThreshC, config_.fahrenheit);
        const int dispNow = FromInternalCelsius(maxTemp, config_.fahrenheit);
        const char* uTag = config_.fahrenheit ? "F" : "C";
        if (snapshot_.criticalThermalEvent && snapshot_.fanHardwareFailure) {
            snapshot_.emergencyReason = "CRITICAL THERMAL + FAN STALL (" +
                                        std::to_string(dispNow) + uTag + " / F1:" + std::to_string(raw.fan1Rpm) + " RPM)";
        } else if (snapshot_.fanHardwareFailure) {
            snapshot_.emergencyReason = "FAN HARDWARE FAILURE · STALLED AT 0 RPM (CMD " +
                                        FormatHexByte(f1Stalled ? raw.fan1Ctrl : raw.fan2Ctrl) + ")";
        } else {
            snapshot_.emergencyReason = "CRITICAL THERMAL EVENT · " + std::to_string(dispNow) + uTag +
                                        " >= " + std::to_string(dispCrit) + uTag + " LIMIT";
        }
        std::ostringstream elog;
        elog << (snapshot_.fanHardwareFailure ? "FAULT " : "CRIT  ")
             << "MAX=" << dispNow << uTag << " [" << snapshot_.sensors[static_cast<size_t>(imaxTemp)].name << "] "
             << "F1=" << FormatHexByte(raw.fan1Ctrl) << "(" << raw.fan1Rpm << "rpm) "
             << "F2=" << FormatHexByte(raw.fan2Ctrl) << "(" << raw.fan2Rpm << "rpm)";
        AppendEmergencyLog(timestampStr, elog.str());
        wasEmergencyActive_ = true;
    } else {
        if (wasEmergencyActive_) {
            AppendEmergencyLog(timestampStr, "RECOVERY: Thermal & fan telemetry back inside nominal envelope.");
            wasEmergencyActive_ = false;
        }
        snapshot_.emergencyReason.clear();
    }

    // Rolling 60-sample sparkline ring buffers
    auto pushHistory = [](std::vector<int>& buf, int val) {
        buf.push_back(val);
        if (buf.size() > 60) buf.erase(buf.begin());
    };
    pushHistory(snapshot_.tempHistory, maxTemp);
    pushHistory(snapshot_.fan1RpmHistory, snapshot_.fan1Rpm);
    pushHistory(snapshot_.fan2RpmHistory, snapshot_.fan2Rpm);

    // Tray icon color calculation
    if (snapshot_.currentMode == FanMode::Bios) {
        snapshot_.trayColor = TrayColor::Gray;
    } else {
        snapshot_.trayColor = TrayColor::Blue;
        const int y = ToInternalCelsius(config_.iconLevels[0], config_.fahrenheit);
        const int o = ToInternalCelsius(config_.iconLevels[1], config_.fahrenheit);
        const int r = ToInternalCelsius(config_.iconLevels[2], config_.fahrenheit);
        if (maxTemp >= r) snapshot_.trayColor = TrayColor::Red;
        else if (maxTemp >= o) snapshot_.trayColor = TrayColor::Orange;
        else if (maxTemp >= y) snapshot_.trayColor = TrayColor::Yellow;
    }

    // Format compact Status line
    std::ostringstream tempList;
    for (int i = 0; i < 12; ++i) {
        const auto& s = snapshot_.sensors[static_cast<size_t>(i)];
        const int val = s.active ? FromInternalCelsius(s.biasedTempC, config_.fahrenheit) : 0;
        tempList << val << (i < 11 ? "; " : ";");
    }
    const int displayMax = FromInternalCelsius(maxTemp, config_.fahrenheit);
    const char* unitStr = config_.fahrenheit ? "° F" : "° C";
    snapshot_.statusLine = "Fan1: " + FormatHexByte(snapshot_.fan1Ctrl) +
                           "  Fan2: " + FormatHexByte(snapshot_.fan2Ctrl) +
                           "  |  Switch: " + std::to_string(displayMax) + unitStr +
                           " (" + tempList.str() + ")";

    if (config_.log2Csv) {
        std::ostringstream csv;
        csv << timestampStr << ";" << tempList.str()
            << snapshot_.fan1Rpm << "/" << snapshot_.fan2Rpm << ";"
            << static_cast<int>(snapshot_.fan1Ctrl) << "/" << static_cast<int>(snapshot_.fan2Ctrl) << ";"
            << displayMax << ";";
        snapshot_.csvRows.push_back(csv.str());
        if (snapshot_.csvRows.size() > 500) {
            snapshot_.csvRows.erase(snapshot_.csvRows.begin());
        }
        snapshot_.pendingCsvRows.push_back(csv.str());
    }

    // Mode execution
    bool ok = true;
    const bool modeChanged = (snapshot_.previousMode != snapshot_.currentMode);
    bool switchedFromManualToSmart = false;

    if (snapshot_.currentMode == FanMode::Manual) {
        if (modeChanged) {
            AppendLog(timestampStr, "Change Mode -> Manual");
        }
        const int manExitC = ToInternalCelsius(config_.manModeExit, config_.fahrenheit);
        if (maxTemp > manExitC || snapshot_.criticalThermalEvent) {
            const std::string reason = snapshot_.criticalThermalEvent
                ? ("CriticalTempC (" + std::to_string(config_.criticalTempC) + unitStr +
                   ") reached in Manual mode -> escalating to Smart cooling immediately.")
                : ("ManModeExit (" + std::to_string(config_.manModeExit) + unitStr +
                   ") exceeded -> switching to Smart Mode immediately.");
            AppendLog(timestampStr, reason);
            snapshot_.currentMode = FanMode::Smart;
            snapshot_.lastSmartLevel1 = -1;
            snapshot_.lastSmartLevel2 = -1;
            switchedFromManualToSmart = true;
        } else {
            if (static_cast<int>(snapshot_.fan1Ctrl) != snapshot_.manualSpeedFan1) {
                ok = WriteFanCommand("Manual", 0, snapshot_.manualSpeedFan1, timestampStr);
            }
            const int targetFan2 = snapshot_.manualFansLinked ? snapshot_.manualSpeedFan1 : snapshot_.manualSpeedFan2;
            if (fanCount_ >= 2 && static_cast<int>(snapshot_.fan2Ctrl) != targetFan2) {
                ok = WriteFanCommand("Manual-Fan2", 1, targetFan2, timestampStr) && ok;
            }
        }
    }

    if (snapshot_.currentMode == FanMode::Bios) {
        if (modeChanged) {
            AppendLog(timestampStr, "Change Mode -> BIOS (0x80)");
        }
        if (snapshot_.fan1Ctrl != 0x80) {
            ok = WriteFanCommand("BIOS", 0, 0x80, timestampStr);
        }
        if (fanCount_ >= 2 && snapshot_.fan2Ctrl != 0x80) {
            ok = WriteFanCommand("BIOS", 1, 0x80, timestampStr) && ok;
        }
    } else if (snapshot_.currentMode == FanMode::Smart) {
        const bool smartJustEntered = modeChanged || switchedFromManualToSmart;
        if (smartJustEntered) {
            AppendLog(timestampStr, std::string("Change Mode -> Smart (") +
                                        (snapshot_.smartProfileIndex == 0 ? config_.menuLabelSm1 : config_.menuLabelSm2) + ")");
        }

        const auto& curve1 = (snapshot_.smartProfileIndex == 0) ? cachedCurve1_ : cachedCurve2_;
        int cmd1 = EvaluateCurveStep(
            snapshot_.fan1TargetTempC,
            static_cast<int>(snapshot_.fan1Ctrl),
            snapshot_.lastSmartLevel1,
            curve1,
            config_.lev64Norm,
            smartJustEntered);
        if (snapshot_.criticalThermalEvent && (cmd1 == 0 || (cmd1 < 0 && snapshot_.fan1Ctrl == 0))) {
            cmd1 = 0x80; // guarantee active firmware handoff if Smart curve stayed idle during critical temp
        }
        if (cmd1 >= 0) {
            ok = WriteFanCommand("Smart", 0, cmd1, timestampStr);
        }

        if (fanCount_ >= 2 && config_.dualFanIndependent) {
            const auto& curve2 = (snapshot_.smartProfileIndex == 0) ? cachedFan2Curve1_ : cachedFan2Curve2_;
            int cmd2 = EvaluateCurveStep(
                snapshot_.fan2TargetTempC,
                static_cast<int>(snapshot_.fan2Ctrl),
                snapshot_.lastSmartLevel2,
                curve2,
                config_.lev64Norm,
                smartJustEntered);
            if (snapshot_.criticalThermalEvent && (cmd2 == 0 || (cmd2 < 0 && snapshot_.fan2Ctrl == 0))) {
                cmd2 = 0x80;
            }
            if (cmd2 >= 0) {
                ok = WriteFanCommand("Smart-Fan2", 1, cmd2, timestampStr) && ok;
            }
        } else if (fanCount_ >= 2) {
            if (cmd1 >= 0) {
                ok = WriteFanCommand("Smart-Fan2", 1, cmd1, timestampStr) && ok;
            } else if (snapshot_.fan2Ctrl != snapshot_.fan1Ctrl) {
                ok = WriteFanCommand("Smart-Fan2", 1, static_cast<int>(snapshot_.fan1Ctrl), timestampStr) && ok;
            }
        }
    }

    snapshot_.previousMode = snapshot_.currentMode;
    snapshot_.titleSummary = std::to_string(displayMax) + unitStr +
                             (snapshot_.fan1Ctrl == 0x80 ? " Default Fan" : (" Fan " + FormatFanStopLabel(snapshot_.fan1Ctrl)));

    return ok;
}

bool SmartCurveEngine::WriteFanCommand(const std::string& source, int fanIndex, int level, const std::string& timestampStr) {
    if (!transport_) return false;
    bool ok = false;
    std::string msg = source + ": Set fan" + (config_.dualFanIndependent || !snapshot_.manualFansLinked ? std::to_string(fanIndex + 1) : "") +
                      " control to " + FormatHexByte(static_cast<uint8_t>(level)) + ", Result: ";
    if (config_.activeMode > 0 && !finalSeen_) {
        ok = transport_->WriteFanLevel(fanIndex, level);
        if (ok) {
            if (fanIndex == 0) {
                snapshot_.fan1Ctrl = static_cast<uint8_t>(level);
                if (fanCount_ < 2) {
                    snapshot_.fan2Ctrl = static_cast<uint8_t>(level);
                }
            } else {
                snapshot_.fan2Ctrl = static_cast<uint8_t>(level);
            }
            msg += "OK";
        } else {
            msg += "FAILED!!";
        }
    } else {
        msg += "IGNORED (passive mode)";
        ok = true;
    }
    snapshot_.lastActionLine = msg + (timestampStr.empty() ? "" : (" (" + timestampStr + ")"));
    AppendLog(timestampStr, snapshot_.statusLine);
    AppendLog(timestampStr, msg);
    return ok;
}

void SmartCurveEngine::AppendLog(const std::string& timestampStr, const std::string& text) {
    if (text.empty()) return;
    std::string line = timestampStr.empty() ? text : ("[" + timestampStr + "] " + text);
    snapshot_.logs.push_back(line);
    if (snapshot_.logs.size() > 150) {
        snapshot_.logs.erase(snapshot_.logs.begin());
    }
    snapshot_.pendingFileLogs.push_back(std::move(line));
}

void SmartCurveEngine::AppendEmergencyLog(const std::string& timestampStr, const std::string& text) {
    if (text.empty()) return;
    std::string line = timestampStr.empty() ? text : ("[" + timestampStr + "] " + text);
    snapshot_.emergencyLog.push_back(line);
    if (snapshot_.emergencyLog.size() > 40) {
        snapshot_.emergencyLog.erase(snapshot_.emergencyLog.begin());
    }
    AppendLog(timestampStr, "[EMERGENCY] " + text);
}

} // namespace tpfan
