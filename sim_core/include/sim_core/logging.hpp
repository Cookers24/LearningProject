#pragma once

#include <fstream>
#include <mutex>
#include <string>

namespace sim {

enum class LogLevel { DEBUG = 0, INFO = 1, WARN = 2, ERROR = 3 };

LogLevel parseLogLevel(const std::string& s, LogLevel default_level = LogLevel::INFO);

class Logger {
public:
    Logger(const std::string& filename, LogLevel min_level = LogLevel::DEBUG);
    ~Logger();

    Logger(const Logger&)            = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&)                 = delete;
    Logger& operator=(Logger&&)      = delete;

    void log(LogLevel level, const std::string& message);

    void debug(const std::string& msg);
    void info (const std::string& msg);
    void warn (const std::string& msg);
    void error(const std::string& msg);

    LogLevel level() const { return min_level_; }

private:
    std::ofstream file_;
    LogLevel      min_level_;
    std::mutex    mutex_;

    static std::string levelToString(LogLevel level);
    static std::string timestamp();
};

} // namespace sim