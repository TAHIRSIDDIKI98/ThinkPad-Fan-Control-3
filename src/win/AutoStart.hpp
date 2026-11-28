#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

bool IsAutoStartEnabled();

#ifdef _WIN32
bool SetAutoStart(bool enable, HWND owner = nullptr);
#else
inline bool SetAutoStart(bool, void* = nullptr) { return false; }
#endif

} // namespace tpfan
