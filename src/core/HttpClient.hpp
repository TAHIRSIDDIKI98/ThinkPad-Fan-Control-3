#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tpfan {

struct HttpResponse {
    bool ok = false;
    int statusCode = 0;
    std::string body;
    std::string error;
};

// Stateless WinHTTP GET helper (8-second timeouts, User-Agent only, zero cookies/tracking).
[[nodiscard]] HttpResponse HttpGetUtf8(
    const std::string& url,
    const std::string& userAgent,
    int timeoutMs = 8000);

[[nodiscard]] bool HttpDownloadToFile(
    const std::string& url,
    const std::string& userAgent,
    const std::string& filePath,
    int timeoutMs,
    std::string& outError);

// Computes lowercase hex SHA-256 of a local file using Windows CNG (bcrypt.lib).
[[nodiscard]] bool ComputeFileSha256Hex(
    const std::string& filePath,
    std::string& outHex,
    std::string& outError);

// Checks Authenticode signature using WinVerifyTrust (wintrust.lib).
[[nodiscard]] bool VerifyFileAuthenticode(
    const std::string& filePath,
    std::string& outDetail);

} // namespace tpfan
