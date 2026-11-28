#include "HttpClient.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wintrust.h>
#include <softpub.h>
#endif

namespace tpfan {

namespace {

#ifdef _WIN32
std::wstring ToWideUtf8(const std::string& s) {
    if (s.empty()) return {};
    const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 1) return {};
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

bool PerformWinHttpGet(
    const std::string& url,
    const std::string& userAgent,
    int timeoutMs,
    std::string* outBody,
    HANDLE outFile,
    int& outStatusCode,
    std::string& outError) {
    const std::wstring wUrl = ToWideUtf8(url);
    const std::wstring wUa = ToWideUtf8(userAgent);
    if (wUrl.empty()) {
        outError = "Empty URL";
        return false;
    }

    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[2048]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(hostBuf));
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(pathBuf));

    if (!WinHttpCrackUrl(wUrl.c_str(), 0, 0, &uc)) {
        outError = "WinHttpCrackUrl failed";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(
        wUa.empty() ? L"TPFanCtrl3/3.1.0" : wUa.c_str(),
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession) {
        outError = "WinHttpOpen failed";
        return false;
    }

    WinHttpSetTimeouts(hSession, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        outError = "WinHttpConnect failed";
        return false;
    }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, L"GET", pathBuf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = "WinHttpOpenRequest failed";
        return false;
    }

    DWORD disableCookies = WINHTTP_DISABLE_COOKIES;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_DISABLE_FEATURE, &disableCookies, sizeof(disableCookies));
    const wchar_t* headers = L"Accept: application/vnd.github+json\r\n";

    BOOL sent = WinHttpSendRequest(
        hRequest, headers, static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (sent) {
        sent = WinHttpReceiveResponse(hRequest, nullptr);
    }
    if (!sent) {
        outError = "WinHTTP network error (" + std::to_string(GetLastError()) + ")";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    WinHttpQueryHeaders(
        hRequest,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,
        &status,
        &statusSize,
        WINHTTP_NO_HEADER_INDEX);
    outStatusCode = static_cast<int>(status);

    if (outStatusCode < 200 || outStatusCode >= 300) {
        outError = "HTTP status " + std::to_string(outStatusCode);
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    std::vector<char> chunk(16384);
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
            outError = "WinHttpQueryDataAvailable failed";
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return false;
        }
        if (avail == 0) break;

        DWORD toRead = std::min<DWORD>(avail, static_cast<DWORD>(chunk.size()));
        DWORD bytesRead = 0;
        if (!WinHttpReadData(hRequest, chunk.data(), toRead, &bytesRead)) {
            outError = "WinHttpReadData failed";
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            return false;
        }
        if (bytesRead == 0) break;

        if (outBody) {
            outBody->append(chunk.data(), bytesRead);
            if (outBody->size() > 2U * 1024U * 1024U) {
                outError = "HTTP response exceeded 2 MiB limit";
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                WinHttpCloseHandle(hSession);
                return false;
            }
        }
        if (outFile != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            if (!WriteFile(outFile, chunk.data(), bytesRead, &written, nullptr) || written != bytesRead) {
                outError = "WriteFile failed during download";
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                WinHttpCloseHandle(hSession);
                return false;
            }
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return true;
}
#endif

} // namespace

HttpResponse HttpGetUtf8(
    const std::string& url,
    const std::string& userAgent,
    int timeoutMs) {
    HttpResponse resp;
#ifdef _WIN32
    resp.ok = PerformWinHttpGet(url, userAgent, timeoutMs, &resp.body, INVALID_HANDLE_VALUE, resp.statusCode, resp.error);
#else
    (void)url;
    (void)userAgent;
    (void)timeoutMs;
    resp.error = "WinHTTP requires Windows";
#endif
    return resp;
}

bool HttpDownloadToFile(
    const std::string& url,
    const std::string& userAgent,
    const std::string& filePath,
    int timeoutMs,
    std::string& outError) {
#ifdef _WIN32
    const std::wstring wPath = ToWideUtf8(filePath);
    HANDLE hFile = CreateFileW(wPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        outError = "Cannot create destination file";
        return false;
    }
    int status = 0;
    const bool ok = PerformWinHttpGet(url, userAgent, timeoutMs, nullptr, hFile, status, outError);
    CloseHandle(hFile);
    if (!ok) {
        DeleteFileW(wPath.c_str());
    }
    return ok;
#else
    (void)url;
    (void)userAgent;
    (void)filePath;
    (void)timeoutMs;
    outError = "WinHTTP requires Windows";
    return false;
#endif
}

bool ComputeFileSha256Hex(
    const std::string& filePath,
    std::string& outHex,
    std::string& outError) {
    outHex.clear();
#ifdef _WIN32
    const std::wstring wPath = ToWideUtf8(filePath);
    HANDLE hFile = CreateFileW(wPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        outError = "Failed to open file for SHA-256 verification";
        return false;
    }

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
        CloseHandle(hFile);
        outError = "BCryptOpenAlgorithmProvider failed";
        return false;
    }

    DWORD hashLen = 0, cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen), &cbData, 0);
    if (hashLen != 32 || BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        CloseHandle(hFile);
        outError = "BCryptCreateHash failed";
        return false;
    }

    std::vector<unsigned char> buf(32768);
    DWORD bytesRead = 0;
    bool readErr = false;
    while (ReadFile(hFile, buf.data(), static_cast<DWORD>(buf.size()), &bytesRead, nullptr)) {
        if (bytesRead == 0) break;
        if (BCryptHashData(hHash, buf.data(), bytesRead, 0) < 0) {
            readErr = true;
            break;
        }
    }
    CloseHandle(hFile);

    std::vector<unsigned char> digest(32);
    if (readErr || BCryptFinishHash(hHash, digest.data(), 32, 0) < 0) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        outError = "SHA-256 hash failed";
        return false;
    }

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    static constexpr char kHex[] = "0123456789abcdef";
    outHex.reserve(64);
    for (unsigned char b : digest) {
        outHex.push_back(kHex[(b >> 4) & 0x0F]);
        outHex.push_back(kHex[b & 0x0F]);
    }
    return true;
#else
    (void)filePath;
    outError = "CNG SHA-256 requires Windows";
    return false;
#endif
}

bool VerifyFileAuthenticode(
    const std::string& filePath,
    std::string& outDetail) {
#ifdef _WIN32
    const std::wstring wPath = ToWideUtf8(filePath);
    WINTRUST_FILE_INFO fileData{};
    fileData.cbStruct = sizeof(fileData);
    fileData.pcwszFilePath = wPath.c_str();

    WINTRUST_DATA winTrustData{};
    winTrustData.cbStruct = sizeof(winTrustData);
    winTrustData.dwUIChoice = WTD_UI_NONE;
    winTrustData.fdwRevocationChecks = WTD_REVOKE_NONE;
    winTrustData.dwUnionChoice = WTD_CHOICE_FILE;
    winTrustData.pFile = &fileData;
    winTrustData.dwStateAction = WTD_STATEACTION_VERIFY;
    winTrustData.dwProvFlags = WTD_SAFER_FLAG | WTD_CACHE_ONLY_URL_RETRIEVAL;

    GUID policyGuid = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG status = WinVerifyTrust(nullptr, &policyGuid, &winTrustData);

    winTrustData.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &policyGuid, &winTrustData);

    if (status == ERROR_SUCCESS) {
        outDetail = "Authenticode signature valid";
        return true;
    }
    char err[64];
    std::snprintf(err, sizeof(err), "Unsigned or untrusted (0x%08lX)", static_cast<unsigned long>(status));
    outDetail = err;
    return false;
#else
    (void)filePath;
    outDetail = "WinVerifyTrust requires Windows";
    return false;
#endif
}

} // namespace tpfan
