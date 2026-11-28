#include "WinAcpiWmiTransport.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ranges>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <comdef.h>
#include <wbemidl.h>
#include <powrprof.h>
#pragma comment(lib, "wbemuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "powrprof.lib")
#endif

namespace tpfan {

namespace {

#ifdef _WIN32
std::string ToLower(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string ReadRegistryString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return {};
    }
    wchar_t buf[512]{};
    DWORD bytes = sizeof(buf);
    DWORD type = 0;
    std::string result;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &bytes) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) {
        int len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
        if (len > 1) {
            result.resize(static_cast<size_t>(len - 1));
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, result.data(), len, nullptr, nullptr);
        }
    }
    RegCloseKey(hKey);
    return result;
}

struct BthFindRadioParams {
    DWORD dwSize;
};

using BthFindFirstRadioFn = HANDLE(WINAPI*)(const BthFindRadioParams*, HANDLE*);
using BthFindRadioCloseFn = BOOL(WINAPI*)(HANDLE);
using BthEnableDiscoveryFn = BOOL(WINAPI*)(HANDLE, BOOL);
using BthEnableIncomingFn = BOOL(WINAPI*)(HANDLE, BOOL);
using BthIsConnectableFn = BOOL(WINAPI*)(HANDLE);

bool ProbeFirstBluetoothRadio(bool toggleState, bool& outNewState) {
    outNewState = false;
    HMODULE bthMod = LoadLibraryExW(L"Bthprops.cpl", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!bthMod) {
        return false;
    }

    auto findFirst = reinterpret_cast<BthFindFirstRadioFn>(GetProcAddress(bthMod, "BluetoothFindFirstRadio"));
    auto findClose = reinterpret_cast<BthFindRadioCloseFn>(GetProcAddress(bthMod, "BluetoothFindRadioClose"));
    auto enableDisc = reinterpret_cast<BthEnableDiscoveryFn>(GetProcAddress(bthMod, "BluetoothEnableDiscovery"));
    auto enableIn = reinterpret_cast<BthEnableIncomingFn>(GetProcAddress(bthMod, "BluetoothEnableIncomingConnections"));
    auto isConn = reinterpret_cast<BthIsConnectableFn>(GetProcAddress(bthMod, "BluetoothIsConnectable"));

    bool found = false;
    if (findFirst && findClose) {
        BthFindRadioParams params{sizeof(BthFindRadioParams)};
        HANDLE hRadio = nullptr;
        HANDLE hFind = findFirst(&params, &hRadio);
        if (hFind && hRadio) {
            found = true;
            const bool cur = isConn ? (isConn(hRadio) != FALSE) : true;
            if (toggleState && enableDisc && enableIn) {
                const BOOL next = cur ? FALSE : TRUE;
                enableDisc(hRadio, next);
                enableIn(hRadio, next);
                outNewState = isConn ? (isConn(hRadio) != FALSE) : (next != FALSE);
            } else {
                outNewState = cur;
            }
            CloseHandle(hRadio);
            findClose(hFind);
        } else if (hFind) {
            findClose(hFind);
        }
    }

    FreeLibrary(bthMod);
    return found;
}
#endif

} // namespace

HostHardwareInfo WinAcpiWmiTransport::DetectHostHardware() {
    HostHardwareInfo info;
#ifdef _WIN32
    SYSTEM_INFO sysInfo{};
    GetNativeSystemInfo(&sysInfo);
    info.isArm64 = (sysInfo.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64);

    info.smbiosVersion = ReadRegistryString(
        HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemVersion");
    if (info.smbiosVersion.empty()) {
        info.smbiosVersion = ReadRegistryString(
            HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName");
    }
    info.systemSku = ReadRegistryString(
        HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemSKU");
    info.cpuBrand = ReadRegistryString(
        HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");

    const std::string brandLower = ToLower(info.cpuBrand);
    const std::string verLower = ToLower(info.smbiosVersion + " " + info.systemSku);
    info.isThinkPad = verLower.contains("thinkpad");

    if (info.isArm64 || brandLower.contains("snapdragon") || brandLower.contains("qualcomm")) {
        info.cpuArch = CpuArchitecture::SnapdragonX;
    } else if (brandLower.contains("ryzen ai")) {
        info.cpuArch = CpuArchitecture::AmdRyzenAI;
    } else if (brandLower.contains("amd") || brandLower.contains("ryzen")) {
        info.cpuArch = CpuArchitecture::AmdRyzen;
    } else if (brandLower.contains("ultra")) {
        info.cpuArch = CpuArchitecture::IntelCoreUltra;
    } else {
        info.cpuArch = CpuArchitecture::IntelCore;
    }
#else
    // Never fabricate host hardware identity when running outside Windows.
    info.isThinkPad = false;
#endif
    return info;
}

WinAcpiWmiTransport::WinAcpiWmiTransport(const ThinkPadModelProfile& profile)
    : profile_(profile) {}

WinAcpiWmiTransport::~WinAcpiWmiTransport() {
    Shutdown();
}

bool WinAcpiWmiTransport::Initialize() {
#ifdef _WIN32
    if (initialized_) return true;
    lastError_.clear();

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (hr == S_OK || hr == S_FALSE) {
        coInitialized_ = true;
    } else if (hr != RPC_E_CHANGED_MODE) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "COM initialization failed (0x%08lX).", static_cast<unsigned long>(hr));
        lastError_ = buf;
        return false;
    }

    IWbemLocator* locator = nullptr;
    hr = CoCreateInstance(
        CLSID_WbemLocator,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_IWbemLocator,
        reinterpret_cast<void**>(&locator));
    if (FAILED(hr) || !locator) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "IWbemLocator creation failed (0x%08lX).", static_cast<unsigned long>(hr));
        lastError_ = buf;
        if (coInitialized_) {
            CoUninitialize();
            coInitialized_ = false;
        }
        return false;
    }

    IWbemServices* services = nullptr;
    BSTR ns = SysAllocString(L"ROOT\\WMI");
    hr = locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services);
    SysFreeString(ns);

    if (FAILED(hr) || !services) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "WMI ROOT\\WMI ConnectServer failed (0x%08lX).", static_cast<unsigned long>(hr));
        lastError_ = buf;
        locator->Release();
        if (coInitialized_) {
            CoUninitialize();
            coInitialized_ = false;
        }
        return false;
    }

    CoSetProxyBlanket(
        services,
        RPC_C_AUTHN_WINNT,
        RPC_C_AUTHZ_NONE,
        nullptr,
        RPC_C_AUTHN_LEVEL_CALL,
        RPC_C_IMP_LEVEL_IMPERSONATE,
        nullptr,
        EOAC_NONE);

    wbemLocator_ = locator;
    wbemServices_ = services;
    bstrWql_ = SysAllocString(L"WQL");
    bstrQuery_ = SysAllocString(L"SELECT CurrentTemperature FROM MSAcpi_ThermalZoneTemperature");
    lastCoolingPolicy_ = 0xFFFFFFFFu;
    bool btState = false;
    bluetoothSupported_ = ProbeFirstBluetoothRadio(false, btState);
    initialized_ = true;
    lastError_ = "WMI ROOT\\WMI connected (no hardware EC tachometer; thermal zones only).";
    return true;
#else
    lastError_ = "Windows WMI/ACPI unavailable on non-Windows host.";
    initialized_ = false;
    bluetoothSupported_ = false;
    return false;
#endif
}

void WinAcpiWmiTransport::Shutdown() {
#ifdef _WIN32
    if (bstrWql_) {
        SysFreeString(bstrWql_);
        bstrWql_ = nullptr;
    }
    if (bstrQuery_) {
        SysFreeString(bstrQuery_);
        bstrQuery_ = nullptr;
    }
    if (wbemServices_) {
        static_cast<IWbemServices*>(wbemServices_)->Release();
        wbemServices_ = nullptr;
    }
    if (wbemLocator_) {
        static_cast<IWbemLocator*>(wbemLocator_)->Release();
        wbemLocator_ = nullptr;
    }
    if (coInitialized_) {
        CoUninitialize();
        coInitialized_ = false;
    }
    lastCoolingPolicy_ = 0xFFFFFFFFu;
#endif
    bluetoothSupported_ = false;
    initialized_ = false;
}

bool WinAcpiWmiTransport::SupportsBluetoothControl() const {
    return bluetoothSupported_;
}

bool WinAcpiWmiTransport::ReadTelemetry(EcRawState& outState) {
    outState = EcRawState{};
    outState.fan1Ctrl = requestedFan1Ctrl_;
    outState.fan2Ctrl = requestedFan2Ctrl_;

#ifdef _WIN32
    if (!initialized_ || !wbemServices_) {
        outState.valid = false;
        if (lastError_.empty()) lastError_ = "WMI transport not initialized.";
        return false;
    }

    auto* services = static_cast<IWbemServices*>(wbemServices_);
    IEnumWbemClassObject* enumerator = nullptr;
    HRESULT hr = (bstrWql_ && bstrQuery_)
        ? services->ExecQuery(
            bstrWql_,
            bstrQuery_,
            WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
            nullptr,
            &enumerator)
        : E_OUTOFMEMORY;

    int zoneIdx = 0;
    int maxZoneC = 0;
    HRESULT enumHr = S_OK;
    if (SUCCEEDED(hr) && enumerator) {
        IWbemClassObject* obj = nullptr;
        ULONG returned = 0;
        while ((enumHr = enumerator->Next(WBEM_INFINITE, 1, &obj, &returned)) == S_OK && returned > 0) {
            VARIANT vtProp;
            VariantInit(&vtProp);
            if (SUCCEEDED(obj->Get(L"CurrentTemperature", 0, &vtProp, nullptr, nullptr))) {
                // Tenths of Kelvin -> Celsius
                int tempC = 0;
                if (vtProp.vt == VT_I4 || vtProp.vt == VT_UI4) {
                    const long tenthsK = (vtProp.vt == VT_I4) ? vtProp.lVal : static_cast<long>(vtProp.ulVal);
                    tempC = static_cast<int>((tenthsK - 2732) / 10);
                }
                if (tempC > 10 && tempC < 120 && zoneIdx < 12) {
                    outState.rawSensors[static_cast<size_t>(zoneIdx)] = tempC;
                    maxZoneC = std::max(maxZoneC, tempC);
                    zoneIdx++;
                }
            }
            VariantClear(&vtProp);
            obj->Release();
        }
        enumerator->Release();
    }

    // Never fabricate telemetry: with no ACPI thermal zone (typically because
    // MSAcpi_ThermalZoneTemperature requires elevation) the read is reported invalid so the
    // engine's MaxReadErrors fail-safe hands the fan back to BIOS 0x80 control.
    if (zoneIdx == 0) {
        if (hr == static_cast<HRESULT>(0x80041003L) || enumHr == static_cast<HRESULT>(0x80041003L)) {
            lastError_ = "WMI MSAcpi_ThermalZoneTemperature access denied (Administrator elevation required).";
        } else if (FAILED(hr)) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "WMI ExecQuery failed (0x%08lX).", static_cast<unsigned long>(hr));
            lastError_ = buf;
        } else if (FAILED(enumHr)) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "WMI thermal zone enumeration failed (0x%08lX; run as Administrator).",
                          static_cast<unsigned long>(enumHr));
            lastError_ = buf;
        } else {
            lastError_ = "No active ACPI thermal zones returned (0x80041003 / elevation or firmware limit).";
        }
        outState.valid = false;
        return false;
    }

    // WMI/ACPI has no tachometer: RPM is unknown, not zero, so the engine must not raise a
    // false fan-stall alarm for this tier.
    outState.fan1Rpm = 0;
    outState.fan2Rpm = 0;
    outState.rpmValid = false;
    (void)maxZoneC;
    lastError_ = "WMI/ACPI reading " + std::to_string(zoneIdx) + " thermal zone(s); fan tachometer N/A.";
    outState.valid = true;
    return true;
#else
    // Never fabricate telemetry on non-Windows hosts.
    outState.valid = false;
    lastError_ = "Windows WMI/ACPI unavailable on non-Windows host.";
    return false;
#endif
}

bool WinAcpiWmiTransport::WriteFanLevel(int fanIndex, int level) {
    if (fanIndex == 0 || !profile_.independentDualFanControl) {
        requestedFan1Ctrl_ = static_cast<uint8_t>(std::clamp(level, 0, 255));
        if (!profile_.independentDualFanControl) {
            requestedFan2Ctrl_ = requestedFan1Ctrl_;
        }
    } else {
        requestedFan2Ctrl_ = static_cast<uint8_t>(std::clamp(level, 0, 255));
    }

#ifdef _WIN32
    // Map high-level cooling intent to Windows Active Power Scheme cooling policy (HVCI-safe)
    const DWORD coolingPolicy = (level == 0) ? 0u : 1u; // 0 = Passive, 1 = Active
    if (coolingPolicy != lastCoolingPolicy_) {
        GUID* activePolicy = nullptr;
        if (PowerGetActiveScheme(nullptr, &activePolicy) == ERROR_SUCCESS && activePolicy) {
            PowerWriteACValueIndex(
                nullptr,
                activePolicy,
                &GUID_PROCESSOR_SETTINGS_SUBGROUP,
                &GUID_SYSTEM_COOLING_POLICY,
                coolingPolicy);
            PowerWriteDCValueIndex(
                nullptr,
                activePolicy,
                &GUID_PROCESSOR_SETTINGS_SUBGROUP,
                &GUID_SYSTEM_COOLING_POLICY,
                coolingPolicy);
            PowerSetActiveScheme(nullptr, activePolicy);
            LocalFree(activePolicy);
            lastCoolingPolicy_ = coolingPolicy;
        }
    }
#endif
    return true;
}

bool WinAcpiWmiTransport::ToggleBluetooth(bool /*edr*/) {
#ifdef _WIN32
    bool nextState = false;
    if (!ProbeFirstBluetoothRadio(true, nextState)) {
        lastError_ = "No local Bluetooth radio available via Bthprops.cpl.";
        return false;
    }
    return nextState;
#else
    return false;
#endif
}

} // namespace tpfan
