#include "DynamicEcPortTransport.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

namespace {

constexpr uint8_t kEcFlagObf = 0x01;
constexpr uint8_t kEcFlagIbf = 0x02;
constexpr uint8_t kEcCmdRead = 0x80;
constexpr uint8_t kEcCmdWrite = 0x81;

#ifdef _WIN32
// Holds the EC access mutants for the duration of one compound EC transaction so Windows'
// ACPIEC.sys and other monitoring tools cannot interleave between 0x31/0x2F/0x84/0x85.
// Never touches EC ports or calls ReleaseMutex when WaitForSingleObject times out or fails.
class EcMutexGuard {
public:
    EcMutexGuard(void* primary, void* legacy)
        : primary_(static_cast<HANDLE>(primary)),
          legacy_(static_cast<HANDLE>(legacy)) {
        if (primary_) {
            const DWORD res = WaitForSingleObject(primary_, 2000);
            if (res == WAIT_OBJECT_0 || res == WAIT_ABANDONED) {
                primaryHeld_ = true;
            } else {
                acquired_ = false;
                return;
            }
        }
        if (legacy_ && legacy_ != primary_) {
            const DWORD res = WaitForSingleObject(legacy_, 2000);
            if (res == WAIT_OBJECT_0 || res == WAIT_ABANDONED) {
                legacyHeld_ = true;
            } else {
                if (primaryHeld_) {
                    ReleaseMutex(primary_);
                    primaryHeld_ = false;
                }
                acquired_ = false;
                return;
            }
        }
        acquired_ = true;
    }

    ~EcMutexGuard() {
        if (legacyHeld_) ReleaseMutex(legacy_);
        if (primaryHeld_) ReleaseMutex(primary_);
    }

    bool Acquired() const noexcept { return acquired_; }

    EcMutexGuard(const EcMutexGuard&) = delete;
    EcMutexGuard& operator=(const EcMutexGuard&) = delete;

private:
    HANDLE primary_ = nullptr;
    HANDLE legacy_ = nullptr;
    bool primaryHeld_ = false;
    bool legacyHeld_ = false;
    bool acquired_ = false;
};

HANDLE CreateOrOpenEcMutex(const wchar_t* name) {
    HANDLE h = CreateMutexW(nullptr, FALSE, name);
    if (!h) {
        h = OpenMutexW(SYNCHRONIZE, FALSE, name);
    }
    return h;
}

std::string QueryModuleFileVersion(HMODULE mod) {
    wchar_t path[MAX_PATH]{};
    if (!mod || GetModuleFileNameW(mod, path, MAX_PATH) == 0) {
        return "installed";
    }
    DWORD dummy = 0;
    const DWORD sz = GetFileVersionInfoSizeW(path, &dummy);
    if (sz == 0) return "installed";
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(path, 0, sz, buf.data())) return "installed";
    VS_FIXEDFILEINFO* ffi = nullptr;
    UINT ffiLen = 0;
    if (VerQueryValueW(buf.data(), L"\\", reinterpret_cast<LPVOID*>(&ffi), &ffiLen) && ffi && ffiLen >= sizeof(VS_FIXEDFILEINFO)) {
        char ver[64];
        std::snprintf(
            ver, sizeof(ver), "%u.%u.%u",
            HIWORD(ffi->dwFileVersionMS),
            LOWORD(ffi->dwFileVersionMS),
            HIWORD(ffi->dwFileVersionLS));
        return ver;
    }
    return "installed";
}
#endif

} // namespace

DynamicEcPortTransport::DynamicEcPortTransport(const ThinkPadModelProfile& profile)
    : profile_(profile), memMap_(GetMemoryMapForProfile(profile)) {
    ecCtrlPort_ = memMap_.cmdPort;
    ecDataPort_ = memMap_.dataPort;
}

DynamicEcPortTransport::~DynamicEcPortTransport() {
    Shutdown();
}

void DynamicEcPortTransport::SetDebugSink(std::function<void(const std::string&)> sink) {
    debugSink_ = std::move(sink);
}

void DynamicEcPortTransport::EmitDebug(const std::string& msg) const {
    if (debugSink_) debugSink_(msg);
}

bool DynamicEcPortTransport::TryInitPawnIO() {
#ifdef _WIN32
    namespace fs = std::filesystem;

    auto tryLoadDll = []() -> HMODULE {
        HMODULE h = LoadLibraryExW(
            L"PawnIOLib.dll", nullptr,
            LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (h) return h;
        wchar_t progFiles[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"ProgramFiles", progFiles, MAX_PATH) > 0) {
            const fs::path candidate = fs::path(progFiles) / L"PawnIO" / L"PawnIOLib.dll";
            if (fs::exists(candidate)) {
                h = LoadLibraryExW(candidate.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (h) return h;
            }
        }
        return LoadLibraryW(L"PawnIOLib.dll");
    };

    HMODULE mod = tryLoadDll();
    if (!mod) {
        lastError_ = "PawnIOLib.dll not found in application directory or %ProgramFiles%\\PawnIO.";
        EmitDebug(lastError_);
        return false;
    }

    auto openFn = reinterpret_cast<PawnOpenFn>(GetProcAddress(mod, "pawnio_open"));
    auto loadFn = reinterpret_cast<PawnLoadFn>(GetProcAddress(mod, "pawnio_load"));
    auto execFn = reinterpret_cast<PawnExecFn>(GetProcAddress(mod, "pawnio_execute"));
    auto closeFn = reinterpret_cast<PawnCloseFn>(GetProcAddress(mod, "pawnio_close"));
    if (!openFn || !loadFn || !execFn || !closeFn) {
        EmitDebug("PawnIOLib.dll missing expected exports (pawnio_open/load/execute/close).");
        FreeLibrary(mod);
        return false;
    }

    // Service reachability probe only: every module candidate below opens its own executor.
    void* handle = nullptr;
    if (openFn(&handle) < 0 || !handle) {
        lastError_ = "pawnio_open failed (PawnIO kernel service not installed, stopped, or requires Administrator).";
        EmitDebug(lastError_);
        FreeLibrary(mod);
        return false;
    }
    closeFn(handle);
    handle = nullptr;

    // Locate compiled PawnIO LPC/EC module binary without external SDK headers
    wchar_t exePath[1024]{};
    const DWORD exeLen = GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
    const fs::path exeDir = (exeLen > 0 && exeLen < static_cast<DWORD>(std::size(exePath)))
        ? fs::path(exePath).parent_path()
        : fs::current_path();

    std::vector<fs::path> searchDirs = {exeDir, exeDir / L"modules"};
    wchar_t progFiles[1024]{};
    const DWORD pfLen = GetEnvironmentVariableW(L"ProgramFiles", progFiles, static_cast<DWORD>(std::size(progFiles)));
    if (pfLen > 0 && pfLen < static_cast<DWORD>(std::size(progFiles))) {
        searchDirs.push_back(fs::path(progFiles) / L"PawnIO");
        searchDirs.push_back(fs::path(progFiles) / L"PawnIO" / L"modules");
    }

    // A module only permits the ports it declares (LpcThinkpadEC: 0x1600..0x161F,
    // LpcACPIEC: 0x62/0x66), so the module and its port pair must be probed together and the
    // pair must return live, non-mirrored telemetry before it is trusted.
    struct ModuleCandidate {
        const wchar_t* file;
        uint16_t cmdPort;
        uint16_t dataPort;
    };
    const ModuleCandidate candidates[] = {
        {L"LpcThinkpadEC.bin", 0x1604, 0x1600},
        {L"LpcACPIEC.bin",     0x0066, 0x0062},
        {L"LpcIO.bin",         0x1604, 0x1600},
        {L"LpcIO.bin",         0x0066, 0x0062},
    };

    const char* readCandidates[] = {"ioctl_pio_read", "ioctl_read_port"};
    const char* writeCandidates[] = {"ioctl_pio_write", "ioctl_write_port"};

    // Create or open Global\Access_EC and legacy Access_Thinkpad_EC before probing so even the
    // probe is serialized atomically with Windows' ACPI EC driver.
    if (!ecMutex_) {
        ecMutex_ = CreateOrOpenEcMutex(L"Global\\Access_EC");
    }
    if (!legacyEcMutex_) {
        legacyEcMutex_ = CreateOrOpenEcMutex(L"Access_Thinkpad_EC");
    }

    bool moduleVerified = false;
    std::string loadedModuleName;
    for (const auto& candidate : candidates) {
        std::vector<uint8_t> blob;
        std::string candidateName;
        for (const auto& dir : searchDirs) {
            const fs::path modPath = dir / candidate.file;
            std::error_code ec;
            if (!fs::exists(modPath, ec)) continue;
            std::ifstream ifs(modPath, std::ios::binary | std::ios::ate);
            if (!ifs) continue;
            const auto sz = ifs.tellg();
            if (sz <= 0) continue;
            blob.resize(static_cast<size_t>(sz));
            ifs.seekg(0);
            if (!ifs.read(reinterpret_cast<char*>(blob.data()), sz)) continue;
            candidateName = modPath.filename().string();
            break;
        }
        if (blob.empty()) continue;

        // A rejected module must not poison the next candidate, so each gets its own executor.
        void* candidateHandle = nullptr;
        if (openFn(&candidateHandle) < 0 || !candidateHandle) {
            EmitDebug("pawnio_open failed while probing " + candidateName + ".");
            continue;
        }
        if (loadFn(candidateHandle, blob.data(), blob.size()) < 0) {
            EmitDebug("PawnIO module " + candidateName + " was rejected by the driver.");
            closeFn(candidateHandle);
            continue;
        }

        ecCtrlPort_ = candidate.cmdPort;
        ecDataPort_ = candidate.dataPort;

        bool ioctlVerified = false;
        for (size_t i = 0; i < 2 && !ioctlVerified; ++i) {
            // Current modules declare ioctl_pio_read(port); older builds take (port, width).
            for (size_t inCount = 1; inCount <= 2 && !ioctlVerified; ++inCount) {
                uint64_t inArgs[2] = {static_cast<uint64_t>(ecCtrlPort_), 1ULL};
                uint64_t outVal[1] = {0xFF};
                size_t retSize = 0;
                if (execFn(candidateHandle, readCandidates[i], inArgs, inCount, outVal, 1, &retSize) >= 0) {
                    pawnReadProc_ = readCandidates[i];
                    pawnWriteProc_ = writeCandidates[i];
                    pawnReadInCount_ = inCount;
                    pawnWriteInCount_ = inCount + 1;
                    ioctlVerified = true;
                }
            }
        }
        if (!ioctlVerified) {
            EmitDebug("PawnIO module " + candidateName + " exposes no PIO read ioctl.");
            closeFn(candidateHandle);
            continue;
        }

        // Wire the runtime pointers so the live probe below can use ReadByteFromECUnlocked.
        dllHandle_ = mod;
        pawnHandle_ = candidateHandle;
        pawnOpen_ = openFn;
        pawnLoad_ = loadFn;
        pawnExec_ = execFn;
        pawnClose_ = closeFn;
        driverKind_ = PortDriverKind::PawnIO;
        allowPortFailover_ = false;
        available_ = true;

        uint8_t probeCtrl = 0, probeTemp = 0, probeTacho = 0;
        bool readable = false;
        {
            EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
            if (ecGuard.Acquired()) {
                readable = ReadByteFromECUnlocked(memMap_.fanCtrlReg, probeCtrl) &&
                           ReadByteFromECUnlocked(memMap_.tempBank0Start, probeTemp) &&
                           ReadByteFromECUnlocked(memMap_.fanSpeedLowReg, probeTacho);
            } else {
                EmitDebug("EC mutex acquisition timed out during live probe of " + candidateName + ".");
            }
        }

        // A live EC answers different registers with different bytes; a dead or mirrored
        // window repeats one byte for every offset.
        if (readable && !(probeCtrl == probeTemp && probeTemp == probeTacho)) {
            moduleVerified = true;
            loadedModuleName = candidateName;
            char okBuf[192];
            std::snprintf(okBuf, sizeof(okBuf),
                          "EC port pair 0x%04X/0x%04X live via %s (fanCtrl=0x%02X, temp=0x%02X, tacho=0x%02X).",
                          ecCtrlPort_, ecDataPort_, loadedModuleName.c_str(), probeCtrl, probeTemp, probeTacho);
            EmitDebug(okBuf);
            break;
        }

        char failBuf[192];
        std::snprintf(failBuf, sizeof(failBuf),
                      "EC port pair 0x%04X/0x%04X gave no live telemetry (fanCtrl=0x%02X, temp=0x%02X, tacho=0x%02X).",
                      ecCtrlPort_, ecDataPort_, probeCtrl, probeTemp, probeTacho);
        EmitDebug(failBuf);

        // Diagnostic check for Hypothesis H-2 (row-transfer window 0x1610..0x161F) without weakening
        // the per-register validation guard required for 0x2F control and 0x84/0x85 tachometer reads.
        if (ecCtrlPort_ == 0x1604) {
            std::array<int, 12> twrProbe{};
            EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
            if (ecGuard.Acquired() && ReadTwrSensorsUnlocked(twrProbe)) {
                char twrBuf[160];
                std::snprintf(twrBuf, sizeof(twrBuf),
                              "Diagnostic TWR probe via %s returned (%d, %d, %d C) while direct 0x80 probe failed.",
                              candidateName.c_str(), twrProbe[0], twrProbe[1], twrProbe[2]);
                EmitDebug(twrBuf);
            }
        }

        available_ = false;
        allowPortFailover_ = true;
        driverKind_ = PortDriverKind::None;
        pawnHandle_ = nullptr;
        pawnOpen_ = nullptr;
        pawnLoad_ = nullptr;
        pawnExec_ = nullptr;
        pawnClose_ = nullptr;
        dllHandle_ = nullptr;
        closeFn(candidateHandle);
    }

    if (!moduleVerified) {
        ecCtrlPort_ = memMap_.cmdPort;
        ecDataPort_ = memMap_.dataPort;
        allowPortFailover_ = true;
        lastError_ = "PawnIO opened, but no EC module/port pair returned live non-mirrored telemetry.";
        EmitDebug(lastError_);
        if (legacyEcMutex_) {
            CloseHandle(static_cast<HANDLE>(legacyEcMutex_));
            legacyEcMutex_ = nullptr;
        }
        if (ecMutex_) {
            CloseHandle(static_cast<HANDLE>(ecMutex_));
            ecMutex_ = nullptr;
        }
        FreeLibrary(mod);
        return false;
    }

    char backend[192];
    std::snprintf(backend, sizeof(backend), "Direct EC (PawnIO · %s @ 0x%04X/0x%04X)",
                  loadedModuleName.c_str(), ecCtrlPort_, ecDataPort_);
    backendName_ = backend;
    pawnioVersion_ = QueryModuleFileVersion(mod);
    lastError_ = "Live PawnIO EC verified (" + loadedModuleName + ", PawnIO " + pawnioVersion_ + ").";
    char initDbg[192];
    std::snprintf(initDbg, sizeof(initDbg),
                  "Initialized PawnIO runtime bind using module %s on port pair 0x%04X/0x%04X",
                  loadedModuleName.c_str(), ecCtrlPort_, ecDataPort_);
    EmitDebug(initDbg);
    return true;
#else
    return false;
#endif
}

bool DynamicEcPortTransport::TryInitTVicPort() {
#ifdef _WIN32
    HMODULE mod = LoadLibraryW(L"TVicPort.dll");
    if (!mod) {
        EmitDebug("TVicPort.dll not present.");
        return false;
    }

    auto openFn = reinterpret_cast<OpenDriverFn>(GetProcAddress(mod, "OpenTVicPort"));
    auto readFn = reinterpret_cast<ReadPortFn>(GetProcAddress(mod, "ReadPort"));
    auto writeFn = reinterpret_cast<WritePortFn>(GetProcAddress(mod, "WritePort"));
    auto closeFn = reinterpret_cast<CloseDriverFn>(GetProcAddress(mod, "CloseTVicPort"));
    if (openFn && readFn && writeFn && openFn()) {
        if (!ecMutex_) {
            ecMutex_ = CreateOrOpenEcMutex(L"Global\\Access_EC");
        }
        if (!legacyEcMutex_) {
            legacyEcMutex_ = CreateOrOpenEcMutex(L"Access_Thinkpad_EC");
        }
        dllHandle_ = mod;
        readPortFn_ = readFn;
        writePortFn_ = writeFn;
        closeDriverFn_ = closeFn;
        driverKind_ = PortDriverKind::TVicPort;
        allowPortFailover_ = true;
        available_ = true;
        backendName_ = "Direct EC (TVicPort Runtime Bind)";
        EmitDebug("Initialized TVicPort runtime bind (" + memMap_.mapLabel + ").");
        return true;
    }

    EmitDebug("TVicPort.dll failed OpenTVicPort (likely blocked by HVCI/Core Isolation).");
    FreeLibrary(mod);
    return false;
#else
    return false;
#endif
}

bool DynamicEcPortTransport::Initialize() {
#ifdef _WIN32
    if (available_) return true;
    ecCtrlPort_ = memMap_.cmdPort;
    ecDataPort_ = memMap_.dataPort;
    if (memMap_.portType == EcPortType::WmiAcpiOnly) {
        available_ = false;
        driverKind_ = PortDriverKind::None;
        backendName_ = "Direct EC Disabled (WMI/ACPI ARM64)";
        return false;
    }

    // Required fallback order: PawnIO first -> TVicPort second -> (caller falls back to WMI/ACPI)
    if (TryInitPawnIO()) return true;
    if (TryInitTVicPort()) return true;

    available_ = false;
    driverKind_ = PortDriverKind::None;
    backendName_ = "Direct EC Not Loaded (HVCI/No Driver)";
    if (lastError_.empty()) {
        lastError_ = "Direct EC driver (PawnIO / TVicPort) not loaded or elevation required.";
    }
    return false;
#else
    available_ = false;
    driverKind_ = PortDriverKind::None;
    lastError_ = "Direct EC port I/O requires Windows.";
    return false;
#endif
}

void DynamicEcPortTransport::Shutdown() {
#ifdef _WIN32
    if (available_) {
        RestoreBiosControl(profile_.fanCount);
    }
    if (driverKind_ == PortDriverKind::PawnIO && pawnClose_ && pawnHandle_) {
        pawnClose_(pawnHandle_);
        pawnHandle_ = nullptr;
    }
    if (driverKind_ == PortDriverKind::TVicPort && closeDriverFn_) {
        closeDriverFn_();
        closeDriverFn_ = nullptr;
    }
    if (legacyEcMutex_) {
        CloseHandle(static_cast<HANDLE>(legacyEcMutex_));
        legacyEcMutex_ = nullptr;
    }
    if (ecMutex_) {
        CloseHandle(static_cast<HANDLE>(ecMutex_));
        ecMutex_ = nullptr;
    }
    if (dllHandle_) {
        FreeLibrary(static_cast<HMODULE>(dllHandle_));
        dllHandle_ = nullptr;
    }
    pawnOpen_ = nullptr;
    pawnLoad_ = nullptr;
    pawnExec_ = nullptr;
    pawnClose_ = nullptr;
    readPortFn_ = nullptr;
    writePortFn_ = nullptr;
#endif
    driverKind_ = PortDriverKind::None;
    available_ = false;
}

uint8_t DynamicEcPortTransport::ReadPortByte(uint16_t port) {
#ifdef _WIN32
    if (driverKind_ == PortDriverKind::PawnIO && pawnExec_ && pawnHandle_) {
        uint64_t inArgs[2] = {static_cast<uint64_t>(port), 1ULL};
        uint64_t outVal[1] = {0xFF};
        size_t retSize = 0;
        if (pawnExec_(pawnHandle_, pawnReadProc_.c_str(), inArgs, pawnReadInCount_, outVal, 1, &retSize) >= 0) {
            return static_cast<uint8_t>(outVal[0] & 0xFF);
        }
        return 0xFF;
    }
    if (driverKind_ == PortDriverKind::TVicPort && readPortFn_) {
        return readPortFn_(port);
    }
#else
    (void)port;
#endif
    return 0xFF;
}

bool DynamicEcPortTransport::WritePortByte(uint16_t port, uint8_t val) {
#ifdef _WIN32
    if (driverKind_ == PortDriverKind::PawnIO && pawnExec_ && pawnHandle_) {
        size_t retSize = 0;
        int rc = -1;
        if (pawnWriteInCount_ == 2) {
            // Current modules declare ioctl_pio_write(port, value)
            uint64_t inArgs[2] = {static_cast<uint64_t>(port), static_cast<uint64_t>(val)};
            rc = pawnExec_(pawnHandle_, pawnWriteProc_.c_str(), inArgs, 2, nullptr, 0, &retSize);
        } else {
            // Legacy modules declare ioctl_pio_write(port, width, value)
            uint64_t inArgs[3] = {static_cast<uint64_t>(port), 1ULL, static_cast<uint64_t>(val)};
            rc = pawnExec_(pawnHandle_, pawnWriteProc_.c_str(), inArgs, pawnWriteInCount_, nullptr, 0, &retSize);
        }
        if (rc < 0) {
            char errBuf[128];
            std::snprintf(errBuf, sizeof(errBuf),
                          "PawnIO %s(0x%04X, 0x%02X) failed (rc=%d).",
                          pawnWriteProc_.c_str(), port, val, rc);
            EmitDebug(errBuf);
            return false;
        }
        return true;
    }
    if (driverKind_ == PortDriverKind::TVicPort && writePortFn_) {
        writePortFn_(port, val);
        return true;
    }
#else
    (void)port;
    (void)val;
#endif
    return false;
}

bool DynamicEcPortTransport::WaitForFlags(uint16_t port, uint8_t flags, bool onoff, int timeoutMs) {
#ifdef _WIN32
    if (timeoutMs <= 0) return false;
    // Fast micro-spin before yielding the thread so microsecond EC handshakes do not stall
    // for a full Windows scheduler tick.
    for (int spin = 0; spin < 64; ++spin) {
        const uint8_t data = ReadPortByte(port);
        if (!(onoff && data == 0xFF)) {
            const bool flagState = (data & flags) != 0;
            if (flagState == onoff) return true;
        }
        YieldProcessor();
    }

    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeoutMs);
    for (;;) {
        const uint8_t data = ReadPortByte(port);
        if (!(onoff && data == 0xFF)) {
            const bool flagState = (data & flags) != 0;
            if (flagState == onoff) return true;
        }
        if (GetTickCount64() >= deadline) break;
        Sleep(1);
    }
#else
    (void)port;
    (void)flags;
    (void)onoff;
    (void)timeoutMs;
#endif
    return false;
}

bool DynamicEcPortTransport::PrepareEcTransactionUnlocked(bool allowFailover) {
    if (!available_) return false;

    if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf, false, 1000)) {
        if (allowFailover && allowPortFailover_) {
            if (ecCtrlPort_ == memMap_.cmdPort && memMap_.fallbackCmdPort != 0) {
                ecCtrlPort_ = memMap_.fallbackCmdPort;
                ecDataPort_ = memMap_.fallbackDataPort;
            } else {
                ecCtrlPort_ = memMap_.cmdPort;
                ecDataPort_ = memMap_.dataPort;
            }
            char buf[96];
            std::snprintf(buf, sizeof(buf),
                          "EC IBF wait timeout; switching port pair to 0x%04X/0x%04X.",
                          ecCtrlPort_, ecDataPort_);
            EmitDebug(buf);
        } else {
            EmitDebug("EC WaitForFlags(IBF==0) timeout before transaction.");
        }
        return false;
    }

    // An unread OBF byte left by ACPIEC or an earlier SCI will keep OBF high until ecDataPort_
    // is read; drain up to 8 stale bytes before issuing a fresh EC command.
    for (int drain = 0; drain < 8; ++drain) {
        const uint8_t status = ReadPortByte(ecCtrlPort_);
        if (status == 0xFF) {
            EmitDebug("EC control port returned 0xFF (unmapped/bus offline).");
            return false;
        }
        if ((status & kEcFlagObf) == 0) break;
        (void)ReadPortByte(ecDataPort_);
#ifdef _WIN32
        YieldProcessor();
#endif
    }

    if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf | kEcFlagObf, false, 250)) {
        if (allowFailover && allowPortFailover_) {
            if (ecCtrlPort_ == memMap_.cmdPort && memMap_.fallbackCmdPort != 0) {
                ecCtrlPort_ = memMap_.fallbackCmdPort;
                ecDataPort_ = memMap_.fallbackDataPort;
            } else {
                ecCtrlPort_ = memMap_.cmdPort;
                ecDataPort_ = memMap_.dataPort;
            }
            char buf[96];
            std::snprintf(buf, sizeof(buf),
                          "EC OBF drain timeout; switching port pair to 0x%04X/0x%04X.",
                          ecCtrlPort_, ecDataPort_);
            EmitDebug(buf);
        } else {
            EmitDebug("EC WaitForFlags(IBF|OBF==0) timeout after stale OBF drain.");
        }
        return false;
    }
    return true;
}

bool DynamicEcPortTransport::ReadByteFromECUnlocked(int offset, uint8_t& outData) {
    if (!available_ || offset < 0 || offset > 255) return false;

    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt > 0) {
#ifdef _WIN32
            Sleep(5);
#endif
        }
        if (!PrepareEcTransactionUnlocked(attempt == 0)) continue;

        if (!WritePortByte(ecCtrlPort_, kEcCmdRead)) continue;
        if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf, false, 1000)) {
            lastError_ = "EC IBF wait timeout after read command (0x80).";
            EmitDebug(lastError_);
            continue;
        }

        if (!WritePortByte(ecDataPort_, static_cast<uint8_t>(offset))) continue;
        if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf, false, 1000)) {
            lastError_ = "EC IBF wait timeout after read offset write.";
            EmitDebug(lastError_);
            continue;
        }

        // Require OBF assertion before reading ecDataPort_; returning stale data on timeout masks errors.
        if (!WaitForFlags(ecCtrlPort_, kEcFlagObf, true, 250)) {
            lastError_ = "EC OBF wait timeout waiting for register value.";
            EmitDebug(lastError_);
            continue;
        }

        outData = ReadPortByte(ecDataPort_);
        return true;
    }

    return false;
}

bool DynamicEcPortTransport::WriteByteToECUnlocked(int offset, uint8_t data) {
    if (!available_ || offset < 0 || offset > 255) return false;

    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt > 0) {
#ifdef _WIN32
            Sleep(5);
#endif
        }
        if (!PrepareEcTransactionUnlocked(false)) continue;

        if (!WritePortByte(ecCtrlPort_, kEcCmdWrite)) continue;
        if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf, false, 1000)) {
            lastError_ = "EC IBF wait timeout after write command (0x81).";
            EmitDebug(lastError_);
            continue;
        }

        if (!WritePortByte(ecDataPort_, static_cast<uint8_t>(offset))) continue;
        if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf, false, 1000)) {
            lastError_ = "EC IBF wait timeout after write offset.";
            EmitDebug(lastError_);
            continue;
        }

        if (!WritePortByte(ecDataPort_, data)) continue;
        if (!WaitForFlags(ecCtrlPort_, kEcFlagIbf, false, 1000)) {
            lastError_ = "EC IBF wait timeout after write data.";
            EmitDebug(lastError_);
            continue;
        }

        return true;
    }

    return false;
}

bool DynamicEcPortTransport::ReadTwrSensorsUnlocked(std::array<int, 12>& outSensors) {
#ifdef _WIN32
    if (!available_ || ecCtrlPort_ != 0x1604) return false;

    for (int attempt = 0; attempt < 2; ++attempt) {
        bool ctrlZero = false;
        for (int t = 0; t < 1000; t += 10) {
            const uint8_t status = ReadPortByte(0x1604);
            if (status == 0x00) {
                ctrlZero = true;
                break;
            }
            if (status & 0x50) {
                (void)ReadPortByte(0x161F);
            }
            Sleep(10);
        }
        if (!ctrlZero) continue;

        if (!WritePortByte(0x1610, 0x20)) return false;
        const uint8_t ack = ReadPortByte(0x1604);
        if ((ack & 0x20) == 0) continue;

        for (uint16_t i = 1; i <= 15; ++i) {
            if (!WritePortByte(static_cast<uint16_t>(0x1610 + i), 0x00)) return false;
        }

        uint8_t ready = 0;
        for (int t = 0; t < 250; ++t) {
            ready = ReadPortByte(0x1604);
            if (ready == 0x50) break;
            Sleep(1);
        }
        if (ready != 0x50) continue;

        std::array<uint8_t, 16> rawRow{};
        for (uint16_t i = 0; i < 16; ++i) {
            rawRow[i] = ReadPortByte(static_cast<uint16_t>(0x1610 + i));
        }

        // Exact TPFanCtrl2 UseTWR mapping across the 16-byte ThinkPad EC window (skips [5] and [7])
        outSensors[0] = static_cast<int>(rawRow[0]);   // 0x78
        outSensors[1] = static_cast<int>(rawRow[1]);   // 0x79
        outSensors[2] = static_cast<int>(rawRow[2]);   // 0x7A
        outSensors[3] = static_cast<int>(rawRow[3]);   // 0x7B
        outSensors[4] = static_cast<int>(rawRow[4]);   // 0x7C
        outSensors[5] = static_cast<int>(rawRow[6]);   // 0x7D
        outSensors[6] = static_cast<int>(rawRow[8]);   // 0x7E
        outSensors[7] = static_cast<int>(rawRow[9]);   // 0x7F
        outSensors[8] = static_cast<int>(rawRow[10]);  // 0xC0
        outSensors[9] = static_cast<int>(rawRow[11]);  // 0xC1
        outSensors[10] = static_cast<int>(rawRow[12]); // 0xC2
        outSensors[11] = static_cast<int>(rawRow[13]); // 0xC3
        return true;
    }
#else
    (void)outSensors;
#endif
    return false;
}

bool DynamicEcPortTransport::ReadTelemetry(EcRawState& outState) {
    if (!available_) {
        outState.valid = false;
        return false;
    }

#ifdef _WIN32
    EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
    if (!ecGuard.Acquired()) {
        EmitDebug("EC mutex acquisition timed out in ReadTelemetry.");
        outState.valid = false;
        return false;
    }
#endif

    if (memMap_.layout == EcLayout::NonStandard) {
        uint8_t nsCtrl = 0;
        uint8_t nsSpeed = 0;
        if (!ReadByteFromECUnlocked(memMap_.nsCtrlStatusReg, nsCtrl) ||
            !ReadByteFromECUnlocked(memMap_.nsSpeedReg, nsSpeed)) {
            return false;
        }
        outState.fan1Ctrl = 0x80;
        outState.fan2Ctrl = 0x80;
        outState.fan1Rpm = 0;
        outState.fan2Rpm = 0;
        outState.rpmValid = false;

        for (int i = 0; i < memMap_.tempBank0Count && i < 8; ++i) {
            uint8_t tempByte = 0;
            if (!ReadByteFromECUnlocked(memMap_.tempBank0Start + i, tempByte)) return false;
            outState.rawSensors[static_cast<size_t>(i)] = static_cast<int>(tempByte);
        }
        for (int i = 0; i < memMap_.tempBank1Count && (8 + i) < 12; ++i) {
            uint8_t tempByte = 0;
            if (!ReadByteFromECUnlocked(memMap_.tempBank1Start + i, tempByte)) return false;
            outState.rawSensors[static_cast<size_t>(8 + i)] = static_cast<int>(tempByte);
        }

        char nsBuf[128];
        std::snprintf(
            nsBuf, sizeof(nsBuf),
            "NS layout read-only (0x%02X=0x%02X, 0x%02X=%u)",
            memMap_.nsCtrlStatusReg, nsCtrl, memMap_.nsSpeedReg, nsSpeed);
        lastError_ = nsBuf;
        outState.valid = true;
        return true;
    }

    uint8_t fanCtrl = 0x80;
    if (!ReadByteFromECUnlocked(memMap_.fanCtrlReg, fanCtrl)) return false;
    outState.fan1Ctrl = fanCtrl;
    outState.fan2Ctrl = fanCtrl;

    if (memMap_.supportsDualFanSwitch) {
        if (!WriteByteToECUnlocked(memMap_.fanSwitchReg, 0x01)) return false;
        uint8_t lo2 = 0, hi2 = 0, ctrl2 = outState.fan2Ctrl;
        const bool okFan2 = ReadByteFromECUnlocked(memMap_.fanSpeedLowReg, lo2) &&
                            ReadByteFromECUnlocked(memMap_.fanSpeedHighReg, hi2) &&
                            ReadByteFromECUnlocked(memMap_.fanCtrlReg, ctrl2);
        const bool restoredBank0 = WriteByteToECUnlocked(memMap_.fanSwitchReg, 0x00);
        if (!okFan2 || !restoredBank0) return false;
        lastFan2Rpm_ = DecodeTachometerRpm(lo2, hi2, lastFan2Rpm_, memMap_.rpmGlitchThreshold);
        outState.fan2Rpm = lastFan2Rpm_;
        outState.fan2Ctrl = ctrl2;
    }

    uint8_t lo1 = 0, hi1 = 0;
    if (!ReadByteFromECUnlocked(memMap_.fanSpeedLowReg, lo1)) return false;
    if (!ReadByteFromECUnlocked(memMap_.fanSpeedHighReg, hi1)) return false;
    lastFan1Rpm_ = DecodeTachometerRpm(lo1, hi1, lastFan1Rpm_, memMap_.rpmGlitchThreshold);
    outState.fan1Rpm = lastFan1Rpm_;

    bool usedTwr = false;
    if (useTwr_ && ecCtrlPort_ == 0x1604) {
        usedTwr = ReadTwrSensorsUnlocked(outState.rawSensors);
        if (!usedTwr) {
            EmitDebug("UseTWR row-transfer did not settle; falling back to per-register EC reads.");
        }
    }

    if (!usedTwr) {
        for (int i = 0; i < memMap_.tempBank0Count && i < 8; ++i) {
            uint8_t tempByte = 0;
            if (!ReadByteFromECUnlocked(memMap_.tempBank0Start + i, tempByte)) return false;
            outState.rawSensors[static_cast<size_t>(i)] = static_cast<int>(tempByte);
        }
        for (int i = 0; i < memMap_.tempBank1Count && (8 + i) < 12; ++i) {
            uint8_t tempByte = 0;
            if (!ReadByteFromECUnlocked(memMap_.tempBank1Start + i, tempByte)) return false;
            outState.rawSensors[static_cast<size_t>(8 + i)] = static_cast<int>(tempByte);
        }
    }

    if (debugSink_) {
        char trace[160];
        std::snprintf(
            trace, sizeof(trace),
            "EC telemetry (%s): 0x2F=0x%02X/%02X rpm=%d/%d cpu=%dC",
            usedTwr ? "TWR" : "REG",
            outState.fan1Ctrl, outState.fan2Ctrl,
            outState.fan1Rpm, outState.fan2Rpm,
            outState.rawSensors[0]);
        EmitDebug(trace);
    }

    outState.valid = true;
    lastError_ = usedTwr ? "Direct EC live (UseTWR row transfer)" : "Direct EC live (per-register PIO)";
    return true;
}

bool DynamicEcPortTransport::WriteFanLevel(int fanIndex, int level) {
    if (!IsWritableFanLevel(level)) {
        lastError_ = "Rejected fan level outside allowlist: " + std::to_string(level);
        return false;
    }
    if (memMap_.layout == EcLayout::NonStandard) {
        lastError_ = "NS layout is read-only in this build";
        return false;
    }
    if (!available_) return false;
    const uint8_t target = static_cast<uint8_t>(level);

#ifdef _WIN32
    for (int i = 0; i < 5; ++i) {
        if (profile_.fanCount >= 2 && memMap_.supportsDualFanSwitch) {
            const uint8_t targetBank = (fanIndex == 1) ? 0x01 : 0x00;
            bool writeOk = false;
            {
                EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
                if (!ecGuard.Acquired()) {
                    Sleep(50);
                    continue;
                }
                writeOk = WriteByteToECUnlocked(memMap_.fanSwitchReg, targetBank) &&
                          WriteByteToECUnlocked(memMap_.fanCtrlReg, target);
            }
            if (!writeOk) {
                Sleep(100);
                continue;
            }
            Sleep(100);
            {
                EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
                uint8_t verify = 0;
                if (ecGuard.Acquired() &&
                    WriteByteToECUnlocked(memMap_.fanSwitchReg, targetBank) &&
                    ReadByteFromECUnlocked(memMap_.fanCtrlReg, verify) &&
                    verify == target) {
                    return true;
                }
            }
        } else {
            bool writeOk = false;
            {
                EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
                if (!ecGuard.Acquired()) {
                    Sleep(50);
                    continue;
                }
                writeOk = WriteByteToECUnlocked(memMap_.fanCtrlReg, target);
            }
            if (!writeOk) {
                Sleep(100);
                continue;
            }
            Sleep(100);
            {
                EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
                uint8_t verify = 0;
                if (ecGuard.Acquired() &&
                    ReadByteFromECUnlocked(memMap_.fanCtrlReg, verify) &&
                    verify == target) {
                    return true;
                }
            }
        }
        Sleep(250);
    }
    lastError_ = "EC fan write verification failed after 5 attempts.";
    if (target != 0x80 && !inRestoreBios_) {
        EmitDebug("EMERGENCY: " + lastError_ + " Escalating to RestoreBiosControl(0x80).");
        RestoreBiosControl(profile_.fanCount);
    }
#else
    (void)fanIndex;
    (void)target;
#endif
    return false;
}

bool DynamicEcPortTransport::RestoreBiosControl(int fanCount) {
    if (!available_) return false;
    if (memMap_.layout == EcLayout::NonStandard) return false;
    inRestoreBios_ = true;
    const int count = (fanCount >= 2 && memMap_.supportsDualFanSwitch) ? 2 : 1;
    bool allOk = true;

    for (int fan = 0; fan < count; ++fan) {
        bool fanOk = false;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (WriteFanLevel(fan, 0x80)) {
                fanOk = true;
                break;
            }
#ifdef _WIN32
            Sleep(150);
#endif
        }
        EmitDebug("RestoreBiosControl: fan " + std::to_string(fan) + " -> 0x80 " + (fanOk ? "OK" : "FAILED"));
        if (!fanOk) {
            allOk = false;
        }
    }

    inRestoreBios_ = false;
    return allOk;
}

bool DynamicEcPortTransport::DumpEcRange(
    uint8_t start,
    uint8_t count,
    std::array<uint8_t, 256>& out,
    bool& allZero) {
    out.fill(0);
    allZero = true;
    if (!available_) return false;

    const int total = (count == 0) ? 256 : std::min<int>(static_cast<int>(count), 256 - static_cast<int>(start));
    int consecutiveFailures = 0;
    int successfulReads = 0;

    for (int i = 0; i < total; ++i) {
        const int reg = static_cast<int>(start) + i;
        if (reg > 255) break;

        uint8_t val = 0;
        bool ok = false;
        {
#ifdef _WIN32
            EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
            if (ecGuard.Acquired() && PrepareEcTransactionUnlocked(false)) {
                ok = ReadByteFromECUnlocked(reg, val);
            }
#else
            (void)reg;
            (void)val;
#endif
        }

        if (ok) {
            out[static_cast<size_t>(reg)] = val;
            if (val != 0x00) {
                allZero = false;
            }
            consecutiveFailures = 0;
            ++successfulReads;
        } else {
            ++consecutiveFailures;
            if (consecutiveFailures >= 8) {
                lastError_ = "DumpEcRange aborted after 8 consecutive read failures.";
                EmitDebug(lastError_);
                return false;
            }
        }
    }

    return successfulReads > 0;
}

bool DynamicEcPortTransport::ToggleBluetooth(bool edr) {
    if (!available_) return false;
#ifdef _WIN32
    EcMutexGuard ecGuard(ecMutex_, legacyEcMutex_);
    if (!ecGuard.Acquired()) return false;
#endif
    const int offset = edr ? memMap_.btEdrOffset : memMap_.btLegacyOffset;
    const uint8_t mask = edr ? 16 : 32;
    const uint8_t anyway = edr ? 32 : 16;
    uint8_t cur = 0;
    if (!ReadByteFromECUnlocked(offset, cur)) return false;
    const uint8_t next = (cur & mask) ? ((cur - mask) | anyway) : ((cur + mask) | anyway);
    if (!WriteByteToECUnlocked(offset, next)) return false;
    uint8_t verify = 0;
    if (!ReadByteFromECUnlocked(offset, verify)) return false;
    if ((verify & mask) != (next & mask)) {
        lastError_ = "Bluetooth register readback verification failed.";
        EmitDebug(lastError_);
        return false;
    }
    return (verify & mask) != 0;
}

} // namespace tpfan
