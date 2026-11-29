#include "UpdateCheck.hpp"
#include "HttpClient.hpp"
#include "Types.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>

namespace tpfan {

namespace {

std::string LowerStr(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

struct SemverParts {
    std::array<int, 3> nums{0, 0, 0};
    std::string prerelease;
    bool valid = false;
};

SemverParts ParseSemver(const std::string& raw) {
    SemverParts out;
    size_t i = 0;
    while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
    if (i < raw.size() && (raw[i] == 'v' || raw[i] == 'V')) ++i;
    if (i >= raw.size()) return out;

    const size_t plusPos = raw.find('+', i);
    const std::string coreAndPre = raw.substr(i, plusPos == std::string::npos ? std::string::npos : (plusPos - i));
    const size_t dashPos = coreAndPre.find('-');
    const std::string core = (dashPos == std::string::npos) ? coreAndPre : coreAndPre.substr(0, dashPos);
    if (dashPos != std::string::npos) {
        out.prerelease = LowerStr(coreAndPre.substr(dashPos + 1));
    }

    std::stringstream ss(core);
    std::string seg;
    int idx = 0;
    while (std::getline(ss, seg, '.') && idx < 3) {
        if (seg.empty()) return out;
        int val = 0;
        for (char c : seg) {
            if (!std::isdigit(static_cast<unsigned char>(c))) return out;
            val = val * 10 + (c - '0');
        }
        out.nums[static_cast<size_t>(idx++)] = val;
    }
    out.valid = (idx > 0);
    return out;
}

bool SkipWs(const std::string& j, size_t& pos) {
    while (pos < j.size() && std::isspace(static_cast<unsigned char>(j[pos]))) ++pos;
    return pos < j.size();
}

bool ReadJsonString(const std::string& j, size_t& pos, std::string& out) {
    out.clear();
    if (!SkipWs(j, pos) || j[pos] != '"') return false;
    ++pos;
    while (pos < j.size()) {
        const char c = j[pos++];
        if (c == '"') return true;
        if (c == '\\' && pos < j.size()) {
            const char esc = j[pos++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: out.push_back(esc); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

// Skips any JSON value starting at pos, returning pos immediately after it.
void SkipJsonValue(const std::string& j, size_t& pos) {
    if (!SkipWs(j, pos)) return;
    const char c = j[pos];
    if (c == '"') {
        std::string dummy;
        ReadJsonString(j, pos, dummy);
        return;
    }
    if (c == '{' || c == '[') {
        const char openCh = c;
        const char closeCh = (c == '{') ? '}' : ']';
        int depth = 0;
        while (pos < j.size()) {
            if (j[pos] == '"') {
                std::string dummy;
                ReadJsonString(j, pos, dummy);
                continue;
            }
            if (j[pos] == openCh) ++depth;
            else if (j[pos] == closeCh) {
                --depth;
                ++pos;
                if (depth == 0) return;
                continue;
            }
            ++pos;
        }
        return;
    }
    while (pos < j.size() && j[pos] != ',' && j[pos] != '}' && j[pos] != ']') {
        ++pos;
    }
}

bool ContainsCaseInsensitive(const std::string& hay, const std::string& needle) {
    return LowerStr(hay).contains(LowerStr(needle));
}

} // namespace

int CompareSemver(const std::string& a, const std::string& b) {
    const SemverParts pa = ParseSemver(a);
    const SemverParts pb = ParseSemver(b);
    for (size_t i = 0; i < 3; ++i) {
        if (pa.nums[i] < pb.nums[i]) return -1;
        if (pa.nums[i] > pb.nums[i]) return 1;
    }
    if (pa.prerelease.empty() && pb.prerelease.empty()) return 0;
    if (pa.prerelease.empty()) return 1;  // 3.1.0 > 3.1.0-rc1
    if (pb.prerelease.empty()) return -1;
    if (pa.prerelease < pb.prerelease) return -1;
    if (pa.prerelease > pb.prerelease) return 1;
    return 0;
}

ReleaseInfo ParseReleaseJson(const std::string& jsonText, bool preferArm64) {
    ReleaseInfo info;
    size_t pos = 0;
    if (!SkipWs(jsonText, pos) || jsonText[pos] != '{') {
        return info;
    }
    ++pos;

    while (SkipWs(jsonText, pos)) {
        if (jsonText[pos] == '}') break;
        if (jsonText[pos] == ',') {
            ++pos;
            continue;
        }

        std::string key;
        if (!ReadJsonString(jsonText, pos, key)) break;
        if (!SkipWs(jsonText, pos) || jsonText[pos] != ':') break;
        ++pos;
        if (!SkipWs(jsonText, pos)) break;

        if (key == "tag_name" && jsonText[pos] == '"') {
            ReadJsonString(jsonText, pos, info.tagName);
            info.version = info.tagName;
            if (!info.version.empty() && (info.version[0] == 'v' || info.version[0] == 'V')) {
                info.version.erase(0, 1);
            }
        } else if (key == "html_url" && jsonText[pos] == '"') {
            ReadJsonString(jsonText, pos, info.htmlUrl);
        } else if (key == "body" && jsonText[pos] == '"') {
            std::string fullBody;
            ReadJsonString(jsonText, pos, fullBody);
            info.bodyExcerpt = fullBody.size() > 600 ? (fullBody.substr(0, 597) + "...") : fullBody;
        } else if (key == "assets" && jsonText[pos] == '[') {
            ++pos;
            while (SkipWs(jsonText, pos)) {
                if (jsonText[pos] == ']') {
                    ++pos;
                    break;
                }
                if (jsonText[pos] == ',') {
                    ++pos;
                    continue;
                }
                if (jsonText[pos] != '{') {
                    SkipJsonValue(jsonText, pos);
                    continue;
                }
                ++pos;
                ReleaseAssetInfo asset;
                while (SkipWs(jsonText, pos)) {
                    if (jsonText[pos] == '}') {
                        ++pos;
                        break;
                    }
                    if (jsonText[pos] == ',') {
                        ++pos;
                        continue;
                    }
                    std::string ak;
                    if (!ReadJsonString(jsonText, pos, ak)) break;
                    if (!SkipWs(jsonText, pos) || jsonText[pos] != ':') break;
                    ++pos;
                    if (!SkipWs(jsonText, pos)) break;
                    if (ak == "name" && jsonText[pos] == '"') {
                        ReadJsonString(jsonText, pos, asset.name);
                    } else if (ak == "browser_download_url" && jsonText[pos] == '"') {
                        ReadJsonString(jsonText, pos, asset.downloadUrl);
                    } else {
                        SkipJsonValue(jsonText, pos);
                    }
                }
                if (!asset.name.empty() && !asset.downloadUrl.empty()) {
                    info.assets.push_back(asset);
                }
            }
        } else {
            SkipJsonValue(jsonText, pos);
        }
    }

    // Asset priority: setup.exe -> .zip -> standalone .exe; prefer host arch (arm64 vs x64) + SHA256SUMS.txt
    int bestScore = -1;
    for (const auto& asset : info.assets) {
        const std::string lower = LowerStr(asset.name);
        if (lower == "sha256sums.txt") {
            info.checksumsUrl = asset.downloadUrl;
            continue;
        }
        int baseScore = -1;
        if (ContainsCaseInsensitive(lower, "setup") && lower.ends_with(".exe")) {
            baseScore = 30;
        } else if (lower.ends_with(".zip")) {
            baseScore = 20;
        } else if (lower.ends_with(".exe")) {
            baseScore = 10;
        }
        if (baseScore < 0) continue;

        const bool isArmAsset = ContainsCaseInsensitive(lower, "arm64") || ContainsCaseInsensitive(lower, "aarch64");
        const int archBonus = (isArmAsset == preferArm64) ? 5 : 0;
        const int score = baseScore + archBonus;
        if (score > bestScore) {
            bestScore = score;
            info.preferredAssetName = asset.name;
            info.preferredAssetUrl = asset.downloadUrl;
        }
    }

    info.valid = !info.tagName.empty();
    return info;
}

std::vector<std::pair<std::string, std::string>> ParseSha256Sums(const std::string& sumsText) {
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream ss(sumsText);
    std::string line;
    while (std::getline(ss, line)) {
        while (!line.empty() && (line.back() == '\r' || std::isspace(static_cast<unsigned char>(line.back())))) {
            line.pop_back();
        }
        size_t i = 0;
        while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (line.size() - i < 66) continue;

        const std::string hash = LowerStr(line.substr(i, 64));
        bool isHex = true;
        for (char c : hash) {
            if (!std::isxdigit(static_cast<unsigned char>(c))) {
                isHex = false;
                break;
            }
        }
        if (!isHex) continue;

        size_t j = i + 64;
        while (j < line.size() && (std::isspace(static_cast<unsigned char>(line[j])) || line[j] == '*')) {
            ++j;
        }
        if (j >= line.size()) continue;
        std::string fname = line.substr(j);
        const size_t slash = fname.find_last_of("/\\");
        if (slash != std::string::npos) {
            fname = fname.substr(slash + 1);
        }
        if (!fname.empty()) {
            out.emplace_back(std::move(fname), std::move(hash));
        }
    }
    return out;
}

std::string FindExpectedSha256(const std::string& sumsText, const std::string& assetName) {
    const std::string target = LowerStr(assetName);
    for (const auto& [name, hash] : ParseSha256Sums(sumsText)) {
        if (LowerStr(name) == target) {
            return hash;
        }
    }
    return {};
}

bool VerifySha256Match(const std::string& expectedHex, const std::string& actualHex) {
    if (expectedHex.size() != 64 || actualHex.size() != 64) return false;
    return LowerStr(expectedHex) == LowerStr(actualHex);
}

bool FetchLatestRelease(
    const std::string& currentVersion,
    ReleaseInfo& outInfo,
    std::string& outError) {
    const std::string ua = "TPFanCtrl3/" + (currentVersion.empty() ? std::string(kAppVersion) : currentVersion);
    const HttpResponse resp = HttpGetUtf8(
        "https://api.github.com/repos/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/latest",
        ua,
        8000);
    if (!resp.ok) {
        outError = resp.error.empty() ? "Update check request failed" : resp.error;
        return false;
    }

    outInfo = ParseReleaseJson(resp.body);
    if (!outInfo.valid) {
        outError = "Release JSON response missing tag_name";
        return false;
    }

    if (!outInfo.checksumsUrl.empty() && !outInfo.preferredAssetName.empty()) {
        const HttpResponse sumsResp = HttpGetUtf8(outInfo.checksumsUrl, ua, 8000);
        if (sumsResp.ok) {
            outInfo.expectedSha256 = FindExpectedSha256(sumsResp.body, outInfo.preferredAssetName);
        }
    }
    return true;
}

bool DownloadAndVerifyReleaseAsset(
    const ReleaseInfo& info,
    const std::string& currentVersion,
    const std::string& destPath,
    bool& outAuthenticodeValid,
    std::string& outStatus) {
    outAuthenticodeValid = false;
    if (info.preferredAssetUrl.empty()) {
        outStatus = "No downloadable release asset listed";
        return false;
    }
    const std::string ua = "TPFanCtrl3/" + (currentVersion.empty() ? std::string(kAppVersion) : currentVersion);
    std::string err;
    if (!HttpDownloadToFile(info.preferredAssetUrl, ua, destPath, 15000, err)) {
        outStatus = "Download failed: " + err;
        return false;
    }

    if (!info.expectedSha256.empty()) {
        std::string actualHex;
        if (!ComputeFileSha256Hex(destPath, actualHex, err)) {
            outStatus = "SHA-256 verification error: " + err;
            return false;
        }
        if (!VerifySha256Match(info.expectedSha256, actualHex)) {
            outStatus = "checksum mismatch (expected " + info.expectedSha256.substr(0, 12) +
                        "..., got " + actualHex.substr(0, 12) + "...)";
            return false;
        }
    }

    std::string authDetail;
    outAuthenticodeValid = VerifyFileAuthenticode(destPath, authDetail);
    outStatus = info.expectedSha256.empty()
        ? ("Downloaded (" + authDetail + "; no SHA256SUMS.txt)")
        : ("SHA-256 verified (" + authDetail + ")");
    return true;
}

} // namespace tpfan
