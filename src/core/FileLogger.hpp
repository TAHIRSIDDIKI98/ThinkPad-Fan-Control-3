#pragma once

#include <cstddef>
#include <mutex>
#include <string>
#include <vector>

namespace tpfan {

class FileLogger {
public:
    explicit FileLogger(
        std::string directory,
        size_t maxLogBytes = 1024 * 1024);

    void SetDirectory(const std::string& directory);
    void SetDebugMode(bool enabled);
    bool DebugMode() const { return debugMode_; }

    void AppendLogLines(const std::vector<std::string>& lines, bool logToFile);
    void AppendDebugLine(const std::string& timestampStr, const std::string& line);
    void AppendCsvRows(const std::vector<std::string>& rows, bool logToCsv, bool fahrenheit);
    void AppendFrameBudgetLogs(const std::vector<std::string>& lines);

    std::string LogFilePath() const;
    std::string CsvFilePath() const;
    std::string FrameBudgetLogPath() const;

private:
    void RotateIfOversized(const std::string& path);

    std::string dir_;
    size_t maxLogBytes_ = 1024 * 1024;
    bool debugMode_ = false;
    mutable std::mutex mtx_;
};

} // namespace tpfan
