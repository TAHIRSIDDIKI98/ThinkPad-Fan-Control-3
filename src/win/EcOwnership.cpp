#include "EcOwnership.hpp"

namespace tpfan {

EcOwnershipGuard::~EcOwnershipGuard() {
    Release();
}

bool EcOwnershipGuard::TryAcquire(const std::string& roleLabel) {
#ifdef _WIN32
    if (ownsEc_ && mutex_) {
        roleLabel_ = roleLabel;
        return true;
    }
    if (!mutex_) {
        mutex_ = CreateMutexW(nullptr, FALSE, L"Global\\TPFanControlEcOwner");
        if (!mutex_ && GetLastError() == ERROR_ACCESS_DENIED) {
            // Session-0 service already holds Global\TPFanControlEcOwner with SYSTEM/admin DACL.
            // Never fall back to Local\ or an unelevated GUI will falsely claim EC ownership.
            ownsEc_ = false;
            roleLabel_ = "READ-ONLY";
            return false;
        }
    }
    if (!mutex_) {
        ownsEc_ = false;
        roleLabel_ = "READ-ONLY";
        return false;
    }
    const DWORD waitRes = WaitForSingleObject(mutex_, 0);
    if (waitRes == WAIT_OBJECT_0 || waitRes == WAIT_ABANDONED) {
        ownsEc_ = true;
        roleLabel_ = roleLabel.empty() ? "GUI" : roleLabel;
        return true;
    }
    ownsEc_ = false;
    roleLabel_ = "READ-ONLY";
    return false;
#else
    (void)roleLabel;
    ownsEc_ = false;
    roleLabel_ = "READ-ONLY";
    return false;
#endif
}

void EcOwnershipGuard::Release() {
#ifdef _WIN32
    if (mutex_) {
        if (ownsEc_) {
            ReleaseMutex(mutex_);
            ownsEc_ = false;
        }
        CloseHandle(mutex_);
        mutex_ = nullptr;
    }
    roleLabel_ = "READ-ONLY";
#endif
}

} // namespace tpfan
