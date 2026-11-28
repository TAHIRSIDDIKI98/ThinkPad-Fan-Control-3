#include "FileLogger.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

namespace tpfan {

namespace fs = std::filesystem;

FileLogger::FileLogger(std::string directory, size_t maxLogBytes)
    : dir_(directory.empty() ? std::string(".") : std::move(directory)), maxLogBytes_(maxLogBytes) {}

void FileLogger::SetDirectory(const std::string& directory) {
    std::lock_guard<std::mutex> lock(mtx_);
    dir_ = directory.empty() ? "." : directory;
}

void FileLogger::SetDebugMode(bool enabled) {
    std::lock_guard<std::mutex> lock(mtx_);
    debugMode_ = enabled;
}

std::string FileLogger::LogFilePath() const {
    return (fs::path(dir_) / "TPFanControl.log").string();
}

std::string FileLogger::CsvFilePath() const {
    return (fs::path(dir_) / "TPFanControl_csv.txt").string();
}

std::string FileLogger::FrameBudgetLogPath() const {
    return (fs::path(dir_) / "TPFanCtrl3_frame_budget.log").string();
}

void FileLogger::RotateIfOversized(const std::string& path) {
    std::error_code ec;
    const auto sz = fs::file_size(path, ec);
    if (!ec && sz >= maxLogBytes_) {
        const std::string backup = path + ".bak";
        fs::remove(backup, ec);
        ec.clear();
        fs::rename(path, backup, ec);
        if (ec) {
            ec.clear();
            fs::copy_file(path, backup, fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                fs::resize_file(path, 0, ec);
            }
        }
    }
}

void FileLogger::AppendLogLines(const std::vector<std::string>& lines, bool logToFile) {
    if ((!logToFile && !debugMode_) || lines.empty()) return;
    std::lock_guard<std::mutex> lock(mtx_);
    const std::string path = LogFilePath();
    RotateIfOversized(path);
    std::ofstream ofs(path, std::ios::binary | std::ios::app);
    if (!ofs) return;
    for (const auto& line : lines) {
        ofs << line << "\r\n";
    }
}

void FileLogger::AppendDebugLine(const std::string& timestampStr, const std::string& line) {
    if (!debugMode_ || line.empty()) return;
    std::lock_guard<std::mutex> lock(mtx_);
    const std::string path = LogFilePath();
    RotateIfOversized(path);
    std::ofstream ofs(path, std::ios::binary | std::ios::app);
    if (!ofs) return;
    if (!timestampStr.empty()) {
        ofs << "[" << timestampStr << "] ";
    }
    ofs << "[DEBUG] " << line << "\r\n";
}

void FileLogger::AppendCsvRows(const std::vector<std::string>& rows, bool logToCsv, bool fahrenheit) {
    if (!logToCsv || rows.empty()) return;
    std::lock_guard<std::mutex> lock(mtx_);
    const std::string path = CsvFilePath();
    RotateIfOversized(path);
    std::error_code ec;
    const bool needsHeader = !fs::exists(path, ec) || fs::file_size(path, ec) == 0;
    std::ofstream ofs(path, std::ios::binary | std::ios::app);
    if (!ofs) return;
    if (needsHeader) {
        ofs << "Timestamp;s1;s2;s3;s4;s5;s6;s7;s8;s9;s10;s11;s12;RPM1/RPM2;Ctrl;Max"
            << (fahrenheit ? "F" : "C") << ";\r\n";
    }
    for (const auto& row : rows) {
        ofs << row << "\r\n";
    }
}

void FileLogger::AppendFrameBudgetLogs(const std::vector<std::string>& lines) {
    if (lines.empty()) return;
    std::lock_guard<std::mutex> lock(mtx_);
    const std::string path = FrameBudgetLogPath();
    RotateIfOversized(path);
    std::ofstream ofs(path, std::ios::binary | std::ios::app);
    if (!ofs) return;
    for (const auto& line : lines) {
        ofs << line << "\r\n";
    }
}

} // namespace tpfan
