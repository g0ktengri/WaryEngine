#ifndef LOGGER_H
#define LOGGER_H

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

enum class LogLevel {
    Info,
    Warn,
    Error
};

struct LogEntry {
    LogLevel level = LogLevel::Info;
    float timeSec = 0.0f;
    std::string message;
    std::string source = "Engine";
};

class Logger {
public:
    static constexpr std::size_t kMaxEntries = 500;

    static void Log(LogLevel level, const std::string& message, const std::string& source = "Engine") {
        auto& entries = Storage();
        if (entries.size() >= kMaxEntries) {
            const auto excess = static_cast<std::ptrdiff_t>(entries.size() - kMaxEntries + 1);
            entries.erase(entries.begin(), entries.begin() + excess);
        }
        entries.push_back(LogEntry{level, ElapsedSeconds(), message, source});
    }

    static void Info(const std::string& message, const std::string& source = "Engine") {
        Log(LogLevel::Info, message, source);
    }

    static void Warn(const std::string& message, const std::string& source = "Engine") {
        Log(LogLevel::Warn, message, source);
    }

    static void Error(const std::string& message, const std::string& source = "Engine") {
        Log(LogLevel::Error, message, source);
    }

    static const std::vector<LogEntry>& Entries() {
        return Storage();
    }

    static void Clear() {
        Storage().clear();
    }

private:
    static std::vector<LogEntry>& Storage() {
        static std::vector<LogEntry> entries;
        return entries;
    }

    static float ElapsedSeconds() {
        using Clock = std::chrono::steady_clock;
        static const Clock::time_point start = Clock::now();
        const auto now = Clock::now();
        return std::chrono::duration<float>(now - start).count();
    }
};

#endif
