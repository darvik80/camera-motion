#ifndef LOGGING_HPP
#define LOGGING_HPP

#include <boost/log/trivial.hpp>
#include <boost/log/sources/severity_logger.hpp>
#include <boost/log/sources/record_ostream.hpp>
#include <string>
#include <sstream>

/**
 * @brief Logging utility based on Boost.Log
 * 
 * Provides centralized logging with severity levels:
 * - trace: Detailed debug information
 * - debug: Debug information
 * - info: Informational messages
 * - warning: Warning messages
 * - error: Error messages
 * - fatal: Fatal error messages
 */
class Logger {
public:
    /**
     * @brief Initialize the logging system
     * @param log_to_console Enable console output (default: true)
     * @param log_to_file Enable file output (default: false)
     * @param log_file_path Path to log file (if file logging enabled)
     */
    static void init(bool log_to_console = true, 
                    bool log_to_file = false, 
                    const std::string& log_file_path = "motion.log");

    /**
     * @brief Log a trace message
     */
    template<typename... Args>
    static void trace(Args&&... args) {
        BOOST_LOG_TRIVIAL(trace) << format(std::forward<Args>(args)...);
    }

    /**
     * @brief Log a debug message
     */
    template<typename... Args>
    static void debug(Args&&... args) {
        BOOST_LOG_TRIVIAL(debug) << format(std::forward<Args>(args)...);
    }

    /**
     * @brief Log an info message
     */
    template<typename... Args>
    static void info(Args&&... args) {
        BOOST_LOG_TRIVIAL(info) << format(std::forward<Args>(args)...);
    }

    /**
     * @brief Log a warning message
     */
    template<typename... Args>
    static void warning(Args&&... args) {
        BOOST_LOG_TRIVIAL(warning) << format(std::forward<Args>(args)...);
    }

    /**
     * @brief Log an error message
     */
    template<typename... Args>
    static void error(Args&&... args) {
        BOOST_LOG_TRIVIAL(error) << format(std::forward<Args>(args)...);
    }

    /**
     * @brief Log a fatal error message
     */
    template<typename... Args>
    static void fatal(Args&&... args) {
        BOOST_LOG_TRIVIAL(fatal) << format(std::forward<Args>(args)...);
    }

private:
    /**
     * @brief Format variadic arguments into a string
     */
    template<typename T>
    static std::string format(T&& arg) {
        std::ostringstream oss;
        oss << std::forward<T>(arg);
        return oss.str();
    }

    template<typename T, typename... Args>
    static std::string format(T&& first, Args&&... args) {
        std::ostringstream oss;
        oss << std::forward<T>(first);
        ((oss << std::forward<Args>(args)), ...);
        return oss.str();
    }
};

// Convenience macros for logging
#define LOG_TRACE(...) Logger::trace(__VA_ARGS__)
#define LOG_DEBUG(...) Logger::debug(__VA_ARGS__)
#define LOG_INFO(...) Logger::info(__VA_ARGS__)
#define LOG_WARNING(...) Logger::warning(__VA_ARGS__)
#define LOG_ERROR(...) Logger::error(__VA_ARGS__)
#define LOG_FATAL(...) Logger::fatal(__VA_ARGS__)

#endif // LOGGING_HPP
