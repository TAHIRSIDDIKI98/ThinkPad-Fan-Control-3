#pragma once

#include <string>
#include <utility>
#include <vector>

namespace tpfan {

struct ReleaseAssetInfo {
    std::string name;
    std::string downloadUrl;
};

struct ReleaseInfo {
    bool valid = false;
    std::string tagName;
    std::string version;
    std::string htmlUrl;
    std::string bodyExcerpt;
    std::string preferredAssetName;
    std::string preferredAssetUrl;
    std::string checksumsUrl;
    std::string expectedSha256;
    std::vector<ReleaseAssetInfo> assets;
};

// Returns -1 if a < b, 0 if equal, +1 if a > b.
// Prereleases ("3.1.0-rc1") sort below final release ("3.1.0").
[[nodiscard]] int CompareSemver(const std::string& a, const std::string& b);

[[nodiscard]] constexpr bool IsCurrentBuildArm64() noexcept {
#if defined(_M_ARM64) || defined(__aarch64__)
    return true;
#else
    return false;
#endif
}

// Parses GitHub /releases/latest JSON response without third-party JSON dependencies.
[[nodiscard]] ReleaseInfo ParseReleaseJson(const std::string& jsonText, bool preferArm64 = IsCurrentBuildArm64());

// Parses SHA256SUMS.txt lines ("<64-hex>  <filename>" or "<64-hex> *<filename>").
[[nodiscard]] std::vector<std::pair<std::string, std::string>> ParseSha256Sums(const std::string& sumsText);
[[nodiscard]] std::string FindExpectedSha256(const std::string& sumsText, const std::string& assetName);
[[nodiscard]] bool VerifySha256Match(const std::string& expectedHex, const std::string& actualHex);

// Live GitHub release check (privacy-preserving WinHTTP GET; never auto-installs).
[[nodiscard]] bool FetchLatestRelease(
    const std::string& currentVersion,
    ReleaseInfo& outInfo,
    std::string& outError);

// Downloads asset to destPath, enforces SHA-256 checksum match if present,
// and reports Authenticode signature status.
[[nodiscard]] bool DownloadAndVerifyReleaseAsset(
    const ReleaseInfo& info,
    const std::string& currentVersion,
    const std::string& destPath,
    bool& outAuthenticodeValid,
    std::string& outStatus);

} // namespace tpfan
