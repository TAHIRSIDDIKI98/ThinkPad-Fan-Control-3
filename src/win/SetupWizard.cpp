#include "SetupWizard.hpp"
#include "../core/EcDiagnostics.hpp"
#include "../core/ModelDatabase.hpp"
#include "../../res/resource.h"

#include <algorithm>
#include <filesystem>
#include <shellapi.h>
#include <string>
#include <utility>

namespace tpfan {

#ifdef _WIN32

namespace {

constexpr int IDC_WIZ_TITLE = 9501;
constexpr int IDC_WIZ_BODY = 9502;
constexpr int IDC_WIZ_CHECK_CONSENT = 9503;
constexpr int IDC_WIZ_BTN_PAWNIO = 9504;
constexpr int IDC_WIZ_BTN_REPROBE = 9505;
constexpr int IDC_WIZ_RADIO_WHISPER = 9506;
constexpr int IDC_WIZ_RADIO_BALANCED = 9507;
constexpr int IDC_WIZ_RADIO_PERF = 9508;
constexpr int IDC_WIZ_BTN_FANTEST = 9509;
constexpr int IDC_WIZ_LBL_TESTSTAT = 9510;
constexpr int IDC_WIZ_CHECK_AUTOSTART = 9511;
constexpr int IDC_WIZ_CHECK_OPENCONSOLE = 9512;
constexpr int IDC_WIZ_BTN_BACK = 9513;
constexpr int IDC_WIZ_BTN_NEXT = 9514;
constexpr int IDC_WIZ_BTN_CANCEL = 9515;
constexpr UINT_PTR kWizFanTestTimerId = 9550;

std::wstring ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(0, len - 1)), L'\0');
    if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

bool CheckPawnIoInstalledFiles(std::wstring& outDetail) {
    wchar_t pfBuf[1024]{};
    const DWORD len = GetEnvironmentVariableW(L"ProgramFiles", pfBuf, static_cast<DWORD>(std::size(pfBuf)));
    const std::filesystem::path dir = (len > 0 && len < static_cast<DWORD>(std::size(pfBuf)))
        ? (std::filesystem::path(pfBuf) / L"PawnIO")
        : std::filesystem::path(L"C:\\Program Files\\PawnIO");
    const bool hasDll = std::filesystem::exists(dir / L"PawnIOLib.dll");
    const bool hasTpBin = std::filesystem::exists(dir / L"LpcThinkpadEC.bin");
    const bool hasAcpiBin = std::filesystem::exists(dir / L"LpcACPIEC.bin");
    if (hasDll && (hasTpBin || hasAcpiBin)) {
        outDetail = L"PawnIO ready (" + dir.wstring() + L")";
        return true;
    }
    if (hasDll) {
        outDetail = L"PawnIOLib.dll found, but LpcThinkpadEC.bin / LpcACPIEC.bin missing.";
        return false;
    }
    outDetail = L"PawnIO is not installed in " + dir.wstring() + L".";
    return false;
}

struct WizardState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HFONT uiFont = nullptr;
    HFONT titleFont = nullptr;
    SetupWizardInput input;
    SetupWizardResult result;
    std::shared_ptr<DynamicEcPortTransport> probeEc;

    int step = 0; // 0..4
    bool done = false;
    bool pawnioFound = false;
    std::wstring pawnioDetail;

    bool consentChecked = false;
    ThermalProfileKind profileChoice = ThermalProfileKind::Balanced;
    bool autostartChecked = false;
    bool openConsoleChecked = true;

    bool fanTestRunning = false;
    int fanTestTicks = 0;
    std::wstring fanTestStatus = L"Ready. Runs Fan 1 at Level 3 for 3 s then restores BIOS (0x80).";

    HWND hTitle = nullptr;
    HWND hBody = nullptr;
    HWND hConsent = nullptr;
    HWND hBtnPawnio = nullptr;
    HWND hBtnReprobe = nullptr;
    HWND hRadioWhi = nullptr;
    HWND hRadioBal = nullptr;
    HWND hRadioPerf = nullptr;
    HWND hBtnFanTest = nullptr;
    HWND hLblTestStat = nullptr;
    HWND hCheckAutoStart = nullptr;
    HWND hCheckConsole = nullptr;
    HWND hBtnBack = nullptr;
    HWND hBtnNext = nullptr;
    HWND hBtnCancel = nullptr;

    void StopFanTest(bool abortReason) {
        if (!fanTestRunning) return;
        fanTestRunning = false;
        if (hwnd) KillTimer(hwnd, kWizFanTestTimerId);
        if (probeEc) {
            probeEc->RestoreBiosControl(input.model.fanCount);
        }
        fanTestStatus = abortReason
            ? L"Test aborted — BIOS control (0x80) restored."
            : L"Completed cleanly — BIOS control (0x80) restored.";
    }

    void RefreshPawnIo() {
        pawnioFound = CheckPawnIoInstalledFiles(pawnioDetail);
        if (pawnioFound && !input.pawnioStatus.empty() && input.pawnioStatus != "not installed") {
            pawnioDetail += L" [v" + ToWide(input.pawnioStatus) + L"]";
        }
    }

    void UpdateUiForStep() {
        auto show = [](HWND h, bool v) {
            if (h) ShowWindow(h, v ? SW_SHOW : SW_HIDE);
        };
        show(hConsent, step == 0 && !input.model.verified);
        show(hBtnPawnio, step == 1 && !pawnioFound);
        show(hBtnReprobe, step == 1);
        show(hRadioWhi, step == 2);
        show(hRadioBal, step == 2);
        show(hRadioPerf, step == 2);
        show(hBtnFanTest, step == 3);
        show(hLblTestStat, step == 3);
        show(hCheckAutoStart, step == 4);
        show(hCheckConsole, step == 4);

        EnableWindow(hBtnBack, step > 0 && !fanTestRunning);
        SetWindowTextW(hBtnNext, (step == 4) ? L"Finish" : L"Next >");

        if (step == 0) {
            SetWindowTextW(hTitle, L"Step 1 of 5 — Hardware Model & EC Safety Check");
            std::wstring body =
                L"Detected profile: " + ToWide(input.model.modelName) + L" [" + ToWide(input.model.id) + L"]\r\n" +
                L"Status: " + (input.model.verified ? L"VERIFIED HARDWARE EVIDENCE" : L"UNVERIFIED (Read-Only by default)") + L"\r\n" +
                L"EC probe verdict: " + ToWide(input.layoutVerdict) + L"\r\n\r\n";
            if (input.model.verified) {
                body += L"Evidence: " + ToWide(input.model.evidence) + L"\r\n\r\nSafe direct EC fan control is verified for this family.";
            } else {
                body += L"Unverified models remain read-only until you explicitly opt in below, or submit an EC Report for verification.";
            }
            SetWindowTextW(hBody, body.c_str());
            SendMessageW(hConsent, BM_SETCHECK, consentChecked ? BST_CHECKED : BST_UNCHECKED, 0);
        } else if (step == 1) {
            SetWindowTextW(hTitle, L"Step 2 of 5 — PawnIO Driver & Core Isolation (HVCI)");
            RefreshPawnIo();
            std::wstring body =
                pawnioDetail + L"\r\n\r\n"
                L"TPFanCtrl3 uses namazso's signed PawnIO driver for HVCI-safe direct EC writes and RPM telemetry.\r\n"
                L"Because PawnIO is GPL-2.0 licensed, it is never bundled inside TPFanCtrl3.exe; install it via winget below or continue in Read-Only / WMI mode.";
            SetWindowTextW(hBody, body.c_str());
        } else if (step == 2) {
            SetWindowTextW(hTitle, L"Step 3 of 5 — Choose Initial Thermal Profile");
            SetWindowTextW(hBody, L"Select the starting Smart Mode fan curve profile (customizable anytime in the curve editor):");
            CheckRadioButton(hwnd, IDC_WIZ_RADIO_WHISPER, IDC_WIZ_RADIO_PERF,
                             profileChoice == ThermalProfileKind::Whisper ? IDC_WIZ_RADIO_WHISPER :
                             (profileChoice == ThermalProfileKind::Performance ? IDC_WIZ_RADIO_PERF : IDC_WIZ_RADIO_BALANCED));
        } else if (step == 3) {
            SetWindowTextW(hTitle, L"Step 4 of 5 — Optional 3-Second Live Fan Test");
            const bool writesOk = probeEc && probeEc->SupportsRawEcWrite() && (input.model.verified || consentChecked);
            std::wstring body = writesOk
                ? L"Optionally spin Fan 1 at Level 3 for 3 seconds to confirm tachometer response. Any read error or dialog close immediately restores BIOS control (0x80)."
                : L"Fan test is disabled because direct EC writes are unavailable or the detected model is unverified without explicit opt-in.\r\n\r\nYou may proceed to Step 5 safely in read-only monitoring mode.";
            SetWindowTextW(hBody, body.c_str());
            EnableWindow(hBtnFanTest, writesOk && !fanTestRunning);
            SetWindowTextW(hLblTestStat, fanTestStatus.c_str());
        } else {
            SetWindowTextW(hTitle, L"Step 5 of 5 — Startup & Finish");
            SetWindowTextW(hBody,
                L"Setup is ready to write TPFanControl.ini next to TPFanCtrl3.exe.\r\n\r\n"
                L"\"Start with Windows\" creates a highest-privilege Task Scheduler logon entry so TPFanCtrl3 starts cleanly with zero UAC prompt.");
            SendMessageW(hCheckAutoStart, BM_SETCHECK, autostartChecked ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(hCheckConsole, BM_SETCHECK, openConsoleChecked ? BST_CHECKED : BST_UNCHECKED, 0);
        }
    }

    void InstallPawnIoViaWinget() {
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.hwnd = hwnd;
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"runas";
        sei.lpFile = L"cmd.exe";
        sei.lpParameters = L"/c winget install --id namazso.PawnIO -e --accept-package-agreements --accept-source-agreements";
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) {
            if (sei.hProcess) {
                WaitForSingleObject(sei.hProcess, 120000);
                CloseHandle(sei.hProcess);
            }
            if (probeEc) {
                probeEc->Shutdown();
                probeEc->Initialize();
            }
            UpdateUiForStep();
        }
    }

    void StartFanTest() {
        if (!probeEc || !probeEc->SupportsRawEcWrite()) return;
        if (!input.model.verified && !consentChecked) return;
        if (!probeEc->WriteFanLevel(0, 3)) {
            fanTestStatus = L"Write rejected (" + ToWide(probeEc->LastErrorDetail()) + L") — restored BIOS (0x80).";
            probeEc->RestoreBiosControl(input.model.fanCount);
            SetWindowTextW(hLblTestStat, fanTestStatus.c_str());
            return;
        }
        fanTestRunning = true;
        fanTestTicks = 0;
        fanTestStatus = L"Spinning Fan 1 at Level 3... (0 / 3 s)";
        SetWindowTextW(hLblTestStat, fanTestStatus.c_str());
        EnableWindow(hBtnFanTest, FALSE);
        EnableWindow(hBtnBack, FALSE);
        EnableWindow(hBtnNext, FALSE);
        SetTimer(hwnd, kWizFanTestTimerId, 1000, nullptr);
    }
};

LRESULT CALLBACK WizardWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WizardState* st = reinterpret_cast<WizardState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        st = static_cast<WizardState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        st->hwnd = hwnd;
        return TRUE;
    }
    if (!st) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_CREATE: {
            const int dpi = static_cast<int>(std::max<UINT>(96, GetDpiForWindow(hwnd)));
            auto sc = [dpi](int v) { return MulDiv(v, dpi, 96); };
            st->uiFont = CreateFontW(-sc(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            st->titleFont = CreateFontW(-sc(15), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            auto mk = [&](const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id, bool isTitle = false) {
                HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                                         sc(x), sc(y), sc(w), sc(h), hwnd,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                if (c) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(isTitle ? st->titleFont : st->uiFont), TRUE);
                return c;
            };

            st->hTitle = mk(L"STATIC", L"", 0, 16, 14, 428, 26, IDC_WIZ_TITLE, true);
            st->hBody = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_BORDER | WS_VSCROLL, 16, 46, 428, 128, IDC_WIZ_BODY);

            st->hConsent = mk(L"BUTTON", L"I accept hardware risk and allow writes on this unverified model",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 16, 184, 428, 24, IDC_WIZ_CHECK_CONSENT);
            st->hBtnPawnio = mk(L"BUTTON", L"Install PawnIO (winget)", BS_PUSHBUTTON | WS_TABSTOP,
                                16, 184, 180, 28, IDC_WIZ_BTN_PAWNIO);
            st->hBtnReprobe = mk(L"BUTTON", L"Re-check PawnIO", BS_PUSHBUTTON | WS_TABSTOP,
                                 206, 184, 140, 28, IDC_WIZ_BTN_REPROBE);

            st->hRadioWhi = mk(L"BUTTON", L"Whisper — Ultra-quiet acoustic curve", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP,
                               20, 182, 410, 22, IDC_WIZ_RADIO_WHISPER);
            st->hRadioBal = mk(L"BUTTON", L"Balanced — Quiet idle, progressive load cooling (Recommended)", BS_AUTORADIOBUTTON,
                               20, 208, 410, 22, IDC_WIZ_RADIO_BALANCED);
            st->hRadioPerf = mk(L"BUTTON", L"Performance — Aggressive thermal headroom for CAD / builds", BS_AUTORADIOBUTTON,
                                20, 234, 410, 22, IDC_WIZ_RADIO_PERF);

            st->hBtnFanTest = mk(L"BUTTON", L"Run 3s Level-3 Fan Test", BS_PUSHBUTTON | WS_TABSTOP,
                                 16, 184, 190, 28, IDC_WIZ_BTN_FANTEST);
            st->hLblTestStat = mk(L"STATIC", L"", 0, 16, 220, 428, 36, IDC_WIZ_LBL_TESTSTAT);

            st->hCheckAutoStart = mk(L"BUTTON", L"Start with Windows (Task Scheduler, no UAC prompt)",
                                     BS_AUTOCHECKBOX | WS_TABSTOP, 16, 184, 428, 24, IDC_WIZ_CHECK_AUTOSTART);
            st->hCheckConsole = mk(L"BUTTON", L"Open console after setup finishes",
                                   BS_AUTOCHECKBOX | WS_TABSTOP, 16, 214, 428, 24, IDC_WIZ_CHECK_OPENCONSOLE);

            st->hBtnBack = mk(L"BUTTON", L"< Back", BS_PUSHBUTTON | WS_TABSTOP, 176, 288, 84, 28, IDC_WIZ_BTN_BACK);
            st->hBtnNext = mk(L"BUTTON", L"Next >", BS_DEFPUSHBUTTON | WS_TABSTOP, 268, 288, 84, 28, IDC_WIZ_BTN_NEXT);
            st->hBtnCancel = mk(L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, 360, 288, 84, 28, IDC_WIZ_BTN_CANCEL);

            st->UpdateUiForStep();
            return 0;
        }
        case WM_TIMER:
            if (wp == kWizFanTestTimerId && st->fanTestRunning) {
                ++st->fanTestTicks;
                EcRawState raw{};
                if (!st->probeEc || !st->probeEc->ReadTelemetry(raw) || raw.rawSensors[0] <= 0) {
                    st->StopFanTest(true);
                    EnableWindow(st->hBtnNext, TRUE);
                    st->UpdateUiForStep();
                    return 0;
                }
                st->fanTestStatus = L"Fan 1 @ Level 3 (" + std::to_wstring(st->fanTestTicks) + L"/3 s) — " +
                                    (raw.rpmValid ? (std::to_wstring(raw.fan1Rpm) + L" RPM") : L"No tach");
                SetWindowTextW(st->hLblTestStat, st->fanTestStatus.c_str());
                if (st->fanTestTicks >= 3) {
                    st->StopFanTest(false);
                    EnableWindow(st->hBtnNext, TRUE);
                    st->UpdateUiForStep();
                }
            }
            return 0;
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (id == IDC_WIZ_CHECK_CONSENT) {
                st->consentChecked = (SendMessageW(st->hConsent, BM_GETCHECK, 0, 0) == BST_CHECKED);
            } else if (id == IDC_WIZ_BTN_PAWNIO) {
                st->InstallPawnIoViaWinget();
            } else if (id == IDC_WIZ_BTN_REPROBE) {
                if (st->probeEc) {
                    st->probeEc->Shutdown();
                    st->probeEc->Initialize();
                }
                st->UpdateUiForStep();
            } else if (id == IDC_WIZ_RADIO_WHISPER) {
                st->profileChoice = ThermalProfileKind::Whisper;
            } else if (id == IDC_WIZ_RADIO_BALANCED) {
                st->profileChoice = ThermalProfileKind::Balanced;
            } else if (id == IDC_WIZ_RADIO_PERF) {
                st->profileChoice = ThermalProfileKind::Performance;
            } else if (id == IDC_WIZ_BTN_FANTEST) {
                st->StartFanTest();
            } else if (id == IDC_WIZ_CHECK_AUTOSTART) {
                st->autostartChecked = (SendMessageW(st->hCheckAutoStart, BM_GETCHECK, 0, 0) == BST_CHECKED);
            } else if (id == IDC_WIZ_CHECK_OPENCONSOLE) {
                st->openConsoleChecked = (SendMessageW(st->hCheckConsole, BM_GETCHECK, 0, 0) == BST_CHECKED);
            } else if (id == IDC_WIZ_BTN_BACK && st->step > 0) {
                --st->step;
                st->UpdateUiForStep();
            } else if (id == IDC_WIZ_BTN_NEXT) {
                if (st->step < 4) {
                    ++st->step;
                    st->UpdateUiForStep();
                } else {
                    st->StopFanTest(false);
                    st->result.completed = true;
                    st->result.allowUnverifiedWrites = st->input.model.verified ? false : st->consentChecked;
                    st->result.selectedProfile = st->profileChoice;
                    st->result.startWithWindows = st->autostartChecked;
                    st->result.openConsole = st->openConsoleChecked;
                    st->done = true;
                    DestroyWindow(hwnd);
                }
            } else if (id == IDC_WIZ_BTN_CANCEL) {
                st->StopFanTest(true);
                st->result.completed = false;
                st->done = true;
                DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_CLOSE:
            st->StopFanTest(true);
            st->result.completed = false;
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            st->StopFanTest(true);
            if (st->uiFont) { DeleteObject(st->uiFont); st->uiFont = nullptr; }
            if (st->titleFont) { DeleteObject(st->titleFont); st->titleFont = nullptr; }
            st->done = true;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

SetupWizardResult RunSetupWizardModal(
    HINSTANCE hInstance,
    HWND parentHwnd,
    const SetupWizardInput& input,
    std::shared_ptr<DynamicEcPortTransport> probeEc) {
    WizardState state;
    state.hInst = hInstance;
    state.input = input;
    state.probeEc = std::move(probeEc);
    state.consentChecked = input.config.allowUnverifiedWrites;
    state.profileChoice = input.config.thermalProfile;
    state.autostartChecked = input.config.startWithWindows;
    state.openConsoleChecked = !input.config.startMinimized;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WizardWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_MAIN));
    wc.lpszClassName = L"TPFanCtrl3SetupWizardWnd";
    RegisterClassExW(&wc);

    const UINT dpi = parentHwnd ? std::max<UINT>(96, GetDpiForWindow(parentHwnd)) : 96;
    const int w = MulDiv(476, static_cast<int>(dpi), 96);
    const int h = MulDiv(368, static_cast<int>(dpi), 96);

    if (parentHwnd) EnableWindow(parentHwnd, FALSE);

    HWND wizHwnd = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        wc.lpszClassName,
        L"TPFanCtrl3 Setup Wizard (v3.1.0)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, w, h,
        parentHwnd, nullptr, hInstance, &state);

    if (wizHwnd) {
        ShowWindow(wizHwnd, SW_SHOW);
        UpdateWindow(wizHwnd);
        MSG msg{};
        while (!state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(wizHwnd, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    if (parentHwnd) {
        EnableWindow(parentHwnd, TRUE);
        SetForegroundWindow(parentHwnd);
    }

    // Guarantee BIOS restore even if modal terminated early without completing fan test.
    if (state.probeEc) {
        state.probeEc->RestoreBiosControl(input.model.fanCount);
    }
    return state.result;
}

#endif

} // namespace tpfan
