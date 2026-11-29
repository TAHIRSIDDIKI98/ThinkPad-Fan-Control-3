// Release builds define NDEBUG, which would turn every assert() below into a no-op and let the
// suite pass vacuously. Force assertions on for the test binary so the checks really run.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "../src/core/EcDiagnostics.hpp"
#include "../src/core/EcMemoryMap.hpp"
#include "../src/core/FileLogger.hpp"
#include "../src/core/FrameBudgetMonitor.hpp"
#include "../src/core/IniConfig.hpp"
#include "../src/core/ModelDatabase.hpp"
#include "../src/core/SmartCurveEngine.hpp"
#include "../src/core/ThermalFeatures.hpp"
#include "../src/core/UpdateCheck.hpp"
#include "../src/core/WatchdogPolicy.hpp"
#include "../src/hal/DynamicEcPortTransport.hpp"
#include "../src/hal/VirtualEcTransport.hpp"
#include "../src/hal/WinAcpiWmiTransport.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <sstream>
#include <string_view>
#include <utility>

using namespace tpfan;

// Compile-time C++26 constexpr verification of EC tachometer math & discrete stops
static_assert(DecodeTachometerRpm(0xE8, 0x03, 0) == 1000);
static_assert(DecodeTachometerRpm(0x0A, 0x1A, 0) == 6666);
static_assert(DecodeTachometerRpm(0xFF, 0xFF, 2500) == 2500);
static_assert(DecodeTachometerRpm(0xFF, 0x7F, 3450) == 3450);
static_assert(SnapToDiscreteFanStop(5) == 5);
static_assert(SnapToDiscreteFanStop(55) == 64);
static_assert(SnapToDiscreteFanStop(128) == 128);
static_assert(StepDiscreteFanStop(7, +1) == 64);
static_assert(StepDiscreteFanStop(64, +1) == 128);
static_assert(StepDiscreteFanStop(128, -1) == 64);
static_assert(std::string_view(SeriesToString(ThinkPadSeries::T)) == "T");
static_assert(std::to_underlying(FanMode::Smart) == 2);
static_assert(IsWritableFanLevel(0) && IsWritableFanLevel(7) && IsWritableFanLevel(64) && IsWritableFanLevel(128));
static_assert(!IsWritableFanLevel(-1) && !IsWritableFanLevel(8) && !IsWritableFanLevel(63) && !IsWritableFanLevel(255));
static_assert(DecideWatchdogAction({4999, 0, false, true, 5000}) == WatchdogAction::KeepWaiting);
static_assert(DecideWatchdogAction({5000, 0, false, true, 5000}) == WatchdogAction::RestoreAndExit);
static_assert(DecideWatchdogAction({9000, 0, true, true, 5000}) == WatchdogAction::ExitCleanly);
static_assert(DecideWatchdogAction({100, 0, false, false, 5000}) == WatchdogAction::RestoreAndExit);

namespace {

// Behaves like the Tier 1 WMI/ACPI transport: real temperatures, but no tachometer at all.
class NoTachometerTransport final : public IEcTransport {
public:
    bool Initialize() override { return true; }
    void Shutdown() override {}
    std::string Name() const override { return "WMI/ACPI (no tachometer)"; }
    TransportTier Tier() const override { return TransportTier::NativeWmiAcpi; }
    bool SupportsRawEcWrite() const override { return false; }
    bool ReadTelemetry(EcRawState& outState) override {
        outState = EcRawState{};
        outState.rawSensors[0] = 60;
        outState.fan1Ctrl = 4;
        outState.fan2Ctrl = 4;
        outState.fan1Rpm = 0;
        outState.fan2Rpm = 0;
        outState.rpmValid = false;
        outState.valid = true;
        return true;
    }
    bool WriteFanLevel(int, int) override { return true; }
    bool ToggleBluetooth(bool) override { return false; }
};

void TestModelDatabaseCoverage() {
    const auto& all = ModelDatabase::AllModels();
    assert(!all.empty());

    bool hasX1 = false, hasT = false, hasP = false, hasZ = false, hasL = false, hasE = false;
    bool hasIntelUltra = false, hasAmd = false, hasSnapdragon = false;

    for (const auto& m : all) {
        assert(m.yearStart >= 2020 && m.yearEnd <= 2026);
        assert(!m.whisperCurve.empty() && !m.balancedCurve.empty() && !m.perfCurve.empty());
        if (m.series == ThinkPadSeries::X1) hasX1 = true;
        if (m.series == ThinkPadSeries::T) hasT = true;
        if (m.series == ThinkPadSeries::P) hasP = true;
        if (m.series == ThinkPadSeries::Z) hasZ = true;
        if (m.series == ThinkPadSeries::L) hasL = true;
        if (m.series == ThinkPadSeries::E) hasE = true;

        if (m.cpuArch == CpuArchitecture::IntelCoreUltra) hasIntelUltra = true;
        if (m.cpuArch == CpuArchitecture::AmdRyzen || m.cpuArch == CpuArchitecture::AmdRyzenAI) hasAmd = true;
        if (m.cpuArch == CpuArchitecture::SnapdragonX) hasSnapdragon = true;
    }

    assert(hasX1 && hasT && hasP && hasZ && hasL && hasE);
    assert(hasIntelUltra && hasAmd && hasSnapdragon);

    // SMBIOS auto-detection tests
    const auto& p1 = ModelDatabase::DetectFromSmbios("ThinkPad P1 Gen 7", "21KV", CpuArchitecture::IntelCoreUltra);
    assert(p1.id == "p1-gen7-9-ultra");
    assert(p1.fanCount == 2 && p1.independentDualFanControl);

    const auto& snap = ModelDatabase::DetectFromSmbios("ThinkPad T14s Gen 6", "21N1", CpuArchitecture::SnapdragonX);
    assert(snap.id == "t14s-gen6-snapdragon");
    assert(snap.ecPortType == EcPortType::WmiAcpiOnly);

    const auto& z16 = ModelDatabase::DetectFromSmbios("ThinkPad Z16 Gen 2", "21JX", CpuArchitecture::AmdRyzen);
    assert(z16.id == "z16-gen1-2-amd");

    const auto& t14Intel = ModelDatabase::DetectFromSmbios("ThinkPad T14 Gen 1", "20S0002AUS", CpuArchitecture::IntelCore);
    assert(t14Intel.id == "t14-t14s-gen1-4-intel");

    const auto& t14Amd = ModelDatabase::DetectFromSmbios("ThinkPad T14 Gen 1", "20UD0013US", CpuArchitecture::AmdRyzen);
    assert(t14Amd.id == "t14-t14s-gen1-6-amd");
}

void TestEcMemoryMapsAndDiscreteStops() {
    const auto* x1 = ModelDatabase::FindById("x1c-gen12-14-ultra");
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen5-7-ultra");
    const auto* p16 = ModelDatabase::FindById("p16-gen1-3-workstation");
    const auto* arm = ModelDatabase::FindById("t14s-gen6-snapdragon");
    assert(x1 && t14 && p16 && arm);

    const auto mapX1 = GetMemoryMapForProfile(*x1);
    assert(mapX1.cmdPort == 0x1604 && mapX1.dataPort == 0x1600);
    assert(mapX1.fanSwitchReg == 0x31 && mapX1.fanCtrlReg == 0x2F);
    assert(mapX1.tempBank0Start == 0x78 && mapX1.tempBank1Start == 0xC0);

    const auto mapT14 = GetMemoryMapForProfile(*t14);
    assert(!mapT14.supportsDualFanSwitch);

    const auto mapP16 = GetMemoryMapForProfile(*p16);
    assert(mapP16.supportsDualFanSwitch);
    assert(mapP16.fanSpeedLowReg == 0x84 && mapP16.fanSpeedHighReg == 0x85);

    const auto mapArm = GetMemoryMapForProfile(*arm);
    assert(mapArm.cmdPort == 0 && mapArm.portType == EcPortType::WmiAcpiOnly);

    // Tachometer glitch clamping (> 0x1FFF returns last valid RPM)
    assert(DecodeTachometerRpm(0xE8, 0x03, 0) == 1000);
    assert(DecodeTachometerRpm(0xFF, 0x7F, 3450) == 3450);

    // Discrete EC stop snap & step progression
    assert(SnapToDiscreteFanStop(5) == 5);
    assert(SnapToDiscreteFanStop(55) == 64);
    assert(SnapToDiscreteFanStop(128) == 128);
    assert(StepDiscreteFanStop(7, +1) == 64);
    assert(StepDiscreteFanStop(64, +1) == 128);
    assert(StepDiscreteFanStop(128, -1) == 64);
    assert(FormatFanStopLabel(64) == "MAX64");
    assert(FormatFanStopLabel(128) == "BIOS");
}

void TestIniRoundTripAndValidation() {
    AppConfig cfg = IniConfig::CreateDefault();
    assert(cfg.transportPreference == TransportTier::Auto);
    const auto* p1 = ModelDatabase::FindById("p1-gen7-9-ultra");
    assert(p1 != nullptr);
    ModelDatabase::ApplyModelPreset(cfg, *p1, ThermalProfileKind::Balanced);
    cfg.manFanSpeed = 4;
    cfg.manFanSpeed2 = 6;
    cfg.manualFansLinked = false;

    const auto report = IniConfig::Validate(cfg, p1);
    assert(report.valid);
    assert(report.errorCount == 0);

    const std::string ini = IniConfig::Serialize(cfg, p1);
    const AppConfig parsed = IniConfig::Parse(ini);
    assert(parsed.modelProfileId == cfg.modelProfileId);
    assert(parsed.dualFanIndependent == cfg.dualFanIndependent);
    assert(parsed.transportPreference == TransportTier::Auto);
    assert(parsed.manFanSpeed == 4);
    assert(parsed.manFanSpeed2 == 6);
    assert(parsed.manualFansLinked == false);
    assert(parsed.smartLevels1.size() == cfg.smartLevels1.size());
    assert(parsed.fan2SmartLevels1.size() == cfg.fan2SmartLevels1.size());

    const AppConfig explicitDirect = IniConfig::Parse("TransportMode=DirectEc\n");
    assert(explicitDirect.transportPreference == TransportTier::DirectEc);
    const AppConfig explicitWmi = IniConfig::Parse("TransportMode=NativeWmiAcpi\n");
    assert(explicitWmi.transportPreference == TransportTier::NativeWmiAcpi);

    // Trigger validation errors & warnings
    AppConfig bad = cfg;
    bad.smartLevels1 = {{70, 3, 0, 0}, {60, 1, 0, 0}}; // non-monotonic
    bad.lev64Norm = false;
    bad.smartLevels1.push_back({85, 64, 0, 0});
    bad.ignoreSensors = "cpu,no5";
    const auto badReport = IniConfig::Validate(bad, p1);
    assert(!badReport.valid);
    assert(badReport.errorCount >= 1);
    assert(badReport.warningCount >= 2);
}

void TestHysteresisAndDualFanControl() {
    const std::vector<SmartLevelPoint> curve = {
        {50, 0, 0, 0},
        {60, 1, 2, 3},
        {75, 5, 0, 3},
        {85, 64, 0, 3},
        {92, 128, 0, 0}
    };

    int lastIdx = -1;
    int cmd = SmartCurveEngine::EvaluateCurveStep(61, 0, lastIdx, curve, true, false);
    assert(cmd == 1);
    assert(lastIdx == 1);

    cmd = SmartCurveEngine::EvaluateCurveStep(58, 1, lastIdx, curve, true, false);
    assert(cmd == -1);

    cmd = SmartCurveEngine::EvaluateCurveStep(50, 1, lastIdx, curve, true, false);
    assert(cmd == 0);
    assert(lastIdx == 0);

    cmd = SmartCurveEngine::EvaluateCurveStep(61, 0, lastIdx, curve, true, false);
    assert(cmd == -1);

    cmd = SmartCurveEngine::EvaluateCurveStep(62, 0, lastIdx, curve, true, false);
    assert(cmd == 1);

    cmd = SmartCurveEngine::EvaluateCurveStep(86, 5, lastIdx, curve, true, false);
    assert(cmd == 64);

    cmd = SmartCurveEngine::EvaluateCurveStep(93, 64, lastIdx, curve, true, false);
    assert(cmd == 128);
}

void TestIndependentDualFanSlidersAndHistory() {
    const auto& p1 = ModelDatabase::DefaultModel();
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, p1, ThermalProfileKind::Balanced);

    auto virt = std::make_shared<VirtualEcTransport>(p1);
    virt->Initialize();
    SmartCurveEngine engine(cfg, virt);

    engine.SetManualFansLinked(false);
    engine.SetMode(FanMode::Manual);
    engine.SetFanManualLevel(0, 2);
    engine.SetFanManualLevel(1, 6);
    engine.StepCycle("11/27/2026 03:50:00");
    assert(engine.Snapshot().fan1Ctrl == 2);
    assert(engine.Snapshot().fan2Ctrl == 6);

    engine.StepCycle("11/27/2026 03:50:02");
    assert(engine.Snapshot().fan2Rpm > engine.Snapshot().fan1Rpm);

    // Linking fans synchronizes Fan 2 to Fan 1
    engine.SetManualFansLinked(true);
    engine.SetFanManualLevel(0, 4);
    engine.StepCycle("11/27/2026 03:50:05");
    assert(engine.Snapshot().manualSpeedFan1 == 4);
    assert(engine.Snapshot().manualSpeedFan2 == 4);

    // ToggleIgnoreSensor adds and removes cleanly
    const std::string added = engine.ToggleIgnoreSensor("gpu");
    assert(added.contains("gpu"));
    const std::string removed = engine.ToggleIgnoreSensor("gpu");
    assert(!removed.contains("gpu"));

    // Rolling 60-sample sparkline ring buffer cap
    for (int i = 0; i < 70; ++i) {
        engine.StepCycle("11/27/2026 03:51:00");
    }
    assert(engine.Snapshot().tempHistory.size() == 60);
    assert(engine.Snapshot().fan1RpmHistory.size() == 60);
}

void TestFileLoggerPersistenceAndRotation() {
    namespace fs = std::filesystem;
    const fs::path tmpDir = fs::temp_directory_path() / "tpfanctrl3_logger_test";
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
    fs::create_directories(tmpDir, ec);

    FileLogger logger(tmpDir.string(), 160);
    logger.SetDebugMode(true);
    logger.AppendLogLines({"[11/27/2026 03:55:00] Boot OK"}, true);
    logger.AppendDebugLine("11/27/2026 03:55:00", "PawnIO probe completed");
    logger.AppendCsvRows({"11/27/2026 03:55:00;45;0;0;38;0;0;30;0;32;33;35;0;2200/2400;2/2;45;"}, true, false);

    assert(fs::exists(logger.LogFilePath()));
    assert(fs::exists(logger.CsvFilePath()));

    // Trigger rotation at 160 bytes
    for (int i = 0; i < 6; ++i) {
        logger.AppendLogLines({"[11/27/2026 03:55:05] Long diagnostic telemetry line for rotation test"}, true);
    }
    assert(fs::exists(logger.LogFilePath() + ".bak"));

    // Trigger CSV rotation and confirm the newly rotated CSV starts with the column header
    for (int i = 0; i < 6; ++i) {
        logger.AppendCsvRows({"11/27/2026 03:55:10;50;0;0;42;0;0;30;0;32;33;35;0;2200/2400;2/2;50;"}, true, false);
    }
    assert(fs::exists(logger.CsvFilePath() + ".bak"));
    {
        std::ifstream csvIn(logger.CsvFilePath());
        std::string firstLine;
        std::getline(csvIn, firstLine);
        assert(firstLine.starts_with("Timestamp;"));
    }

    fs::remove_all(tmpDir, ec);
}

void TestEngineCycleSafetyAndLidSwitch() {
    const auto& p1 = ModelDatabase::DefaultModel();
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, p1, ThermalProfileKind::Performance);
    cfg.manModeExit = 75;
    cfg.maxReadErrors = 2;

    auto virt = std::make_shared<VirtualEcTransport>(p1);
    virt->Initialize();
    SmartCurveEngine engine(cfg, virt);

    virt->SetWorkload(95, 10, 26);
    for (int i = 0; i < 6; ++i) {
        engine.StepCycle("11/27/2026 03:20:00");
    }
    const auto& snap = engine.Snapshot();
    assert(snap.maxTempC > 45);
    assert(snap.fan1Rpm > 0);

    // Lid close forces BIOS mode (0x80), Lid open restores Smart Mode
    engine.OnLidStateChanged(true);
    assert(engine.Snapshot().currentMode == FanMode::Bios);
    assert(engine.Snapshot().fan1Ctrl == 0x80);
    engine.OnLidStateChanged(false);
    assert(engine.Snapshot().currentMode == FanMode::Smart);

    // Inject consecutive EC read errors -> fail-safe reverts to BIOS 0x80
    engine.SetMode(FanMode::Manual);
    engine.SetManualLevel(3);
    engine.StepCycle("11/27/2026 03:20:05");
    virt->InjectReadError(true);
    engine.StepCycle("11/27/2026 03:20:10");
    virt->InjectReadError(true);
    engine.StepCycle("11/27/2026 03:20:15");
    assert(engine.Snapshot().currentMode == FanMode::Bios);
}

void TestSensorHeatmapPeaksTrendsAndOffsets() {
    const auto& p1 = ModelDatabase::DefaultModel();
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, p1, ThermalProfileKind::Balanced);
    cfg.iconLevels = {55, 65, 78};
    cfg.manModeExit = 80;
    cfg.criticalTempC = 78;

    auto virt = std::make_shared<VirtualEcTransport>(p1);
    virt->Initialize();
    SmartCurveEngine engine(cfg, virt);

    virt->SetWorkload(20, 10, 22);
    engine.SetSandboxWorkloadState(virt->CpuLoadPct(), virt->GpuLoadPct(), virt->AmbientC());
    assert(engine.Snapshot().simCpuLoadPct == 20);
    assert(engine.Snapshot().simGpuLoadPct == 10);
    assert(engine.Snapshot().simAmbientC == 22);

    engine.StepCycle("11/27/2026 04:00:00");
    const int baseCpu = engine.Snapshot().sensors[0].biasedTempC;

    // Heat up to trigger rising trend, peak-hold, and overheatAlert
    virt->SetWorkload(100, 100, 38);
    for (int i = 0; i < 10; ++i) {
        engine.StepCycle("11/27/2026 04:00:05");
    }
    assert(engine.Snapshot().sensors[0].biasedTempC > baseCpu);
    assert(engine.Snapshot().sensors[0].peakTempC >= engine.Snapshot().sensors[0].biasedTempC);
    assert(engine.Snapshot().sensors[0].trendDir >= 0);
    assert(engine.Snapshot().fan1PeakRpm >= engine.Snapshot().fan1Rpm);
    assert(engine.Snapshot().overheatAlert);

    const int peakBeforeCool = engine.Snapshot().sensors[0].peakTempC;

    // AdjustSensorOffset clamps at [-15, 15] and lowers biased reading when positive
    engine.AdjustSensorOffset(0, +25);
    assert(engine.Config().sensorOffsets[0].offs == 15);
    engine.StepCycle("11/27/2026 04:00:10");
    assert(engine.Snapshot().sensors[0].appliedOffset == 15);

    engine.AdjustSensorOffset(0, -50);
    assert(engine.Config().sensorOffsets[0].offs == -15);
    engine.AdjustSensorOffset(0, +15);
    assert(engine.Config().sensorOffsets[0].offs == 0);

    // Cool down -> peak-hold stays high until ResetPeaks(), trendDir turns negative
    virt->SetWorkload(5, 5, 18);
    for (int i = 0; i < 12; ++i) {
        engine.StepCycle("11/27/2026 04:00:20");
    }
    assert(engine.Snapshot().sensors[0].peakTempC >= peakBeforeCool);
    assert(engine.Snapshot().sensors[0].trendDir <= 0);
    assert(!engine.Snapshot().overheatAlert);

    engine.ResetPeaks();
    assert(engine.Snapshot().sensors[0].peakTempC == engine.Snapshot().sensors[0].biasedTempC);

    engine.SetTransport(virt, true);
    assert(engine.Snapshot().sandboxActive);
    engine.SetLastSavedIniTime("11/27/2026 04:00:25");
    assert(engine.Snapshot().lastSavedIniTime == "11/27/2026 04:00:25");
}

void TestAutoPowerSwitchingAndIniRoundTrip() {
    const auto* p1 = ModelDatabase::FindById("p1-gen7-9-ultra");
    assert(p1 != nullptr);

    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *p1, ThermalProfileKind::Balanced);
    cfg.autoPowerSwitch = true;
    cfg.acThermalProfile = ThermalProfileKind::Performance;
    cfg.batteryThermalProfile = ThermalProfileKind::Whisper;
    cfg.uiStyle = UiStyle::MiniHud;
    cfg.ignoreSensors = "pci,xc3";
    cfg.sensorOffsets[0].offs = 3;
    cfg.log2File = true;
    cfg.transportPreference = TransportTier::Auto;

    const std::string ini = IniConfig::Serialize(cfg, p1);
    const AppConfig parsed = IniConfig::Parse(ini);
    assert(parsed.autoPowerSwitch == true);
    assert(parsed.acThermalProfile == ThermalProfileKind::Performance);
    assert(parsed.batteryThermalProfile == ThermalProfileKind::Whisper);
    assert(parsed.uiStyle == UiStyle::MiniHud);
    assert(parsed.sensorOffsets[0].offs == 3);
    assert(parsed.ignoreSensors == "pci,xc3");

    auto virt = std::make_shared<VirtualEcTransport>(*p1);
    virt->Initialize();
    SmartCurveEngine engine(parsed, virt);

    // Battery transition switches to Whisper while preserving custom offsets & ignoreSensors
    assert(engine.SetPowerSource(false, *p1));
    assert(!engine.Snapshot().onAcPower);
    assert(engine.Config().thermalProfile == ThermalProfileKind::Whisper);
    assert(engine.Config().sensorOffsets[0].offs == 3);
    assert(engine.Config().ignoreSensors == "pci,xc3");
    assert(engine.Config().log2File == true);
    assert(engine.Config().uiStyle == UiStyle::MiniHud);

    // Repeating same power state does not re-trigger
    assert(!engine.SetPowerSource(false, *p1));

    // AC transition switches to Performance while preserving custom settings
    assert(engine.SetPowerSource(true, *p1));
    assert(engine.Snapshot().onAcPower);
    assert(engine.Config().thermalProfile == ThermalProfileKind::Performance);
    assert(engine.Config().sensorOffsets[0].offs == 3);
    assert(engine.Config().ignoreSensors == "pci,xc3");
}

void TestEmergencyProtocolAndGlitchTrigger() {
    const auto& p1 = ModelDatabase::DefaultModel();
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, p1, ThermalProfileKind::Balanced);
    cfg.iconLevels = {55, 72, 80};
    cfg.manModeExit = 78;
    cfg.criticalTempC = 78;
    cfg.maxReadErrors = 3;

    auto virt = std::make_shared<VirtualEcTransport>(p1);
    virt->Initialize();
    SmartCurveEngine engine(cfg, virt);

    // Nominal cool idle -> no glitch, no emergency
    virt->SetWorkload(10, 5, 22);
    for (int i = 0; i < 6; ++i) {
        engine.StepCycle("11/27/2026 04:55:00");
    }
    assert(!engine.Snapshot().glitchActive);
    assert(engine.Snapshot().glitchIntensity == 0.0f);
    assert(!engine.Snapshot().emergencyActive);

    // High temp (> 72C) -> triggers screen-space glitch shader & critical thermal Emergency Protocol (>= 78C)
    virt->SetWorkload(100, 100, 38);
    for (int i = 0; i < 12; ++i) {
        engine.StepCycle("11/27/2026 04:55:05");
    }
    assert(engine.Snapshot().glitchActive);
    assert(engine.Snapshot().glitchIntensity >= 0.28f);
    assert(engine.Snapshot().criticalThermalEvent);
    assert(engine.Snapshot().emergencyActive);
    assert(!engine.Snapshot().emergencyLog.empty());
    assert(!engine.Snapshot().emergencyReason.empty());

    // Cool back down -> glitch & thermal emergency clear, recovery logged
    virt->SetWorkload(5, 5, 18);
    for (int i = 0; i < 16; ++i) {
        engine.StepCycle("11/27/2026 04:55:15");
    }
    assert(!engine.Snapshot().glitchActive);
    assert(!engine.Snapshot().criticalThermalEvent);
    assert(!engine.Snapshot().emergencyActive);

    // Fan stall hardware fault (>= 2 consecutive zero-RPM active cycles) triggers Emergency Protocol
    engine.SetMode(FanMode::Manual);
    engine.SetFanManualLevel(0, 5);
    engine.StepCycle("11/27/2026 04:55:20");
    virt->InjectFanFault(true);
    engine.StepCycle("11/27/2026 04:55:22");
    engine.StepCycle("11/27/2026 04:55:24");
    assert(engine.Snapshot().fanHardwareFailure);
    assert(engine.Snapshot().emergencyActive);

    // Restore fan health -> clears stall
    virt->InjectFanFault(false);
    engine.StepCycle("11/27/2026 04:55:26");
    assert(!engine.Snapshot().fanHardwareFailure);
    assert(!engine.Snapshot().emergencyActive);

    // Consecutive EC read errors trigger Emergency Protocol at the transient grace threshold (3)
    virt->InjectReadError(true);
    assert(!engine.StepCycle("11/27/2026 04:55:28"));
    assert(!engine.Snapshot().emergencyActive);
    virt->InjectReadError(true);
    assert(!engine.StepCycle("11/27/2026 04:55:30"));
    assert(!engine.Snapshot().emergencyActive);
    virt->InjectReadError(true);
    assert(!engine.StepCycle("11/27/2026 04:55:32"));
    assert(engine.Snapshot().emergencyActive);
    assert(engine.Snapshot().fanHardwareFailure);
}

void TestFahrenheitConversionAndSingleFanStallGuard() {
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen5-7-ultra");
    assert(t14 != nullptr && t14->fanCount == 1);

    // 1. Unit conversion C -> F -> C and preset preservation in Fahrenheit mode
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Balanced);
    const int origExitC = cfg.manModeExit;
    const int origStep0C = cfg.smartLevels1.front().tempC;

    IniConfig::ConvertTemperatureUnit(cfg, true);
    assert(cfg.fahrenheit);
    assert(cfg.manModeExit > 120);
    assert(cfg.smartLevels1.front().tempC >= 100);

    // Switching preset while in Fahrenheit must keep Fahrenheit values
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Whisper);
    assert(cfg.fahrenheit);
    assert(cfg.smartLevels1.front().tempC >= 110);

    const std::string fIni = IniConfig::Serialize(cfg, t14);
    const AppConfig fParsed = IniConfig::Parse(fIni);
    assert(fParsed.fahrenheit);
    assert(fParsed.smartLevels1.front().tempC == cfg.smartLevels1.front().tempC);

    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Balanced);
    IniConfig::ConvertTemperatureUnit(cfg, false);
    assert(!cfg.fahrenheit);
    assert(cfg.manModeExit == origExitC);
    assert(cfg.smartLevels1.front().tempC == origStep0C);

    // 2. Single-fan ThinkPad must NOT trigger false Fan 2 stall even when manualFansLinked == false
    cfg.manualFansLinked = false;
    auto virtSingle = std::make_shared<VirtualEcTransport>(*t14);
    virtSingle->Initialize();
    SmartCurveEngine singleEngine(cfg, virtSingle);
    singleEngine.SetFanCount(t14->fanCount);
    singleEngine.SetMode(FanMode::Manual);
    singleEngine.SetFanManualLevel(0, 4);
    singleEngine.SetFanManualLevel(1, 4);
    for (int i = 0; i < 4; ++i) {
        singleEngine.StepCycle("11/27/2026 05:10:00");
    }
    assert(singleEngine.Snapshot().fan1Rpm > 0);
    assert(singleEngine.Snapshot().fan2Rpm == 0);
    assert(!singleEngine.Snapshot().fanHardwareFailure);
    assert(!singleEngine.Snapshot().emergencyActive);
}

// A transport without a tachometer must never report a fan stall just because RPM reads 0.
void TestNoTachometerTransportDoesNotRaiseFanStall() {
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    assert(t14);
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Balanced);

    auto transport = std::make_shared<NoTachometerTransport>();
    SmartCurveEngine engine(cfg, transport);
    engine.SetFanCount(t14->fanCount);
    engine.SetMode(FanMode::Manual);
    engine.SetFanManualLevel(0, 4);
    for (int i = 0; i < 6; ++i) {
        engine.StepCycle("11/27/2026 06:00:00");
    }
    assert(!engine.Snapshot().fanHardwareFailure);
    assert(engine.Snapshot().readErrorCount == 0);
}

void TestCriticalTempDecouplingAndUseTwr() {
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    assert(t14 != nullptr);

    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Balanced);
    assert(cfg.criticalTempC == 95);
    assert(cfg.manModeExit == 78);
    assert(cfg.iconLevels[1] == 75);

    cfg.useTwr = true;
    const std::string ini = IniConfig::Serialize(cfg, t14);
    assert(ini.contains("CriticalTempC=95"));
    assert(ini.contains("UseTWR=1"));
    const AppConfig parsed = IniConfig::Parse(ini);
    assert(parsed.criticalTempC == 95);
    assert(parsed.useTwr == true);

    class FixedTempTransport final : public IEcTransport {
    public:
        int tempC = 80;
        uint8_t writtenLevel = 0;
        bool failReads = false;
        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "FixedTempTest"; }
        TransportTier Tier() const override { return TransportTier::VirtualDryRun; }
        bool SupportsRawEcWrite() const override { return false; }
        bool ReadTelemetry(EcRawState& outState) override {
            if (failReads) {
                outState.valid = false;
                return false;
            }
            outState = EcRawState{};
            outState.rawSensors[0] = tempC;
            outState.fan1Ctrl = writtenLevel;
            outState.fan1Rpm = 3500;
            outState.rpmValid = true;
            outState.valid = true;
            return true;
        }
        bool WriteFanLevel(int, int level) override {
            writtenLevel = static_cast<uint8_t>(level);
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    auto tr = std::make_shared<FixedTempTransport>();
    SmartCurveEngine engine(parsed, tr);
    engine.SetFanCount(1);

    // At 80 C with IconLevels[1]=75 and CriticalTempC=95: glitch warns, NO false emergency
    tr->tempC = 80;
    engine.StepCycle("11/27/2026 07:00:00");
    assert(engine.Snapshot().glitchActive);
    assert(!engine.Snapshot().overheatAlert);
    assert(!engine.Snapshot().emergencyActive);

    // At 95 C: CriticalTempC reached -> emergency active
    tr->tempC = 95;
    engine.StepCycle("11/27/2026 07:00:02");
    assert(engine.Snapshot().overheatAlert);
    assert(engine.Snapshot().criticalThermalEvent);
    assert(engine.Snapshot().emergencyActive);

    // Recover below 95 C -> clears
    tr->tempC = 70;
    engine.StepCycle("11/27/2026 07:00:04");
    assert(!engine.Snapshot().emergencyActive);

    // Same-cycle ManModeExit switch from Manual -> Smart
    engine.SetMode(FanMode::Manual);
    engine.SetFanManualLevel(0, 1);
    engine.StepCycle("11/27/2026 07:00:06");
    assert(engine.Snapshot().currentMode == FanMode::Manual);
    tr->tempC = 82; // > manModeExit (78)
    engine.StepCycle("11/27/2026 07:00:08");
    assert(engine.Snapshot().currentMode == FanMode::Smart);
    assert(tr->writtenLevel > 1);
}

void TestTransientEcContentionGraceAndFrameBudget() {
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    assert(t14 != nullptr);
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Balanced);
    cfg.maxReadErrors = 5;

    auto virt = std::make_shared<VirtualEcTransport>(*t14);
    virt->Initialize();
    SmartCurveEngine engine(cfg, virt);
    engine.SetFanCount(1);

    // 1 and 2 transient EC errors should NOT trigger Emergency when maxReadErrors=5 (grace threshold=3)
    virt->InjectReadError(true);
    assert(!engine.StepCycle("11/27/2026 07:10:00"));
    assert(engine.Snapshot().readErrorCount == 1);
    assert(!engine.Snapshot().emergencyActive);

    virt->InjectReadError(true);
    assert(!engine.StepCycle("11/27/2026 07:10:02"));
    assert(engine.Snapshot().readErrorCount == 2);
    assert(!engine.Snapshot().emergencyActive);

    // 3rd consecutive error triggers emergency warning while keeping mode until maxReadErrors=5
    virt->InjectReadError(true);
    assert(!engine.StepCycle("11/27/2026 07:10:04"));
    assert(engine.Snapshot().readErrorCount == 3);
    assert(engine.Snapshot().emergencyActive);

    // Recover before 5 -> error count resets
    assert(engine.StepCycle("11/27/2026 07:10:06"));
    assert(engine.Snapshot().readErrorCount == 0);

    // FrameBudgetMonitor checks: under-budget stays capped at 60 FPS with 0 drops
    FrameBudgetMonitor fbm;
    for (int i = 0; i < 10; ++i) {
        fbm.RecordFrame(3.2, 2.1, 1.1, "11/27/2026 07:15:00", "HUD");
    }
    auto st = fbm.Stats();
    assert(st.fps == 60.0);
    assert(st.droppedFrames == 0);
    assert(fbm.ConsumePendingDropLogs().empty());

    // Over-budget (> 16.67ms) records dropped frame and queues log line
    fbm.RecordFrame(25.0, 21.0, 4.0, "11/27/2026 07:15:01", "GLITCH");
    st = fbm.Stats();
    assert(st.droppedFrames == 1);
    const auto dropLogs = fbm.ConsumePendingDropLogs();
    assert(dropLogs.size() == 1);
    assert(dropLogs[0].contains("FRAME_DROP"));
    assert(dropLogs[0].contains("GLITCH"));

    namespace fs = std::filesystem;
    const fs::path tmpDir = fs::temp_directory_path() / "tpfanctrl3_fbm_test";
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
    fs::create_directories(tmpDir, ec);
    FileLogger logger(tmpDir.string(), 256);
    logger.AppendFrameBudgetLogs(dropLogs);
    assert(fs::exists(logger.FrameBudgetLogPath()));
    fs::remove_all(tmpDir, ec);

    fbm.Reset();
    assert(fbm.Stats().totalFrames == 0);
    assert(fbm.Stats().droppedFrames == 0);
}

void TestManualCriticalEscalationCurveSanitizeAndAutoFix() {
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    const auto* p1 = ModelDatabase::FindById("p1-gen7-9-ultra");
    const auto* arm = ModelDatabase::FindById("t14s-gen6-snapdragon");
    assert(t14 && p1 && arm);

    // 1. Symmetric temperature conversion & rounding consistency
    for (int c = 35; c <= 105; ++c) {
        const int f = FromInternalCelsius(c, true);
        const int backC = ToInternalCelsius(f, true);
        assert(backC == c);
    }
    assert(ToInternalDeltaC(4, true) == 2);
    assert(ToInternalDeltaC(0, true) == 0);

    // 2. SanitizeCurve: sorts out-of-order steps, snaps fan stops, deduplicates temps, clamps hysteresis
    std::vector<SmartLevelPoint> dirty = {
        {85, 55, -2, 4},
        {60, 2, 1, 1},
        {60, 4, 2, 2},
        {150, 9, 0, -5},
        {10, 0, 0, 0}
    };
    IniConfig::SanitizeCurve(dirty, false);
    assert(dirty.size() >= 4);
    for (size_t i = 0; i < dirty.size(); ++i) {
        assert(dirty[i].tempC >= 30 && dirty[i].tempC <= 105);
        assert(dirty[i].hystUp >= 0 && dirty[i].hystDown >= 0);
        assert(SnapToDiscreteFanStop(dirty[i].fanLevel) == dirty[i].fanLevel);
        if (i > 0) {
            assert(dirty[i].tempC > dirty[i - 1].tempC);
        }
    }

    // 3. AutoFix repairs all critical and warning codes cleanly
    AppConfig broken = IniConfig::CreateDefault();
    broken.cycleSeconds = 120;
    broken.activeMode = 9;
    broken.manModeExit = 200;
    broken.criticalTempC = 25;
    broken.iconLevels = {80, 60, 50};
    broken.ignoreSensors = "cpu,gpu,no5";
    broken.lev64Norm = false;
    broken.smartLevels1 = {{75, 55, -1, 0}, {60, 2, 0, 0}};
    broken.dualFanIndependent = true;
    broken.transportPreference = TransportTier::DirectEc;

    assert(IniConfig::AutoFix(broken, arm, ""));
    const auto armRep = IniConfig::Validate(broken, arm);
    assert(armRep.valid);
    assert(armRep.errorCount == 0);
    assert(!broken.dualFanIndependent);
    assert(broken.transportPreference == TransportTier::NativeWmiAcpi);

    // 4. CriticalTemp escalation over Manual Mode even if ManModeExit > CriticalTempC
    class ProbeTransport final : public IEcTransport {
    public:
        int cpuC = 50;
        int gpuC = 45;
        uint8_t writtenLevel = 0;
        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "ProbeTest"; }
        TransportTier Tier() const override { return TransportTier::VirtualDryRun; }
        bool SupportsRawEcWrite() const override { return false; }
        bool ReadTelemetry(EcRawState& outState) override {
            outState = EcRawState{};
            outState.rawSensors[0] = cpuC;
            outState.rawSensors[3] = gpuC;
            outState.fan1Ctrl = writtenLevel;
            outState.fan2Ctrl = writtenLevel;
            outState.fan1Rpm = 2800;
            outState.fan2Rpm = 2800;
            outState.rpmValid = true;
            outState.valid = true;
            return true;
        }
        bool WriteFanLevel(int, int level) override {
            writtenLevel = static_cast<uint8_t>(level);
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    AppConfig safetyCfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(safetyCfg, *p1, ThermalProfileKind::Balanced);
    safetyCfg.criticalTempC = 82;
    safetyCfg.manModeExit = 95; // intentionally higher than criticalTempC
    safetyCfg.ignoreSensors = "no5";

    auto probeTr = std::make_shared<ProbeTransport>();
    SmartCurveEngine safetyEng(safetyCfg, probeTr);
    safetyEng.SetFanCount(2);
    safetyEng.SetMode(FanMode::Manual);
    safetyEng.SetFanManualLevel(0, 0);
    safetyEng.StepCycle("11/27/2026 08:00:00");
    assert(safetyEng.Snapshot().currentMode == FanMode::Manual);
    assert(probeTr->writtenLevel == 0);

    // Reaching criticalTempC (84 >= 82) MUST escalate out of Manual mode even when 84 < manModeExit (95)
    probeTr->cpuC = 84;
    safetyEng.StepCycle("11/27/2026 08:00:02");
    assert(safetyEng.Snapshot().criticalThermalEvent);
    assert(safetyEng.Snapshot().currentMode == FanMode::Smart);
    assert(probeTr->writtenLevel >= 5);

    // 5. SetFanSensorSource picks cpu or gpu cleanly and falls back when ignored
    probeTr->cpuC = 52;
    probeTr->gpuC = 71;
    safetyEng.SetFanSensorSource(0, "gpu");
    safetyEng.StepCycle("11/27/2026 08:00:04");
    assert(safetyEng.Snapshot().fan1TargetTempC == 71);
    safetyEng.SetFanSensorSource(0, "cpu");
    safetyEng.StepCycle("11/27/2026 08:00:06");
    assert(safetyEng.Snapshot().fan1TargetTempC == 52);
    safetyEng.SetFanSensorSource(0, "max");
    safetyEng.StepCycle("11/27/2026 08:00:08");
    assert(safetyEng.Snapshot().fan1TargetTempC == 71);
}

void TestProductionGuardsPassiveModeAndTransportMetadata() {
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    assert(t14 != nullptr);

    // 1. Non-Windows/headless SMBIOS & WMI transport never fabricates telemetry or fake ThinkPad identity
#ifndef _WIN32
    const auto host = WinAcpiWmiTransport::DetectHostHardware();
    assert(!host.isThinkPad);
    assert(host.smbiosVersion.empty());

    WinAcpiWmiTransport wmi(*t14);
    assert(!wmi.Initialize());
    EcRawState raw{};
    assert(!wmi.ReadTelemetry(raw));
    assert(!raw.valid);
    assert(!wmi.SupportsBluetoothControl());
    assert(!wmi.LastErrorDetail().empty());

    DynamicEcPortTransport ec(*t14);
    assert(!ec.Initialize());
    assert(!ec.SupportsBluetoothControl());
    assert(ec.ActualCtrlPort() == 0);
    assert(ec.ActualDataPort() == 0);
    assert(!ec.LastErrorDetail().empty());
#endif

    // 2. Active=0 starts in passive monitor mode (blocks EC fan writes), explicit user action promotes ActiveMode
    class WriteTrackingTransport final : public IEcTransport {
    public:
        int writeCount = 0;
        int lastLevel = 0x80;
        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "WriteTracker"; }
        TransportTier Tier() const override { return TransportTier::VirtualDryRun; }
        bool SupportsRawEcWrite() const override { return false; }
        bool SupportsBluetoothControl() const override { return false; }
        std::string LastErrorDetail() const override { return "No EC Bluetooth register"; }
        bool ReadTelemetry(EcRawState& outState) override {
            outState = EcRawState{};
            outState.rawSensors[0] = 75;
            outState.fan1Ctrl = static_cast<uint8_t>(lastLevel);
            outState.fan1Rpm = 3200;
            outState.rpmValid = true;
            outState.valid = true;
            return true;
        }
        bool WriteFanLevel(int, int level) override {
            ++writeCount;
            lastLevel = level;
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    AppConfig passiveCfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(passiveCfg, *t14, ThermalProfileKind::Balanced);
    passiveCfg.activeMode = 0;

    auto tr = std::make_shared<WriteTrackingTransport>();
    SmartCurveEngine passiveEng(passiveCfg, tr);
    passiveEng.SetFanCount(1);
    passiveEng.SetHostStatus(true, false, true);
    assert(passiveEng.Snapshot().isElevated);
    assert(!passiveEng.Snapshot().serviceInstalled);
    assert(passiveEng.Snapshot().serviceRunning);
    assert(!passiveEng.Snapshot().bluetoothSupported);
    assert(passiveEng.Snapshot().lastHardwareDetail == "No EC Bluetooth register");

    passiveEng.StepCycle("11/27/2026 09:00:00");
    assert(tr->writeCount == 0);

    // ToggleBluetooth on unsupported transport refuses cleanly without faking Bluetooth state
    passiveEng.ToggleBluetooth();
    assert(!passiveEng.Snapshot().bluetoothEnabled);

    // Explicit user SetMode promotes ActiveMode from 0 -> 2 and enables fan writes
    passiveEng.SetMode(FanMode::Smart);
    assert(passiveEng.Config().activeMode == 2);
    passiveEng.StepCycle("11/27/2026 09:00:02");
    assert(tr->writeCount >= 1);
}

void TestAuditBugFixesAndRegressions() {
    // 1. Strict INI parsing & clamping
    const std::string dirtyIni =
        "MaxReadErrors=9999\n"
        "ReIcCycle=999999\n"
        "Level=42 foo 3\n"
        "SensorName5abc=BAD\n"
        "SensorOffset1abc=5\n";
    const AppConfig parsed = IniConfig::Parse(dirtyIni);
    assert(parsed.maxReadErrors == 100);
    assert(parsed.reIcCycleSeconds == 86400);
    assert(parsed.smartLevels1.size() == 5);
    assert(parsed.smartLevels1.front().tempC == 50); // fallback curve used instead of malformed "42 foo 3"
    assert(parsed.sensorNames[4] != "BAD");
    assert(parsed.sensorOffsets[0].offs == 0);

    // 2. SanitizeCurve with >80 points across [30, 105] guarantees strict monotonicity & bounds
    std::vector<SmartLevelPoint> crowded;
    for (int i = 0; i < 95; ++i) {
        crowded.push_back({120 - (i % 90), (i % 8), 2, 3});
    }
    IniConfig::SanitizeCurve(crowded, false);
    assert(!crowded.empty());
    assert(crowded.size() <= 76);
    for (size_t i = 0; i < crowded.size(); ++i) {
        assert(crowded[i].tempC >= 30 && crowded[i].tempC <= 105);
        if (i > 0) {
            assert(crowded[i].tempC > crowded[i - 1].tempC);
        }
    }

    // 3. Validate checks fan2SmartLevels2 when dualFanIndependent == true
    const auto* p1 = ModelDatabase::FindById("p1-gen7-9-ultra");
    assert(p1 != nullptr);
    AppConfig fan2Bad = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(fan2Bad, *p1, ThermalProfileKind::Balanced);
    fan2Bad.dualFanIndependent = true;
    fan2Bad.fan2SmartLevels2 = {{80, 5, 0, 0}, {65, 2, 0, 0}}; // non-monotonic Fan 2 Smart Mode 2
    const auto fan2Rep = IniConfig::Validate(fan2Bad, p1);
    assert(!fan2Rep.valid);
    assert(fan2Rep.errorCount >= 1);

    // 4. SmartCurveEngine: AdjustSensorOffset logs " F" in Fahrenheit, biasedTempC clamps >= 1,
    //    and linked/safety writes propagate to fanIndex == 1 on dual-fan hardware without duplicate BIOS logs
    class DualFanRecorderTransport final : public IEcTransport {
    public:
        int tempC = 72;
        bool failRead = false;
        std::array<uint8_t, 2> fanCtrl{0x80, 0x80};
        std::vector<std::pair<int, int>> writes;

        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "DualFanRecorder"; }
        TransportTier Tier() const override { return TransportTier::VirtualDryRun; }
        bool SupportsRawEcWrite() const override { return true; }
        bool ReadTelemetry(EcRawState& outState) override {
            if (failRead) {
                outState = EcRawState{};
                return false;
            }
            outState = EcRawState{};
            outState.rawSensors[0] = tempC;
            outState.fan1Ctrl = fanCtrl[0];
            outState.fan2Ctrl = fanCtrl[1];
            outState.fan1Rpm = fanCtrl[0] == 0 ? 0 : 3200;
            outState.fan2Rpm = fanCtrl[1] == 0 ? 0 : 3200;
            outState.rpmValid = true;
            outState.valid = true;
            return true;
        }
        bool WriteFanLevel(int fanIndex, int level) override {
            writes.emplace_back(fanIndex, level);
            if (fanIndex == 0 || fanIndex == 1) {
                fanCtrl[static_cast<size_t>(fanIndex)] = static_cast<uint8_t>(level);
            }
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    AppConfig dualCfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(dualCfg, *p1, ThermalProfileKind::Balanced);
    dualCfg.dualFanIndependent = false;
    dualCfg.manualFansLinked = true;
    dualCfg.showBiasedTemps = true;
    dualCfg.maxReadErrors = 2;
    IniConfig::ConvertTemperatureUnit(dualCfg, true);

    auto recTr = std::make_shared<DualFanRecorderTransport>();
    SmartCurveEngine eng(dualCfg, recTr);
    eng.SetFanCount(p1->fanCount);

    // Offset adjustment in Fahrenheit logs " F" (not " C")
    eng.AdjustSensorOffset(0, +15);
    assert(eng.Config().sensorOffsets[0].offs == 15);
    assert(!eng.Snapshot().logs.empty());
    assert(eng.Snapshot().logs.back().ends_with(" F"));

    // Cool sensor (10C) with +15 offset clamps biasedTempC to >= 1 (not -5)
    recTr->tempC = 10;
    eng.StepCycle("11/27/2026 10:00:00");
    assert(eng.Snapshot().sensors[0].biasedTempC == 1);

    // Clear offset and verify linked Smart writes both fanIndex=0 and fanIndex=1
    eng.AdjustSensorOffset(0, -15);
    recTr->tempC = 76;
    recTr->writes.clear();
    eng.StepCycle("11/27/2026 10:00:02");
    bool sawFan0 = false;
    bool sawFan1 = false;
    for (const auto& [idx, lvl] : recTr->writes) {
        if (idx == 0 && lvl > 0 && lvl != 0x80) sawFan0 = true;
        if (idx == 1 && lvl > 0 && lvl != 0x80) sawFan1 = true;
    }
    assert(sawFan0 && sawFan1);
    assert(recTr->fanCtrl[0] == recTr->fanCtrl[1]);

    // Lid close restores 0x80 on both fans AND subsequent StepCycle must NOT duplicate "Change Mode -> BIOS (0x80)"
    recTr->writes.clear();
    eng.OnLidStateChanged(true);
    assert(recTr->fanCtrl[0] == 0x80 && recTr->fanCtrl[1] == 0x80);
    const size_t logsBeforeStep = eng.Snapshot().logs.size();
    eng.StepCycle("11/27/2026 10:00:04");
    for (size_t i = logsBeforeStep; i < eng.Snapshot().logs.size(); ++i) {
        assert(!eng.Snapshot().logs[i].contains("Change Mode -> BIOS (0x80)"));
    }

    // Re-open lid -> back to Smart, then MaxReadErrors forces 0x80 on both fans without duplicate BIOS log
    eng.OnLidStateChanged(false);
    eng.StepCycle("11/27/2026 10:00:06");
    recTr->failRead = true;
    eng.StepCycle("11/27/2026 10:00:08"); // error 1/2
    eng.StepCycle("11/27/2026 10:00:10"); // error 2/2 -> failsafe 0x80 both fans
    assert(eng.Snapshot().currentMode == FanMode::Bios);
    assert(recTr->fanCtrl[0] == 0x80 && recTr->fanCtrl[1] == 0x80);
    recTr->failRead = false;
    const size_t logsBeforeRecover = eng.Snapshot().logs.size();
    eng.StepCycle("11/27/2026 10:00:12");
    for (size_t i = logsBeforeRecover; i < eng.Snapshot().logs.size(); ++i) {
        assert(!eng.Snapshot().logs[i].contains("Change Mode -> BIOS (0x80)"));
    }

    // Linked Manual mode transition 3 -> 5 writes both fanIndex=0 and fanIndex=1 on dual-fan laptops
    eng.SetMode(FanMode::Manual);
    eng.SetManualFansLinked(true);
    eng.SetFanManualLevel(0, 3);
    eng.StepCycle("11/27/2026 10:00:13");
    assert(recTr->fanCtrl[0] == 3 && recTr->fanCtrl[1] == 3);
    eng.SetFanManualLevel(0, 5);
    eng.StepCycle("11/27/2026 10:00:14");
    assert(recTr->fanCtrl[0] == 5 && recTr->fanCtrl[1] == 5);

    // Explicit Bios mode from Smart writes 0x80 on both fans even when fan2 drifted
    eng.SetMode(FanMode::Smart);
    eng.StepCycle("11/27/2026 10:00:15");
    recTr->fanCtrl[1] = 5;
    eng.SetMode(FanMode::Bios);
    eng.StepCycle("11/27/2026 10:00:16");
    assert(recTr->fanCtrl[0] == 0x80 && recTr->fanCtrl[1] == 0x80);

    // 5. VirtualEcTransport ReadTelemetry resets stale outState cleanly on injected read error
    VirtualEcTransport virt(*p1);
    assert(virt.Initialize());
    EcRawState virtState;
    assert(virt.ReadTelemetry(virtState));
    assert(virtState.valid);

    virtState.rawSensors[0] = 77;
    virtState.fan1Ctrl = 5;
    virt.InjectReadError(true);
    assert(!virt.ReadTelemetry(virtState));
    assert(!virtState.valid);
    assert(virtState.rawSensors[0] == 0);
    assert(virtState.fan1Ctrl == 0x80);
}

void TestAllowlistCpuGateAndWatchdogPolicy() {
    // S1 allowlist at VirtualEcTransport boundary
    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    assert(t14 != nullptr);
    VirtualEcTransport virt(*t14);
    assert(virt.Initialize());
    for (int lvl : {0, 1, 2, 3, 4, 5, 6, 7, 64, 128}) {
        assert(IsWritableFanLevel(lvl));
        assert(virt.WriteFanLevel(0, lvl));
    }
    for (int bad : {-1, 8, 9, 63, 65, 127, 255}) {
        assert(!IsWritableFanLevel(bad));
        assert(!virt.WriteFanLevel(0, bad));
    }

    // DynamicEcPortTransport RestoreBiosControl & DumpEcRange fail safely when uninitialized
    DynamicEcPortTransport dyn(*t14);
    assert(!dyn.RestoreBiosControl(1));
    std::array<uint8_t, 256> dumpBuf{};
    bool allZero = false;
    assert(!dyn.DumpEcRange(0, 16, dumpBuf, allZero));

    // S8 WatchdogPolicy boundary cases
    assert(DecideWatchdogAction({4999, 0, false, true, 5000}) == WatchdogAction::KeepWaiting);
    assert(DecideWatchdogAction({5000, 0, false, true, 5000}) == WatchdogAction::RestoreAndExit);
    assert(DecideWatchdogAction({99999, 0, true, false, 5000}) == WatchdogAction::ExitCleanly);
    assert(DecideWatchdogAction({10, 0, false, false, 5000}) == WatchdogAction::RestoreAndExit);

    // S3 CPU-validity gate: real transport returning rawSensors[0]=0 sends 0x80 ONCE and holds
    class RealDirectMockTransport final : public IEcTransport {
    public:
        int cpuRaw = 0;
        int writesBios = 0;
        int writesNonBios = 0;
        uint8_t fan1 = 4;
        uint8_t fan2 = 4;
        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "PawnIO Direct Mock"; }
        TransportTier Tier() const override { return TransportTier::DirectEc; }
        bool SupportsRawEcWrite() const override { return true; }
        bool ReadTelemetry(EcRawState& outState) override {
            outState = EcRawState{};
            outState.rawSensors[0] = cpuRaw;
            outState.fan1Ctrl = fan1;
            outState.fan2Ctrl = fan2;
            outState.fan1Rpm = 3100;
            outState.fan2Rpm = 3100;
            outState.rpmValid = true;
            outState.valid = true;
            return true;
        }
        bool WriteFanLevel(int fanIndex, int level) override {
            if (level == 0x80) ++writesBios;
            else ++writesNonBios;
            if (fanIndex == 0) fan1 = static_cast<uint8_t>(level);
            else fan2 = static_cast<uint8_t>(level);
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    auto tr = std::make_shared<RealDirectMockTransport>();
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Balanced);
    SmartCurveEngine engine(cfg, tr);
    engine.SetFanCount(2);
    engine.SetModelVerification(true, t14->evidence);
    engine.SetWritePermission(true);
    engine.SetRequireWatchdogForDirectEc(true);
    engine.SetWatchdogAlive(true);
    engine.SetMode(FanMode::Manual);
    engine.SetFanManualLevel(0, 5);

    // 3 cycles with rawSensors[0]==0 -> writes 0x80 once per fan (total 2), zero non-0x80 writes
    assert(!engine.StepCycle("11/28/2026 01:00:00"));
    assert(!engine.StepCycle("11/28/2026 01:00:02"));
    assert(!engine.StepCycle("11/28/2026 01:00:04"));
    assert(!engine.Snapshot().cpuTempValid);
    assert(tr->writesBios == 2);
    assert(tr->writesNonBios == 0);

    // Restoring valid CPU temp clears hold, and dropping watchdogAlive blocks non-0x80 writes (S8)
    tr->cpuRaw = 60;
    engine.SetWatchdogAlive(false);
    engine.StepCycle("11/28/2026 01:00:06");
    assert(engine.Snapshot().cpuTempValid);
    assert(tr->writesNonBios == 0);

    engine.SetWatchdogAlive(true);
    engine.StepCycle("11/28/2026 01:00:08");
    assert(tr->writesNonBios >= 1);
}

void TestFaultInjectionSuite() {
    enum class FaultMode { Nominal, Timeout, AllOnes, Stall, NoCpu, Deny };

    class FaultyTransport final : public IEcTransport {
    public:
        FaultMode mode = FaultMode::Nominal;
        std::array<uint8_t, 2> ctrl{0x80, 0x80};
        std::vector<std::pair<int, int>> writes;

        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "FaultyTransport"; }
        TransportTier Tier() const override { return TransportTier::DirectEc; }
        bool SupportsRawEcWrite() const override { return mode != FaultMode::Deny; }
        bool ReadTelemetry(EcRawState& outState) override {
            outState = EcRawState{};
            switch (mode) {
                case FaultMode::Timeout:
                    return false;
                case FaultMode::AllOnes:
                    outState.rawSensors.fill(0xFF);
                    outState.fan1Ctrl = 0xFF;
                    outState.fan2Ctrl = 0xFF;
                    outState.fan1Rpm = DecodeTachometerRpm(0xFF, 0xFF, 2400);
                    outState.rpmValid = true;
                    outState.valid = true;
                    return true;
                case FaultMode::Stall:
                    outState.rawSensors[0] = 68;
                    outState.fan1Ctrl = 4;
                    outState.fan1Rpm = 0;
                    outState.rpmValid = true;
                    outState.valid = true;
                    return true;
                case FaultMode::NoCpu:
                    outState.rawSensors[0] = 0;
                    outState.rawSensors[1] = 55;
                    outState.fan1Ctrl = ctrl[0];
                    outState.fan1Rpm = 2900;
                    outState.rpmValid = true;
                    outState.valid = true;
                    return true;
                case FaultMode::Deny:
                case FaultMode::Nominal:
                    outState.rawSensors[0] = 74;
                    outState.fan1Ctrl = ctrl[0];
                    outState.fan2Ctrl = ctrl[1];
                    outState.fan1Rpm = 3300;
                    outState.fan2Rpm = 3300;
                    outState.rpmValid = true;
                    outState.valid = true;
                    return true;
            }
            return false;
        }
        bool WriteFanLevel(int fanIndex, int level) override {
            if (!IsWritableFanLevel(level)) return false;
            writes.emplace_back(fanIndex, level);
            if (mode == FaultMode::Deny && level != 0x80) return false;
            if (fanIndex == 0 || fanIndex == 1) ctrl[static_cast<size_t>(fanIndex)] = static_cast<uint8_t>(level);
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    const auto* t14 = ModelDatabase::FindById("t14-t14s-gen1-4-intel");
    assert(t14 != nullptr);
    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *t14, ThermalProfileKind::Performance);
    cfg.maxReadErrors = 3;

    auto tr = std::make_shared<FaultyTransport>();
    SmartCurveEngine eng(cfg, tr);
    eng.SetFanCount(1);
    eng.SetModelVerification(true, t14->evidence);

    // Timeout -> MaxReadErrors reverts to BIOS 0x80
    eng.SetMode(FanMode::Manual);
    eng.SetFanManualLevel(0, 5);
    eng.StepCycle("11/28/2026 01:05:00");
    tr->mode = FaultMode::Timeout;
    tr->writes.clear();
    eng.StepCycle("11/28/2026 01:05:02");
    eng.StepCycle("11/28/2026 01:05:04");
    eng.StepCycle("11/28/2026 01:05:06");
    assert(eng.Snapshot().currentMode == FanMode::Bios);
    assert(!tr->writes.empty() && tr->writes.back().second == 0x80);

    // AllOnes -> 0xFF treated as invalid (< 128 rule), triggers NoCpuTemp BIOS restore
    tr->mode = FaultMode::AllOnes;
    tr->writes.clear();
    assert(!eng.StepCycle("11/28/2026 01:05:08"));
    assert(!eng.Snapshot().cpuTempValid);

    // Stall -> 2 cycles at 0 RPM triggers fanHardwareFailure
    tr->mode = FaultMode::Stall;
    eng.StepCycle("11/28/2026 01:05:10");
    eng.StepCycle("11/28/2026 01:05:12");
    assert(eng.Snapshot().fanHardwareFailure);
    assert(eng.Snapshot().emergencyActive);

    // NoCpu -> blocks non-0x80 writes
    tr->mode = FaultMode::NoCpu;
    eng.SetMode(FanMode::Manual);
    eng.SetFanManualLevel(0, 6);
    tr->writes.clear();
    assert(!eng.StepCycle("11/28/2026 01:05:14"));
    for (const auto& [idx, lvl] : tr->writes) {
        (void)idx;
        assert(lvl == 0x80);
    }

    // Deny -> WriteFanLevel fails cleanly, lastActionLine logs FAILED!!
    tr->mode = FaultMode::Deny;
    eng.StepCycle("11/28/2026 01:05:16");
    assert(eng.Snapshot().lastActionLine.contains("FAILED!!"));
}

void TestModelVerificationTruthAndWriteGating() {
    const auto& all = ModelDatabase::AllModels();
    assert(all.size() == 17);
    int verifiedCount = 0;
    for (const auto& m : all) {
        if (m.verified) {
            ++verifiedCount;
            assert(m.id == "t14-t14s-gen1-4-intel");
            assert(!m.evidence.empty());
        } else {
            assert(m.evidence.empty());
        }
    }
    assert(verifiedCount == 1);

    // Unverified model write gating on real transport
    const auto* x1u = ModelDatabase::FindById("x1c-gen12-14-ultra");
    assert(x1u != nullptr && !x1u->verified);

    class TrackingRealTransport final : public IEcTransport {
    public:
        std::vector<int> written;
        uint8_t ctrl = 0x80;
        bool Initialize() override { return true; }
        void Shutdown() override {}
        std::string Name() const override { return "PawnIO"; }
        TransportTier Tier() const override { return TransportTier::DirectEc; }
        bool SupportsRawEcWrite() const override { return true; }
        bool ReadTelemetry(EcRawState& outState) override {
            outState = EcRawState{};
            outState.rawSensors[0] = 78;
            outState.fan1Ctrl = ctrl;
            outState.fan1Rpm = 3000;
            outState.rpmValid = true;
            outState.valid = true;
            return true;
        }
        bool WriteFanLevel(int, int level) override {
            written.push_back(level);
            ctrl = static_cast<uint8_t>(level);
            return true;
        }
        bool ToggleBluetooth(bool) override { return false; }
    };

    AppConfig cfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(cfg, *x1u, ThermalProfileKind::Performance);
    cfg.allowUnverifiedWrites = false;

    auto tr = std::make_shared<TrackingRealTransport>();
    SmartCurveEngine eng(cfg, tr);
    eng.SetModelVerification(x1u->verified, x1u->evidence);
    eng.SetMode(FanMode::Manual);
    eng.SetFanManualLevel(0, 6);
    eng.StepCycle("11/28/2026 01:10:00");
    assert(tr->written.empty()); // non-0x80 blocked!

    // Restoring BIOS 0x80 is ALWAYS allowed even on unverified hardware
    tr->ctrl = 4;
    eng.SetMode(FanMode::Bios);
    eng.StepCycle("11/28/2026 01:10:02");
    assert(!tr->written.empty() && tr->written.back() == 0x80);

    // Explicit AllowUnverifiedWrites=1 enables control
    cfg.allowUnverifiedWrites = true;
    eng.UpdateConfig(cfg);
    eng.SetMode(FanMode::Manual);
    eng.SetFanManualLevel(0, 5);
    tr->written.clear();
    eng.StepCycle("11/28/2026 01:10:04");
    assert(!tr->written.empty() && tr->written.back() == 5);
}

void TestEcDiagnosticsAndNonStandardLayout() {
    EcProbeSample classic{};
    classic.readable = true;
    classic.fanCtrlReg = 0x80;
    classic.tachLo = 0xE8;
    classic.tachHi = 0x03; // 1000 RPM
    classic.temps[0] = 54;
    classic.ctrlPort = 0x1604;
    classic.dataPort = 0x1600;
    assert(DetectLayout(classic) == EcLayout::Classic);

    EcProbeSample ns{};
    ns.readable = true;
    ns.fanCtrlReg = 0xFF; // fails Classic
    ns.tachLo = 0xFF;
    ns.tachHi = 0xFF;
    ns.reg93 = 0x04;
    ns.reg95 = 72;
    assert(DetectLayout(ns) == EcLayout::NonStandard);

    EcProbeSample unk{};
    unk.readable = false;
    assert(DetectLayout(unk) == EcLayout::Unknown);

    assert(RedactSerial("PF1ABCDE") == "PF1A****");
    assert(RedactSerial("AB") == "AB");

    EcReportInput in;
    in.appVersion = "3.1.0";
    in.modelId = "l13-l14-l15-l16-gen1-7";
    in.modelName = "ThinkPad L14 Gen 5";
    in.smbios = "21L1";
    in.sku = "PF1ABCDE";
    in.cpu = "Core Ultra 5";
    in.biosVersion = "N40ET10W";
    in.ecVersion = "N40HT10W";
    in.windowsBuild = "26100";
    in.pawnioVersion = "2.2.0";
    in.transportLabel = "Direct EC";
    in.generatedUtc = "2026-11-28T01:15:00Z";
    in.sample = ns;
    in.includeFullScan = true;
    for (size_t i = 0; i < 256; ++i) in.fullScan[i] = static_cast<uint8_t>(i);

    const std::string report = BuildReportText(in);
    assert(report.contains("Layout verdict: NonStandard"));
    assert(report.contains("PF1A****"));
    assert(!report.contains("PF1ABCDE"));
    assert(report.contains("F0:"));
    assert(report.contains(" FF"));

    const std::string url = BuildIssueUrl(in, report);
    assert(url.starts_with("https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues/new?title="));
    assert(url.size() < 9000);
    assert(!url.contains(' '));

    // Verify NonStandard EcMemoryMap registers 0x93/0x95 & read-only behavior
    ThinkPadModelProfile nsProfile = *ModelDatabase::FindById("l13-l14-l15-l16-gen1-7");
    nsProfile.ecLayout = EcLayout::NonStandard;
    const auto nsMap = GetMemoryMapForProfile(nsProfile);
    assert(nsMap.layout == EcLayout::NonStandard);
    assert(nsMap.nsCtrlStatusReg == 0x93);
    assert(nsMap.nsSpeedReg == 0x95);

    DynamicEcPortTransport nsTransport(nsProfile);
    assert(!nsTransport.SupportsRawEcWrite());
}

void TestUpdateCheckAndFixtureParsing() {
    assert(CompareSemver("3.1.0-rc1", "3.1.0") < 0);
    assert(CompareSemver("v3.1.0", "3.1.0") == 0);
    assert(CompareSemver("3.2.0", "3.1.0") > 0);
    assert(CompareSemver("3.1.0", "3.0.9") > 0);

    namespace fs = std::filesystem;
    fs::path fixturePath = "tests/fixtures/release.json";
    if (!fs::exists(fixturePath)) fixturePath = "../tests/fixtures/release.json";
    if (!fs::exists(fixturePath)) fixturePath = "../../tests/fixtures/release.json";
    assert(fs::exists(fixturePath));

    std::ifstream ifs(fixturePath);
    std::ostringstream ss;
    ss << ifs.rdbuf();
    const ReleaseInfo info = ParseReleaseJson(ss.str(), false);
    assert(info.valid);
    assert(info.tagName == "3.1.0");
    assert(info.version == "3.1.0");
    assert(info.preferredAssetName == "TPFanCtrl3-3.1.0-setup.exe");
    assert(!info.checksumsUrl.empty());

    // Multi-arch asset selection: picks x64 on x64 and arm64 on ARM64 regardless of JSON order
    const std::string dualArchJson = R"({
      "tag_name": "v3.1.0",
      "html_url": "https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/tag/v3.1.0",
      "assets": [
        {"name": "TPFanCtrl3-3.1.0-setup-arm64.exe", "browser_download_url": "https://example.test/arm64.exe"},
        {"name": "TPFanCtrl3-3.1.0-setup.exe", "browser_download_url": "https://example.test/x64.exe"}
      ]
    })";
    const ReleaseInfo x64Pick = ParseReleaseJson(dualArchJson, false);
    const ReleaseInfo armPick = ParseReleaseJson(dualArchJson, true);
    assert(x64Pick.preferredAssetName == "TPFanCtrl3-3.1.0-setup.exe");
    assert(armPick.preferredAssetName == "TPFanCtrl3-3.1.0-setup-arm64.exe");

    const std::string sums =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef  TPFanCtrl3-3.1.0-setup.exe\n"
        "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210 *TPFanCtrl3.exe\n";
    const auto parsedSums = ParseSha256Sums(sums);
    assert(parsedSums.size() == 2);
    const std::string exp = FindExpectedSha256(sums, "TPFanCtrl3-3.1.0-setup.exe");
    assert(VerifySha256Match(exp, "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF"));
    assert(!VerifySha256Match(exp, "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"));
}

void TestV31ThermalIntelligenceAndIniExtensions() {
    // W8.1 Anti-yoyo EMA + dwell + raw critical bypass
    SmoothingState smooth{};
    int t = StepTemperatureSmoothing(smooth, 55, 0.35, 6, 2, 95);
    assert(t == 55);
    t = StepTemperatureSmoothing(smooth, 64, 0.35, 6, 2, 95); // filtered ~58, dwell 2s < 6s -> stays 55
    assert(t == 55);
    t = StepTemperatureSmoothing(smooth, 96, 0.35, 6, 2, 95); // raw >= criticalTempC -> instant bypass!
    assert(t == 96);

    // W8.2 Auto Fan Calibration 9-stop sweep + overheat abort
    FanCalibrator cal;
    cal.Start(false);
    assert(cal.IsActive());
    assert(cal.Tick(2000, true, true, true, 3000, 0) == 128);
    assert(cal.CurrentPhase() == FanCalibrator::Phase::Aborted);

    cal.Start(true);
    int lastDesired = 0;
    for (int i = 0; i < 9; ++i) {
        lastDesired = cal.Tick(3000, true, true, false, 1800 + i * 350, 1700 + i * 350);
    }
    assert(lastDesired == -1);
    assert(cal.CurrentPhase() == FanCalibrator::Phase::Done);
    assert(cal.ResultsFan1()[0] == 1800);
    assert(cal.ResultsFan1()[8] > 4000);

    // W8.3 Fan health drift alert
    std::array<int, 10> baseline{};
    baseline[4] = 3200; // stop 4
    assert(EvaluateFanDrift(4, 3000, baseline, 25).empty());
    assert(!EvaluateFanDrift(4, 2100, baseline, 25).empty());

    // W9.1 Per-app process rules
    const auto rules = ParseProcessRules({"blender.exe|performance", "invalid_no_pipe", "notepad.exe|whisper"});
    assert(rules.size() == 2);
    assert(EvaluateMatchedProcessRule(rules, {"explorer.exe", "blender.exe"}) == "performance");
    assert(EvaluateMatchedProcessRule(rules, {"explorer.exe"}).empty());

    // W11.1 Hotkey parser
    const auto hk = ParseHotkeySpec("Ctrl+Shift+F9");
    assert(hk.valid && hk.ctrl && hk.shift && !hk.alt && hk.vkCode == 0x78);
    assert(!ParseHotkeySpec("NoModifier").valid);

    // SwitchThermalProfile preserves user sensor/dual-fan/probe/safety choices and converts Fahrenheit
    const auto* p1 = ModelDatabase::FindById("p1-gen7-9-ultra");
    assert(p1 != nullptr);
    AppConfig profCfg = IniConfig::CreateDefault();
    ModelDatabase::ApplyModelPreset(profCfg, *p1, ThermalProfileKind::Balanced);
    profCfg.ignoreSensors = "bat,pci";
    profCfg.fan1SensorSource = "max";
    profCfg.allowUnverifiedWrites = true;
    profCfg.fahrenheit = true;
    ModelDatabase::SwitchThermalProfile(profCfg, *p1, ThermalProfileKind::Performance);
    assert(profCfg.thermalProfile == ThermalProfileKind::Performance);
    assert(profCfg.ignoreSensors == "bat,pci");
    assert(profCfg.fan1SensorSource == "max");
    assert(profCfg.allowUnverifiedWrites == true);
    assert(!profCfg.smartLevels1.empty() && profCfg.smartLevels1[0].tempC > 95); // converted to Fahrenheit

    // INI round-trip for v3.1 extensions
    AppConfig cfg = IniConfig::CreateDefault();
    cfg.allowUnverifiedWrites = true;
    cfg.startWithWindows = true;
    cfg.tempSmoothingAlpha = 0.50;
    cfg.rampUpDwellSec = 6;
    cfg.calibratedRpm1[4] = 3333;
    cfg.driftWarnPct = 20;
    cfg.appRules = {"blender.exe|performance"};
    cfg.trayIconMode = 2;
    cfg.hotkeyBios = "Ctrl+Alt+B";

    const std::string ini = IniConfig::Serialize(cfg, &ModelDatabase::DefaultModel());
    const AppConfig parsed = IniConfig::Parse(ini);
    assert(parsed.allowUnverifiedWrites == true);
    assert(parsed.startWithWindows == true);
    assert(parsed.rampUpDwellSec == 6);
    assert(parsed.calibratedRpm1[4] == 3333);
    assert(parsed.driftWarnPct == 20);
    assert(parsed.appRules.size() == 1 && parsed.appRules[0] == "blender.exe|performance");
    assert(parsed.trayIconMode == 2);
    assert(parsed.hotkeyBios == "Ctrl+Alt+B");

    // Performance-optimized 100-entry telemetry log ring buffer prevents unbounded drift
    TelemetryLogRingBuffer ring;
    for (int i = 1; i <= 250; ++i) {
        ring.Push("log-" + std::to_string(i));
    }
    assert(ring.Size() == kTelemetryLogHistoryLimit);
    std::vector<std::string> ringOut;
    ring.CopyChronological(ringOut);
    assert(ringOut.size() == 100);
    assert(ringOut.front() == "log-151");
    assert(ringOut.back() == "log-250");

    auto logTransport = std::make_shared<VirtualEcTransport>(*p1);
    SmartCurveEngine logEng(IniConfig::CreateDefault(), logTransport);
    for (int i = 1; i <= 140; ++i) {
        logEng.AdjustSensorOffset(0, (i % 2 == 0) ? 1 : -1);
    }
    const auto& logSnap = logEng.Snapshot();
    assert(logSnap.logs.size() == 100);
    assert(logSnap.logs.capacity() >= 100);
}

} // namespace

int main() {
    TestModelDatabaseCoverage();
    TestEcMemoryMapsAndDiscreteStops();
    TestIniRoundTripAndValidation();
    TestHysteresisAndDualFanControl();
    TestIndependentDualFanSlidersAndHistory();
    TestFileLoggerPersistenceAndRotation();
    TestEngineCycleSafetyAndLidSwitch();
    TestSensorHeatmapPeaksTrendsAndOffsets();
    TestAutoPowerSwitchingAndIniRoundTrip();
    TestEmergencyProtocolAndGlitchTrigger();
    TestFahrenheitConversionAndSingleFanStallGuard();
    TestNoTachometerTransportDoesNotRaiseFanStall();
    TestCriticalTempDecouplingAndUseTwr();
    TestTransientEcContentionGraceAndFrameBudget();
    TestManualCriticalEscalationCurveSanitizeAndAutoFix();
    TestProductionGuardsPassiveModeAndTransportMetadata();
    TestAuditBugFixesAndRegressions();
    TestAllowlistCpuGateAndWatchdogPolicy();
    TestFaultInjectionSuite();
    TestModelVerificationTruthAndWriteGating();
    TestEcDiagnosticsAndNonStandardLayout();
    TestUpdateCheckAndFixtureParsing();
    TestV31ThermalIntelligenceAndIniExtensions();
    std::cout << "All TPFanCtrl3 C++26 core unit tests passed.\n";
    return 0;
}
