#pragma once

#include "IEcTransport.hpp"

#include <string>

namespace tpfan {

class VirtualEcTransport final : public IEcTransport {
public:
    explicit VirtualEcTransport(const ThinkPadModelProfile& profile);

    bool Initialize() override;
    void Shutdown() override;

    std::string Name() const override { return "Virtual EC (Safe Dry-Run)"; }
    TransportTier Tier() const override { return TransportTier::VirtualDryRun; }
    bool SupportsRawEcWrite() const override { return true; }
    bool SupportsBluetoothControl() const override { return true; }
    std::string LastErrorDetail() const override { return "Offline curve dry-run harness active (real EC in BIOS 0x80)."; }

    bool ReadTelemetry(EcRawState& outState) override;
    bool WriteFanLevel(int fanIndex, int level) override;
    bool ToggleBluetooth(bool edr) override;
    bool RestoreBiosControl(int fanCount);

    void SetModelProfile(const ThinkPadModelProfile& profile);
    void SetWorkload(int cpuLoadPct, int gpuLoadPct, int ambientC);
    void InjectReadError(bool failNextRead);
    void InjectFanFault(bool stallFan1);
    bool FanFaultInjected() const { return fan1Stalled_; }
    int CpuLoadPct() const { return cpuLoadPct_; }
    int GpuLoadPct() const { return gpuLoadPct_; }
    int AmbientC() const { return ambientC_; }

private:
    static int LevelToRpm(int level, int maxRpm, int tempC);

    ThinkPadModelProfile profile_;
    int cpuLoadPct_ = 28;
    int gpuLoadPct_ = 12;
    int ambientC_ = 24;
    double cpuTempC_ = 54.0;
    double gpuTempC_ = 46.0;
    uint8_t fan1Ctrl_ = 0x80;
    uint8_t fan2Ctrl_ = 0x80;
    bool btEnabled_ = false;
    bool failNextRead_ = false;
    bool fan1Stalled_ = false;
};

} // namespace tpfan
