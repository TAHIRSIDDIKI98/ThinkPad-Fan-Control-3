cmake_minimum_required(VERSION 3.25)
project(TPFanCtrl3 VERSION 3.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# CMake's MSVC compiler module knows that /std:c++latest enables C++26 but (as of
# CMake 4.3) does not declare a CXX26 standard flag for MSVC, so CMAKE_CXX_STANDARD 26
# would be rejected at generate time. Supply the mapping explicitly so C++26 stays on
# and MSVC receives /std:c++latest.
if(MSVC AND NOT DEFINED CMAKE_CXX26_STANDARD_COMPILE_OPTION)
    set(CMAKE_CXX26_STANDARD_COMPILE_OPTION "-std:c++latest")
    set(CMAKE_CXX26_EXTENSION_COMPILE_OPTION "-std:c++latest")
    set(CMAKE_CXX26_STANDARD__HAS_FULL_SUPPORT ON)
endif()

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W4 /utf-8 /Zc:__cplusplus)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    # windows.h maps IDC_ARROW & friends to their ANSI form unless UNICODE is defined, and its
    # min()/max() macros collide with the std::min/std::max calls used throughout the codebase.
    add_compile_definitions(UNICODE _UNICODE NOMINMAX)
endif()

add_library(tpfanctrl3_core STATIC
    src/core/EcDiagnostics.cpp
    src/core/EcMemoryMap.cpp
    src/core/FileLogger.cpp
    src/core/FrameBudgetMonitor.cpp
    src/core/HttpClient.cpp
    src/core/IniConfig.cpp
    src/core/ModelDatabase.cpp
    src/core/SmartCurveEngine.cpp
    src/core/ThermalFeatures.cpp
    src/core/UpdateCheck.cpp
    src/hal/VirtualEcTransport.cpp
)
target_include_directories(tpfanctrl3_core PUBLIC src)
if(WIN32)
    target_link_libraries(tpfanctrl3_core PUBLIC winhttp bcrypt wintrust)
endif()

if(WIN32)
    add_executable(TPFanCtrl3 WIN32
        src/win/main.cpp
        src/win/AutoStart.cpp
        src/win/ClassicDialogWindow.cpp
        src/win/EcOwnership.cpp
        src/win/MiniHudWindow.cpp
        src/win/ModernConsoleWindow.cpp
        src/win/SetupWizard.cpp
        src/win/ThermalGlitchEffect.cpp
        src/win/TrayIconHost.cpp
        src/win/WatchdogProcess.cpp
        src/win/WinSystemGuards.cpp
        src/hal/WinAcpiWmiTransport.cpp
        src/hal/DynamicEcPortTransport.cpp
        res/TPFanCtrl3.rc
    )
    target_link_libraries(TPFanCtrl3 PRIVATE
        tpfanctrl3_core
        d2d1
        d3d11
        dxgi
        dxguid
        dwrite
        dwmapi
        wbemuuid
        ole32
        oleaut32
        powrprof
        comctl32
        comdlg32
        advapi32
        shell32
        user32
        gdi32
        version
        winhttp
        bcrypt
        wintrust
    )
    # res/TPFanCtrl3.rc embeds the PerMonitorV2 DPI + Common-Controls v6 manifest as
    # RT_MANIFEST, so the linker must not generate and embed a second one.
    target_link_options(TPFanCtrl3 PRIVATE /MANIFEST:NO)
    set_target_properties(TPFanCtrl3 PROPERTIES
        WIN32_EXECUTABLE TRUE
        OUTPUT_NAME "TPFanCtrl3"
    )
endif()

enable_testing()
add_executable(tpfanctrl3_tests tests/CoreTests.cpp)
# The safety suites construct DynamicEcPortTransport directly to assert that the
# uninitialised transport refuses RestoreBiosControl/DumpEcRange, so the HAL unit must be
# linked into the test binary too (it is Windows-only, like the transport itself).
if(WIN32)
    target_sources(tpfanctrl3_tests PRIVATE src/hal/DynamicEcPortTransport.cpp)
    # The transport queries PawnIOLib.dll's file version through the version APIs.
    target_link_libraries(tpfanctrl3_tests PRIVATE version)
endif()
target_link_libraries(tpfanctrl3_tests PRIVATE tpfanctrl3_core)
add_test(NAME CoreTests COMMAND tpfanctrl3_tests)
