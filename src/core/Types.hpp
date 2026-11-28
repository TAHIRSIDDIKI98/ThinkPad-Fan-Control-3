#pragma once

#include <cmath>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tpfan {

constexpr const char* kAppVersion = "3.1.0";

enum class ThinkPadSeries { X1, T, P, Z, L, E };

enum class CpuArchitecture {
    IntelCore,       // 10th-13th Gen Intel Core (2020-2023)
    IntelCoreUltra,  // Intel Core Ultra Series 1/2/3 (2024-2026)
    AmdRyzen,        // AMD Ryzen 4000-7000 PRO (2020-2023)
    AmdRyzenAI,      // AMD Ryzen 8000 / Ryzen AI 300 PRO (2024-2026)
    SnapdragonX      // Qualcomm Snapdragon X Elite / Plus ARM64 (2024-2026)
};

enum class EcPortType {
    Type1_1604,   // 0x1604 ctrl / 0x1600 data (modern Intel/AMD ThinkPads)
    Type2_66,     // 0x66 ctrl / 0x62 data (standard ACPI EC)
    WmiAcpiOnly   // ARM64 Snapdragon X or locked firmware (no x86 I/O ports)
};

enum class EcLayout {
    Classic,      // 0x2F control, 0x31 fan selector, 0x84/0x85 tach
    NonStandard,  // TPACPI_FAN_NS (0x93 ctrl/status, 0x95 speed) - read-only in v3.1
    Unknown       // Unrecognized or unreadable EC registers
};

enum class ThermalProfileKind { Whisper, Balanced, Performance };

enum class FanMode : int { Bios = 1, Smart = 2, Manual = 3 };

enum class TransportTier : int {
    Auto = 0,           // PawnIO -> TVicPort -> WMI/ACPI -> Virtual Dry-Run
    NativeWmiAcpi = 1,  // Zero-driver HVCI-safe Windows WMI/ACPI
    DirectEc = 2,       // Optional runtime-bound PawnIO / TVicPort direct EC
    VirtualDryRun = 3   // Offline / Safe thermal simulator
};

enum class UiStyle : int { ModernDark = 0, ClassicDialog = 1, MiniHud = 2 };

enum class TrayColor { Gray, Blue, Yellow, Orange, Red };

struct SmartLevelPoint {
    int tempC = 50;
    int fanLevel = 0;   // 0..7, 64 (max/emergency), 128 (0x80 = BIOS)
    int hystUp = 0;     // deg C offset above tempC before ramping up
    int hystDown = 0;   // deg C offset below tempC before stepping down
};

struct SensorOffset {
    int offs = 0;
    int hystMin = -1;
    int hystMax = -1;
};

struct SensorReading {
    int index = 0;            // 0..11
    uint8_t ecAddr = 0x78;    // 0x78..0x7F, 0xC0..0xC3
    std::string name = "cpu"; // 3-char label
    int rawTempC = 0;         // 0 or 128 = inactive/unavailable
    int biasedTempC = 0;
    int peakTempC = 0;
    int trendDir = 0;         // -1 = cooling, 0 = steady, +1 = warming
    int appliedOffset = 0;
    bool active = false;
    bool ignored = false;
};

struct ThinkPadModelProfile {
    std::string id;
    ThinkPadSeries series = ThinkPadSeries::T;
    std::string modelName;
    int yearStart = 2020;
    int yearEnd = 2026;
    std::string generations;
    std::vector<std::string> smbiosTokens;
    CpuArchitecture cpuArch = CpuArchitecture::IntelCoreUltra;
    EcPortType ecPortType = EcPortType::Type1_1604;
    int fanCount = 1;
    bool independentDualFanControl = false;
    bool hasVaporChamber = false;
    int maxSafeRpm1 = 4600;
    int maxSafeRpm2 = 0;
    std::array<std::string, 12> defaultSensorNames{};
    std::string defaultIgnoreSensors = "no5";
    int whisperDba = 24;
    int balancedDba = 32;
    int perfDba = 41;
    std::vector<SmartLevelPoint> whisperCurve;
    std::vector<SmartLevelPoint> balancedCurve;
    std::vector<SmartLevelPoint> perfCurve;
    std::vector<SmartLevelPoint> fan2PerfCurve;
    std::string notes;
    bool verified = false;                  // true only with hardware evidence
    std::string evidence;                   // path/section or report URL, empty when unverified
    EcLayout ecLayout = EcLayout::Classic;  // W3 EC layout
};

struct EcMemoryMap {
    EcPortType portType = EcPortType::Type1_1604;
    uint16_t cmdPort = 0x1604;
    uint16_t dataPort = 0x1600;
    uint16_t fallbackCmdPort = 0x66;
    uint16_t fallbackDataPort = 0x62;
    uint8_t fanSwitchReg = 0x31;      // 0x00 = Fan 1 (CPU), 0x01 = Fan 2 (GPU/AUX)
    uint8_t fanCtrlReg = 0x2F;        // 0..7, 64 (0x40), 128 (0x80 BIOS)
    uint8_t fanSpeedLowReg = 0x84;    // 16-bit RPM low byte
    uint8_t fanSpeedHighReg = 0x85;   // 16-bit RPM high byte
    uint8_t tempBank0Start = 0x78;    // 8 primary sensors (0x78..0x7F)
    uint8_t tempBank0Count = 8;
    uint8_t tempBank1Start = 0xC0;    // 4 extended sensors (0xC0..0xC3)
    uint8_t tempBank1Count = 4;
    int btEdrOffset = 58;
    int btLegacyOffset = 59;
    int rpmGlitchThreshold = 0x3FFF;
    bool supportsDualFanSwitch = false;
    std::string mapLabel = "ThinkPad EC Type1 (0x1604/0x1600)";
    EcLayout layout = EcLayout::Classic;
    uint8_t nsCtrlStatusReg = 0x93;   // TPACPI_FAN_NS
    uint8_t nsSpeedReg = 0x95;
};

struct AppConfig {
    int activeMode = 2;      // 0=passive, 1=active/bios, 2=smart, 3=manual
    int manFanSpeed = 0;
    int manFanSpeed2 = 0;
    bool manualFansLinked = true;
    int manModeExit = 78;    // in configured unit (C or F)
    int criticalTempC = 95;  // Emergency thermal overlay trigger in configured unit (C or F)
    bool stayOnTop = true;
    bool slimDialog = false;
    bool bluetoothEdr = false;
    int processPriority = 2;
    bool noBallons = true;
    int cycleSeconds = 5;
    bool noExtSensor = false;
    bool startMinimized = false;
    int iconCycleSeconds = 1;
    int reIcCycleSeconds = 0;
    bool showTempIcon = true;
    std::array<int, 3> iconLevels = {65, 75, 80};
    std::array<int, 2> fanBeep = {0, 0};
    int maxReadErrors = 10;
    bool log2File = false;
    bool log2Csv = false;
    std::string ignoreSensors = "no5";
    std::array<std::string, 12> sensorNames = {
        "cpu", "aps", "crd", "gpu", "no5", "x7d",
        "bat", "x7f", "bus", "pci", "pwr", "xc3"
    };
    std::array<SensorOffset, 12> sensorOffsets{};
    bool showBiasedTemps = true;
    bool showAll = false;
    std::string menuLabelSm1 = "Smart Mode 1";
    std::string menuLabelSm2 = "Smart Mode 2";
    std::vector<SmartLevelPoint> smartLevels1;
    std::vector<SmartLevelPoint> smartLevels2;
    bool iconColorFan = true;
    bool lev64Norm = true;
    bool hotkeys = true;
    bool fahrenheit = false;
    bool useTwr = false;

    // TPFanCtrl3 backward-compatible extensions
    std::string modelProfileId = "p1-gen7-9-ultra";
    bool dualFanIndependent = false;
    ThermalProfileKind thermalProfile = ThermalProfileKind::Balanced;
    TransportTier transportPreference = TransportTier::Auto;
    UiStyle uiStyle = UiStyle::ModernDark;
    bool autoPowerSwitch = true;
    ThermalProfileKind acThermalProfile = ThermalProfileKind::Balanced;
    ThermalProfileKind batteryThermalProfile = ThermalProfileKind::Whisper;
    std::string fan1SensorSource = "max"; // "max" or "cpu"
    std::string fan2SensorSource = "gpu"; // "max" or "gpu"
    std::vector<SmartLevelPoint> fan2SmartLevels1;
    std::vector<SmartLevelPoint> fan2SmartLevels2;

    // v3.1 safety, distribution & intelligence extensions
    bool allowUnverifiedWrites = false;   // INI: AllowUnverifiedWrites
    bool startWithWindows = false;        // INI: StartWithWindows
    bool checkForUpdates = true;          // INI: CheckForUpdates
    bool modernStandbyGuard = true;       // INI: ModernStandbyGuard
    double tempSmoothingAlpha = 1.0;      // INI: TempSmoothingAlpha (1.0 = raw, 0.25..0.5 = anti-yoyo EMA)
    int rampUpDwellSec = 0;               // INI: RampUpDwellSec
    std::array<int, 10> calibratedRpm1{}; // INI: CalibratedRpm1 (baseline for stops 0..7, 64, 128)
    std::array<int, 10> calibratedRpm2{}; // INI: CalibratedRpm2
    int driftWarnPct = 15;                // INI: DriftWarnPct (15% deficit -> health alert)
    std::vector<std::string> appRules;    // INI: AppRule (exe|profileOrMode)
    int quietTimerMins = 0;               // INI: QuietTimerMins
    int trayIconMode = 0;                 // INI: TrayIconMode (0=Numeric, 1=RPM Gauge, 2=Dual Temp+Level)
    std::string hotkeyBios = "Ctrl+Alt+B";
    std::string hotkeySmart = "Ctrl+Alt+S";
    std::string hotkeyManual = "Ctrl+Alt+M";
    std::string hotkeyHud = "Ctrl+Alt+H";
    std::string hotkeyQuiet = "Ctrl+Alt+Q";
};

enum class ValidationSeverity { Error, Warning, Info };

struct ValidationIssue {
    ValidationSeverity severity = ValidationSeverity::Info;
    std::string code;
    std::string field;
    std::string message;
    std::string suggestion;
};

struct ValidationReport {
    bool valid = true;
    int errorCount = 0;
    int warningCount = 0;
    std::vector<ValidationIssue> issues;
};

struct EcRawState {
    uint8_t fan1Ctrl = 0x80;
    uint8_t fan2Ctrl = 0x80;
    int fan1Rpm = 0;
    int fan2Rpm = 0;
    bool rpmValid = true; // false when the transport has no tachometer (WMI/ACPI tier)
    std::array<int, 12> rawSensors{}; // raw EC Celsius values (0 or 128 = n/a)
    bool valid = true;
};

struct TelemetrySnapshot {
    FanMode currentMode = FanMode::Smart;
    FanMode previousMode = FanMode::Smart;
    int smartProfileIndex = 0; // 0 = SM1, 1 = SM2
    uint8_t fan1Ctrl = 0x80;
    uint8_t fan2Ctrl = 0x80;
    int fan1Rpm = 0;
    int fan2Rpm = 0;
    int fan1PeakRpm = 0;
    int fan2PeakRpm = 0;
    std::array<SensorReading, 12> sensors{};
    int maxTempC = 0;
    int fan1TargetTempC = 0;
    int fan2TargetTempC = 0;
    int iMaxTemp = 0;
    int lastSmartLevel1 = -1;
    int lastSmartLevel2 = -1;
    TrayColor trayColor = TrayColor::Blue;
    TransportTier activeTransport = TransportTier::VirtualDryRun;
    std::string transportLabel = "Virtual EC";
    std::string statusLine;
    std::string lastActionLine;
    std::string titleSummary;
    int readErrorCount = 0;
    bool isLidClosed = false;
    FanMode modeBeforeLidClose = FanMode::Smart;
    bool onAcPower = true;
    bool overheatAlert = false;
    bool emergencyActive = false;
    bool fanHardwareFailure = false;
    bool criticalThermalEvent = false;
    bool glitchActive = false;
    float glitchIntensity = 0.0f;
    std::string emergencyReason;
    std::vector<std::string> emergencyLog;
    bool sandboxActive = false;
    int simCpuLoadPct = 28;
    int simGpuLoadPct = 12;
    int simAmbientC = 24;
    std::string lastSavedIniTime;
    bool bluetoothEnabled = false;
    int manualSpeedInput = 0;   // legacy/primary alias (= manualSpeedFan1)
    int manualSpeedFan1 = 0;
    int manualSpeedFan2 = 0;
    bool manualFansLinked = true;
    std::vector<int> tempHistory;
    std::vector<int> fan1RpmHistory;
    std::vector<int> fan2RpmHistory;
    std::vector<int> longTempHistory;
    std::vector<int> longFan1RpmHistory;
    std::vector<int> longFan2RpmHistory;
    std::vector<std::string> logs;
    std::vector<std::string> csvRows;
    std::vector<std::string> pendingFileLogs;
    std::vector<std::string> pendingCsvRows;
    bool isElevated = false;
    bool serviceInstalled = false;
    bool serviceRunning = false;
    uint16_t activeCtrlPort = 0;
    uint16_t activeDataPort = 0;
    bool bluetoothSupported = false;
    std::string lastHardwareDetail;

    // v3.1 safety, verification, ownership & flagship telemetry
    bool modelVerified = false;
    std::string modelEvidence;
    std::string ecLayoutLabel = "Classic (0x2F/0x84)";
    bool cpuTempValid = true;
    bool watchdogAlive = false;
    std::string controlOwner = "GUI";      // "GUI" | "SERVICE" | "READ-ONLY"
    std::string pawnioVersion = "not installed";
    bool modernStandbyReady = true;
    std::string conflictWarning;
    int smoothedControlTempC = 0;
    std::string activeProcessRule;
    bool calibrationActive = false;
    int calibrationProgress = 0;           // 0..100
    std::string fanDriftWarning;
    int quietTimerRemainingSec = 0;
};

[[nodiscard]] constexpr const char* SeriesToString(ThinkPadSeries s) noexcept {
    switch (s) {
        case ThinkPadSeries::X1: return "X1";
        case ThinkPadSeries::T: return "T";
        case ThinkPadSeries::P: return "P";
        case ThinkPadSeries::Z: return "Z";
        case ThinkPadSeries::L: return "L";
        case ThinkPadSeries::E: return "E";
    }
    return "T";
}

[[nodiscard]] constexpr const char* ArchToString(CpuArchitecture a) noexcept {
    switch (a) {
        case CpuArchitecture::IntelCore: return "Intel Core";
        case CpuArchitecture::IntelCoreUltra: return "Intel Core Ultra";
        case CpuArchitecture::AmdRyzen: return "AMD Ryzen";
        case CpuArchitecture::AmdRyzenAI: return "AMD Ryzen AI";
        case CpuArchitecture::SnapdragonX: return "Snapdragon X (ARM64)";
    }
    return "Intel Core Ultra";
}

[[nodiscard]] constexpr const char* ThermalProfileToString(ThermalProfileKind p) noexcept {
    switch (p) {
        case ThermalProfileKind::Whisper: return "Whisper";
        case ThermalProfileKind::Balanced: return "Balanced";
        case ThermalProfileKind::Performance: return "Performance";
    }
    return "Balanced";
}

[[nodiscard]] constexpr const char* EcPortToString(EcPortType p) noexcept {
    switch (p) {
        case EcPortType::Type1_1604: return "EC Type1 (0x1604/0x1600)";
        case EcPortType::Type2_66: return "EC Type2 (0x66/0x62)";
        case EcPortType::WmiAcpiOnly: return "Native WMI/ACPI Only";
    }
    return "EC Type1 (0x1604/0x1600)";
}

[[nodiscard]] inline int ToInternalCelsius(int value, bool isFahrenheit) noexcept {
    return isFahrenheit
        ? static_cast<int>(std::round((static_cast<double>(value) - 32.0) * 5.0 / 9.0))
        : value;
}

[[nodiscard]] inline int FromInternalCelsius(int celsius, bool isFahrenheit) noexcept {
    return isFahrenheit
        ? static_cast<int>(std::round(static_cast<double>(celsius) * 9.0 / 5.0 + 32.0))
        : celsius;
}

[[nodiscard]] inline int ToInternalDeltaC(int delta, bool isFahrenheit) noexcept {
    if (delta <= 0) return 0;
    return isFahrenheit
        ? static_cast<int>(std::round(static_cast<double>(delta) * 5.0 / 9.0))
        : delta;
}

} // namespace tpfan
