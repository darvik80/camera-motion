#include "logging.hpp"
#include <boost/log/core.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/sinks/text_file_backend.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include <boost/log/utility/setup/file.hpp>
#include <boost/log/utility/setup/console.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#include <boost/log/support/date_time.hpp>
#include <boost/phoenix.hpp>
#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>
#include <iostream>
#include <sstream>

namespace logging = boost::log;
namespace sinks = boost::log::sinks;
namespace keywords = boost::log::keywords;
namespace expr = boost::log::expressions;

// ANSI color codes
namespace {
    const char* COLOR_RESET = "\033[0m";
    const char* COLOR_GRAY = "\033[90m";
    const char* COLOR_BLUE = "\033[34m";
    const char* COLOR_GREEN = "\033[32m";
    const char* COLOR_YELLOW = "\033[33m";
    const char* COLOR_RED = "\033[31m";
    const char* COLOR_RED_BOLD = "\033[1;31m";
}

// Custom formatter for colored severity
void colored_severity_formatter(logging::record_view const& rec, logging::formatting_ostream& strm) {
    auto severity = rec[logging::trivial::severity];
    if (severity) {
        switch (severity.get()) {
            case logging::trivial::trace:
                strm << COLOR_GRAY << "trace" << COLOR_RESET;
                break;
            case logging::trivial::debug:
                strm << COLOR_BLUE << "debug" << COLOR_RESET;
                break;
            case logging::trivial::info:
                strm << COLOR_GREEN << "info" << COLOR_RESET;
                break;
            case logging::trivial::warning:
                strm << COLOR_YELLOW << "warning" << COLOR_RESET;
                break;
            case logging::trivial::error:
                strm << COLOR_RED << "error" << COLOR_RESET;
                break;
            case logging::trivial::fatal:
                strm << COLOR_RED_BOLD << "fatal" << COLOR_RESET;
                break;
        }
    }
}

void Logger::init(bool log_to_console, bool log_to_file, const std::string& log_file_path) {
    // Add common attributes (timestamp, thread ID, etc.)
    logging::add_common_attributes();

    // Console sink with colored output
    if (log_to_console) {
        typedef sinks::synchronous_sink<sinks::text_ostream_backend> text_sink;
        boost::shared_ptr<text_sink> console_sink = boost::make_shared<text_sink>();

        // Add console stream
        console_sink->locked_backend()->add_stream(
            boost::shared_ptr<std::ostream>(&std::cout, boost::null_deleter())
        );

        // Set colored format for console
        console_sink->set_formatter(
            [](logging::record_view const& rec, logging::formatting_ostream& strm) {
                // Timestamp in gray
                strm << COLOR_GRAY << "["
                     << expr::format_date_time<boost::posix_time::ptime>("TimeStamp", "%Y-%m-%d %H:%M:%S")(rec)
                     << "] " << COLOR_RESET;

                // Colored severity
                strm << "[";
                colored_severity_formatter(rec, strm);
                strm << "] ";

                // Message
                strm << rec[expr::smessage];
            }
        );

        // Set minimum severity level for console
        console_sink->set_filter(
            logging::trivial::severity >= logging::trivial::info
        );

        // Add sink to the logging core
        logging::core::get()->add_sink(console_sink);
    }

    // File sink
    if (log_to_file) {
        auto file_sink = logging::add_file_log(
            keywords::file_name = log_file_path,
            keywords::rotation_size = 10 * 1024 * 1024, // 10 MB
            keywords::time_based_rotation = sinks::file::rotation_at_time_point(0, 0, 0), // Daily rotation
            keywords::format = (
                expr::stream
                    << "[" << expr::format_date_time<boost::posix_time::ptime>("TimeStamp", "%Y-%m-%d %H:%M:%S.%f")
                    << "] [" << logging::trivial::severity
                    << "] [" << expr::attr<boost::log::attributes::current_thread_id::value_type>("ThreadID")
                    << "] " << expr::smessage
            ),
            keywords::auto_flush = true
        );

        // Set minimum severity level for file (log everything)
        file_sink->set_filter(
            logging::trivial::severity >= logging::trivial::trace
        );
    }
}
