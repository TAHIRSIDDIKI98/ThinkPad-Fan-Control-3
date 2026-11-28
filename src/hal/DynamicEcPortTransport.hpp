#pragma once

#include "IEcTransport.hpp"
#include "../core/EcMemoryMap.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace tpfan {

class DynamicEcPortTransport final : public IEcTransport {
public:
    explicit DynamicEcPortTransport(const ThinkPadModelProfile& profile);
    ~DynamicEcPortTransport() override;

    bool Initialize() override;
    void Shutdown() override;

    std::string Name() const override { return backendName_; }
    TransportTier Tier() const override { return TransportTier::DirectEc; }
    bool SupportsRawEcWrite() const override { return available_; }
    bool SupportsBluetoothControl() const override { return available_; }
    uint16_t ActualCtrlPort() const override { return available_ ? ecCtrlPort_ : 0; }
    uint16_t ActualDataPort() const override { return available_ ? ecDataPort_ : 0; }
    std::string LastErrorDetail() const override { return lastError_; }

    const EcMemoryMap& MemoryMap() const { return memMap_; }
    void SetDebugSink(std::function<void(const std::string&)> sink);
    void SetUseTwr(bool enabled) { useTwr_ = enabled; }
    bool UseTwr() const { return useTwr_; }

    bool ReadTelemetry(EcRawState& outState) override;
    bool WriteFanLevel(int fanIndex, int level) override;
    bool ToggleBluetooth(bool edr) override;

    // v3.1 shared safety & read-only diagnostics helpers (S2/S4/W2.2)
    bool RestoreBiosControl(int fanCount);
    bool DumpEcRange(uint8_t start, uint8_t count, std::array<uint8_t, 256>& out, bool& allZero);
    std::string PawnIoVersionString() const { return pawnioVersion_; }

private:
    enum class PortDriverKind { None, PawnIO, TVicPort };

    bool TryInitPawnIO();
    bool TryInitTVicPort();
    void EmitDebug(const std::string& msg) const;

    bool WaitForFlags(uint16_t port, uint8_t flags, bool onoff, int timeoutMs);
    bool PrepareEcTransactionUnlocked(bool allowFailover);
    bool ReadByteFromECUnlocked(int offset, uint8_t& outData);
    bool WriteByteToECUnlocked(int offset, uint8_t data);
    bool ReadTwrSensorsUnlocked(std::array<int, 12>& outSensors);
    uint8_t ReadPortByte(uint16_t port);
    bool WritePortByte(uint16_t port, uint8_t val);

    ThinkPadModelProfile profile_;
    EcMemoryMap memMap_;
    PortDriverKind driverKind_ = PortDriverKind::None;
    bool available_ = false;
    bool allowPortFailover_ = true;
    bool useTwr_ = false;
    std::string backendName_ = "Direct EC (Unavailable)";
    std::string lastError_;
    uint16_t ecCtrlPort_ = 0x1604;
    uint16_t ecDataPort_ = 0x1600;
    int lastFan1Rpm_ = 0;
    int lastFan2Rpm_ = 0;
    bool inRestoreBios_ = false;
    std::string pawnioVersion_ = "not installed";
    std::function<void(const std::string&)> debugSink_;

#ifdef _WIN32
    void* dllHandle_ = nullptr;
    // Serialises EC transactions with Windows' ACPI EC driver ("Global\Access_EC")
    // and legacy ThinkPad EC utilities ("Access_Thinkpad_EC").
    void* ecMutex_ = nullptr;
    void* legacyEcMutex_ = nullptr;

    // PawnIO runtime-bound C API (PawnIOLib.dll)
    void* pawnHandle_ = nullptr;
    using PawnOpenFn = int(__cdecl*)(void** handle);
    using PawnLoadFn = int(__cdecl*)(void* handle, const void* blob, size_t size);
    using PawnExecFn = int(__cdecl*)(
        void* handle, const char* name,
        const uint64_t* input, size_t inSize,
        uint64_t* output, size_t outSize,
        size_t* returnSize);
    using PawnCloseFn = int(__cdecl*)(void* handle);
    PawnOpenFn pawnOpen_ = nullptr;
    PawnLoadFn pawnLoad_ = nullptr;
    PawnExecFn pawnExec_ = nullptr;
    PawnCloseFn pawnClose_ = nullptr;
    std::string pawnReadProc_ = "ioctl_pio_read";
    std::string pawnWriteProc_ = "ioctl_pio_write";
    // LpcThinkpadEC/LpcACPIEC declare ioctl_pio_read(port) and ioctl_pio_write(port, value).
    // Older module builds take an extra width argument, so the verified arity is recorded here.
    size_t pawnReadInCount_ = 1;
    size_t pawnWriteInCount_ = 2;

    // TVicPort runtime-bound C API (TVicPort.dll)
    using ReadPortFn = unsigned char(__stdcall*)(unsigned short);
    using WritePortFn = void(__stdcall*)(unsigned short, unsigned char);
    using OpenDriverFn = int(__stdcall*)();
    using CloseDriverFn = void(__stdcall*)();
    ReadPortFn readPortFn_ = nullptr;
    WritePortFn writePortFn_ = nullptr;
    CloseDriverFn closeDriverFn_ = nullptr;
#endif
};

} // namespace tpfan
