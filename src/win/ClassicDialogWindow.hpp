#pragma once

#include "../core/Types.hpp"
#include <functional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

struct WindowCallbacks {
    std::function<void(FanMode)> onSetMode;
    std::function<void(int)> onSetSmartProfile;
    std::function<void(int)> onSetManualLevel;
    std::function<void(int fanIndex, int level)> onSetFanManualLevel;
    std::function<void(bool linked)> onSetManualFansLinked;
    std::function<void(bool)> onSetShowAll;
    std::function<void(const std::string& sensorName)> onToggleIgnoreSensor;
    std::function<void(int sensorIdx, int delta)> onAdjustSensorOffset;
    std::function<void()> onResetPeaks;
    std::function<void(bool enabled)> onSetAutoPowerSwitch;
    std::function<void()> onToggleMiniHud;
    std::function<void(bool enabled)> onToggleDryRunSandbox;
    std::function<void(int cpuPct, int gpuPct, int ambientC)> onSetSandboxWorkload;
    std::function<void()> onInjectEcReadError;
    std::function<void()> onToggleSimFanStall;
    std::function<void(bool fahrenheit)> onSetFahrenheit;
    std::function<void(bool enabled)> onSetLog2File;
    std::function<void(bool enabled)> onSetLog2Csv;
    std::function<void()> onToggleUiStyle;
    std::function<void()> onExportIni;
    std::function<bool()> onSaveIniToDisk;
    std::function<bool()> onReloadIniFromDisk;
    std::function<bool()> onCopyIniToClipboard;
    std::function<std::string()> onImportIniFromClipboard;
    std::function<bool(const std::string& issueCode)> onAutoFixIniIssue;
    std::function<void()> onResetPresetDefaults;
    std::function<void(int fanIndex, const std::string& source)> onSetFanSensorSource;
    std::function<void(int manExitDelta, int critTempDelta, int cycleDelta)> onAdjustSafetyLimits;
    std::function<void(bool isAc)> onCycleAutoPowerProfile;
    std::function<void(const std::string& modelId, ThermalProfileKind)> onApplyModelPreset;
    std::function<void(bool independent)> onToggleDualFanIndependent;
    std::function<void(int fanIndex, int pointIdx, SmartLevelPoint updated)> onEditCurvePoint;
    std::function<void(int fanIndex)> onAddCurvePoint;
    std::function<void(int fanIndex, int pointIdx)> onRemoveCurvePoint;
    std::function<void()> onMinimizeToTray;
    std::function<void()> onRequestExit;
    std::function<void(const std::vector<std::string>&)> onFlushFrameBudgetLogs;
    std::function<void()> onRestartElevated;
    std::function<void()> onReprobeTransports;
    std::function<void(int action)> onManageService;
    std::function<void(bool stayOnTop)> onSetStayOnTop;
    std::function<void(bool noBallons)> onSetNoBallons;
    std::function<void(bool useTwr)> onSetUseTwr;
    std::function<void(int prio)> onSetProcessPriority;
    std::function<void()> onOpenAppFolder;
    std::function<void()> onEcReport;
    std::function<void()> onTakeOwnership;
    std::function<void()> onToggleAutoStart;
    std::function<void()> onRunWizard;
    std::function<void()> onCheckUpdates;
    std::function<void()> onStartCalibration;
    std::function<void(int mins)> onToggleQuietTimer;
    std::function<void()> onToggleSmoothing;
};

class ClassicDialogWindow {
public:
    ClassicDialogWindow() = default;
    ~ClassicDialogWindow();

#ifdef _WIN32
    bool Create(HINSTANCE hInstance, WindowCallbacks callbacks, bool stayOnTop, bool slim);
    void Show(bool visible);
    void SetStayOnTop(bool stayOnTop);
    void SyncFromState(const TelemetrySnapshot& snap, const AppConfig& cfg, const ThinkPadModelProfile& model);
    HWND Hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);
    void BuildControls();
    void CommitManualEdit();

    HWND hwnd_ = nullptr;
    HINSTANCE hInstance_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT monoFont_ = nullptr;
    WindowCallbacks callbacks_;
    bool slim_ = false;
    bool updating_ = false;
    int lastManualLevel_ = 0;

    std::wstring cachedState_;
    std::wstring cachedSwitch_;
    std::wstring cachedSpeed_;
    std::wstring cachedTemps_;
    std::wstring cachedStatus_;
    std::wstring cachedLast_;
    std::wstring cachedLog_;
    int cachedManEdit_ = -1;
#endif
};

} // namespace tpfan
