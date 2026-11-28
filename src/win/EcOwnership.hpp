#pragma once

#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

class EcOwnershipGuard {
public:
    EcOwnershipGuard() = default;
    ~EcOwnershipGuard();

    // Tries to claim exclusive EC write ownership via Global\TPFanControlEcOwner.
    // roleLabel should be "GUI" or "SERVICE".
    bool TryAcquire(const std::string& roleLabel);
    void Release();

    bool OwnsEc() const noexcept { return ownsEc_; }
    std::string OwnerLabel() const { return ownsEc_ ? roleLabel_ : "READ-ONLY"; }

private:
    bool ownsEc_ = false;
    std::string roleLabel_ = "READ-ONLY";
#ifdef _WIN32
    HANDLE mutex_ = nullptr;
#endif
};

} // namespace tpfan
