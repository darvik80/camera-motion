#include "api_handlers.hpp"
#include "core/logging.hpp"
#include <sstream>
#include <iomanip>
#include <regex>
#include <filesystem>

using json = nlohmann::json;

// Base ApiHandler implementation

http::response<http::string_body> ApiHandler::createJsonResponse(
    http::status status, const json& json_data) {
    
    http::response<http::string_body> res{status, 11};
    res.set(http::field::content_type, "application/json");
    res.body() = json_data.dump();
    res.prepare_payload();
    return res;
}

http::response<http::string_body> ApiHandler::createFileResponse(
    const std::string& filepath, const std::string& content_type) {
    
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        json error_json = {
            {"success", false},
            {"error", "File not found"}
        };
        return createJsonResponse(http::status::not_found, error_json);
    }
    
    http::response<http::string_body> res{http::status::ok, 11};
    res.set(http::field::content_type, content_type);
    
    // Read file content
    std::ostringstream buffer;
    buffer << file.rdbuf();
    res.body() = buffer.str();
    res.prepare_payload();
    
    return res;
}

http::response<http::file_body> ApiHandler::createFileStreamResponse(
    const std::string& filepath, const std::string& content_type) {

    // Check if file exists and get its size using std::filesystem
    std::error_code fs_ec;
    if (!std::filesystem::exists(filepath, fs_ec)) {
        http::response<http::file_body> error_res{http::status::not_found, 11};
        error_res.set(http::field::content_type, "application/json");
        error_res.content_length(0);
        LOG_ERROR("File not found: ", filepath);
        return error_res;
    }

    // Get actual file size from filesystem
    auto file_size = std::filesystem::file_size(filepath, fs_ec);
    if (fs_ec) {
        http::response<http::file_body> error_res{http::status::internal_server_error, 11};
        error_res.set(http::field::content_type, "application/json");
        error_res.content_length(0);
        LOG_ERROR("Failed to get file size: ", filepath, " error: ", fs_ec.message());
        return error_res;
    }

    // Create response
    http::response<http::file_body> res{http::status::ok, 11};
    res.set(http::field::content_type, content_type);

    // Open file
    boost::beast::error_code ec;
    res.body().open(filepath.c_str(), boost::beast::file_mode::scan, ec);

    if (ec) {
        // File open failed - set appropriate error status
        res.result(http::status::not_found);
        // Note: We can't change the body type, so we'll send an empty file_body with error status
        res.set(http::field::content_type, "application/json");
        res.content_length(0);
        LOG_ERROR("Failed to open file: ", filepath, " error: ", ec.message());
        return res;
    }

    // Set content length from body size (what Beast actually sees)
    // This is more reliable than filesystem size
    auto body_size = res.body().size();
    res.content_length(body_size);

    LOG_INFO("Streaming file: ", filepath, " size: ", body_size, " bytes (filesystem: ", file_size, " bytes)");

    return res;
}

http::response<http::string_body> ApiHandler::createBinaryResponse(
    const std::vector<uint8_t>& data, const std::string& content_type) {

    if (data.empty()) {
        json error_json = {
            {"success", false},
            {"error", "No data available"}
        };
        return createJsonResponse(http::status::not_found, error_json);
    }

    http::response<http::string_body> res{http::status::ok, 11};
    res.set(http::field::content_type, content_type);
    res.body() = std::string(data.begin(), data.end());
    res.prepare_payload();

    return res;
}

std::map<std::string, std::string> ApiHandler::parseQueryParams(const std::string& target) {
    std::map<std::string, std::string> params;

    size_t query_pos = target.find('?');
    if (query_pos == std::string::npos) {
        return params;
    }

    std::string query = target.substr(query_pos + 1);
    std::regex param_regex(R"(([^&=]+)=([^&]*))");
    std::sregex_iterator iter(query.begin(), query.end(), param_regex);
    std::sregex_iterator end;

    for (auto it = iter; it != end; ++it) {
        std::string key = it->str(1);
        std::string value = it->str(2);

        // URL decode (simplified)
        std::regex plus_regex(R"(\+)");
        value = std::regex_replace(value, plus_regex, " ");

        params[key] = value;
    }

    return params;
}

json ApiHandler::recordingToJson(const RecordingInfo& info) {
    return json{
        {"id", info.id},
        {"filename", info.filename},
        {"created_at", timeToIso8601(info.created_at)},
        {"size", info.size_bytes},
        {"duration", info.duration_seconds},
        {"resolution", {
            {"width", info.width},
            {"height", info.height}
        }},
        {"fps", info.fps},
        {"codec", info.codec}
    };
}

std::string ApiHandler::timeToIso8601(const std::chrono::system_clock::time_point& time_point) {
    auto time_t = std::chrono::system_clock::to_time_t(time_point);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        time_point.time_since_epoch()) % 1000;

    std::ostringstream oss;
    oss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count() << 'Z';

    return oss.str();
}

// RecordingsListHandler implementation

RecordingsListHandler::RecordingsListHandler(std::shared_ptr<RecordingManager> manager)
    : recording_manager_(manager) {}

HttpResponse RecordingsListHandler::handle(
    const http::request<http::string_body>& req,
    const std::map<std::string, std::string>& /* path_params */) {

    try {
        auto query_params = parseQueryParams(std::string(req.target()));

        RecordingQuery query;

        // Parse query parameters
        if (query_params.count("limit")) {
            query.limit = std::stoi(query_params["limit"]);
        }
        if (query_params.count("offset")) {
            query.offset = std::stoi(query_params["offset"]);
        }
        if (query_params.count("sort")) {
            query.sort = query_params["sort"];
        }
        if (query_params.count("order")) {
            query.order = query_params["order"];
        }

        auto recordings = recording_manager_->getRecordings(query);
        auto total_count = recording_manager_->getTotalCount();

        json recordings_json = json::array();
        for (const auto& recording : recordings) {
            recordings_json.push_back(recordingToJson(recording));
        }

        json response = {
            {"recordings", recordings_json},
            {"total", total_count},
            {"limit", query.limit},
            {"offset", query.offset}
        };

        return createJsonResponse(http::status::ok, response);

    } catch (const std::exception& e) {
        LOG_ERROR("Error in RecordingsListHandler: ", e.what());
        json error_json = {
            {"success", false},
            {"error", "Internal server error"}
        };
        return createJsonResponse(http::status::internal_server_error, error_json);
    }
}

// RecordingInfoHandler implementation

RecordingInfoHandler::RecordingInfoHandler(std::shared_ptr<RecordingManager> manager)
    : recording_manager_(manager) {}

HttpResponse RecordingInfoHandler::handle(
    const http::request<http::string_body>& /* req */,
    const std::map<std::string, std::string>& path_params) {

    try {
        auto it = path_params.find("id");
        if (it == path_params.end()) {
            json error_json = {
                {"success", false},
                {"error", "Missing recording ID"}
            };
            return createJsonResponse(http::status::bad_request, error_json);
        }

        std::string recording_id = it->second;
        auto recording = recording_manager_->getRecording(recording_id);

        if (!recording) {
            json error_json = {
                {"success", false},
                {"error", "Recording not found"}
            };
            return createJsonResponse(http::status::not_found, error_json);
        }

        return createJsonResponse(http::status::ok, recordingToJson(*recording));

    } catch (const std::exception& e) {
        LOG_ERROR("Error in RecordingInfoHandler: ", e.what());
        json error_json = {
            {"success", false},
            {"error", "Internal server error"}
        };
        return createJsonResponse(http::status::internal_server_error, error_json);
    }
}

// RecordingStreamHandler implementation

RecordingStreamHandler::RecordingStreamHandler(std::shared_ptr<RecordingManager> manager)
    : recording_manager_(manager) {}

HttpResponse RecordingStreamHandler::handle(
    const http::request<http::string_body>& /* req */,
    const std::map<std::string, std::string>& path_params) {

    try {
        auto it = path_params.find("id");
        if (it == path_params.end()) {
            json error_json = {
                {"success", false},
                {"error", "Missing recording ID"}
            };
            return createJsonResponse(http::status::bad_request, error_json);
        }

        std::string recording_id = it->second;
        std::string filepath = recording_manager_->getRecordingPath(recording_id);

        if (filepath.empty()) {
            json error_json = {
                {"success", false},
                {"error", "Recording not found"}
            };
            return createJsonResponse(http::status::not_found, error_json);
        }

        // Use file_body for efficient streaming of large video files
        return createFileStreamResponse(filepath, "video/mp4");

    } catch (const std::exception& e) {
        LOG_ERROR("Error in RecordingStreamHandler: ", e.what());
        json error_json = json::object();
        error_json["success"] = false;
        error_json["error"] = "Internal server error";
        return createJsonResponse(http::status::internal_server_error, error_json);
    }
}

// RecordingDeleteHandler implementation

RecordingDeleteHandler::RecordingDeleteHandler(std::shared_ptr<RecordingManager> manager)
    : recording_manager_(manager) {}

HttpResponse RecordingDeleteHandler::handle(
    const http::request<http::string_body>& /* req */,
    const std::map<std::string, std::string>& path_params) {

    try {
        auto it = path_params.find("id");
        if (it == path_params.end()) {
            json error_json = {
                {"success", false},
                {"error", "Missing recording ID"}
            };
            return createJsonResponse(http::status::bad_request, error_json);
        }

        std::string recording_id = it->second;

        if (!recording_manager_->recordingExists(recording_id)) {
            json error_json = {
                {"success", false},
                {"error", "Recording not found"}
            };
            return createJsonResponse(http::status::not_found, error_json);
        }

        bool success = recording_manager_->deleteRecording(recording_id);

        if (success) {
            json response = {
                {"success", true},
                {"message", "Recording deleted successfully"}
            };
            return createJsonResponse(http::status::ok, response);
        } else {
            json error_json = {
                {"success", false},
                {"error", "Failed to delete recording"}
            };
            return createJsonResponse(http::status::internal_server_error, error_json);
        }

    } catch (const std::exception& e) {
        LOG_ERROR("Error in RecordingDeleteHandler: ", e.what());
        json error_json = json::object();
        error_json["success"] = false;
        error_json["error"] = "Internal server error";
        return createJsonResponse(http::status::internal_server_error, error_json);
    }
}

// RecordingThumbnailHandler implementation

RecordingThumbnailHandler::RecordingThumbnailHandler(std::shared_ptr<RecordingManager> manager)
    : recording_manager_(manager) {}

HttpResponse RecordingThumbnailHandler::handle(
    const http::request<http::string_body>& req,
    const std::map<std::string, std::string>& path_params) {

    try {
        auto it = path_params.find("id");
        if (it == path_params.end()) {
            json error_json = {
                {"success", false},
                {"error", "Missing recording ID"}
            };
            return createJsonResponse(http::status::bad_request, error_json);
        }

        std::string recording_id = it->second;
        auto query_params = parseQueryParams(std::string(req.target()));

        // Parse optional parameters
        double time_seconds = 1.0;
        int width = 160;
        int height = 120;

        if (query_params.count("time")) {
            time_seconds = std::stod(query_params["time"]);
        }
        if (query_params.count("width")) {
            width = std::stoi(query_params["width"]);
        }
        if (query_params.count("height")) {
            height = std::stoi(query_params["height"]);
        }

        auto thumbnail_data = recording_manager_->generateThumbnail(
            recording_id, time_seconds, width, height);

        return createBinaryResponse(thumbnail_data, "image/jpeg");

    } catch (const std::exception& e) {
        LOG_ERROR("Error in RecordingThumbnailHandler: ", e.what());
        json error_json = {
            {"success", false},
            {"error", "Internal server error"}
        };
        return createJsonResponse(http::status::internal_server_error, error_json);
    }
}

// StatusHandler implementation

StatusHandler::StatusHandler(std::shared_ptr<RecordingManager> manager)
    : recording_manager_(manager), start_time_(std::chrono::steady_clock::now()) {}

HttpResponse StatusHandler::handle(
    const http::request<http::string_body>& /* req */,
    const std::map<std::string, std::string>& /* path_params */) {

    try {
        auto now = std::chrono::steady_clock::now();
        auto uptime_seconds = std::chrono::duration_cast<std::chrono::seconds>(
            now - start_time_).count();

        auto total_recordings = recording_manager_->getTotalCount();

        json response = {
            {"status", "running"},
            {"uptime_seconds", static_cast<int>(uptime_seconds)},
            {"total_recordings", static_cast<int>(total_recordings)},
            {"version", "1.0.0"},
            {"api_version", "v1"}
        };

        return createJsonResponse(http::status::ok, response);

    } catch (const std::exception& e) {
        LOG_ERROR("Error in StatusHandler: ", e.what());
        json error_json = {
            {"success", false},
            {"error", "Internal server error"}
        };
        return createJsonResponse(http::status::internal_server_error, error_json);
    }
}