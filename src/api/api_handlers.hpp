#ifndef API_HANDLERS_HPP
#define API_HANDLERS_HPP

#include "http_router.hpp"
#include "recording/recording_manager.hpp"
#include <nlohmann/json.hpp>
#include <boost/beast/http.hpp>
#include <memory>
#include <fstream>

namespace http = boost::beast::http;
using json = nlohmann::json;

/**
 * @brief Base class for API request handlers
 */
class ApiHandler : public RequestHandler {
protected:
    /**
     * @brief Create JSON response
     * @param status HTTP status
     * @param json_data JSON data
     * @return HTTP response
     */
    http::response<http::string_body> createJsonResponse(
        http::status status, const json& json_data);

    /**
     * @brief Create file response for streaming (DEPRECATED - loads file into memory)
     * @param filepath Path to file
     * @param content_type MIME type
     * @return HTTP response
     * @deprecated Use createFileStreamResponse for efficient file streaming
     */
    http::response<http::string_body> createFileResponse(
        const std::string& filepath, const std::string& content_type);

    /**
     * @brief Create file streaming response using http::file_body
     *
     * This method efficiently streams files without loading them into memory.
     * Ideal for large video files and other binary content.
     *
     * @param filepath Path to file
     * @param content_type MIME type
     * @return HTTP response with file_body for efficient streaming
     */
    http::response<http::file_body> createFileStreamResponse(
        const std::string& filepath, const std::string& content_type);

    /**
     * @brief Create binary response
     * @param data Binary data
     * @param content_type MIME type
     * @return HTTP response
     */
    http::response<http::string_body> createBinaryResponse(
        const std::vector<uint8_t>& data, const std::string& content_type);

    /**
     * @brief Parse query parameters from URL
     * @param target Request target (URL)
     * @return Map of query parameters
     */
    std::map<std::string, std::string> parseQueryParams(const std::string& target);

    /**
     * @brief Convert RecordingInfo to JSON
     * @param info Recording information
     * @return JSON object
     */
    json recordingToJson(const RecordingInfo& info);

    /**
     * @brief Convert timestamp to ISO 8601 string
     * @param time_point Time point to convert
     * @return ISO 8601 formatted string
     */
    std::string timeToIso8601(const std::chrono::system_clock::time_point& time_point);
};

/**
 * @brief Handler for GET /api/recordings
 *
 * Returns list of recordings with pagination and sorting support
 */
class RecordingsListHandler : public ApiHandler {
public:
    explicit RecordingsListHandler(std::shared_ptr<RecordingManager> manager);

    HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params) override;

private:
    std::shared_ptr<RecordingManager> recording_manager_;
};

/**
 * @brief Handler for GET /api/recordings/{id}/info
 *
 * Returns detailed information about specific recording
 */
class RecordingInfoHandler : public ApiHandler {
public:
    explicit RecordingInfoHandler(std::shared_ptr<RecordingManager> manager);

    HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params) override;

private:
    std::shared_ptr<RecordingManager> recording_manager_;
};

/**
 * @brief Handler for GET /api/recordings/{id}
 *
 * Streams video file to client
 */
class RecordingStreamHandler : public ApiHandler {
public:
    explicit RecordingStreamHandler(std::shared_ptr<RecordingManager> manager);

    HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params) override;

private:
    std::shared_ptr<RecordingManager> recording_manager_;
};

/**
 * @brief Handler for DELETE /api/recordings/{id}
 *
 * Deletes specified recording
 */
class RecordingDeleteHandler : public ApiHandler {
public:
    explicit RecordingDeleteHandler(std::shared_ptr<RecordingManager> manager);

    HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params) override;

private:
    std::shared_ptr<RecordingManager> recording_manager_;
};

/**
 * @brief Handler for GET /api/recordings/{id}/thumbnail
 *
 * Returns thumbnail image for recording
 */
class RecordingThumbnailHandler : public ApiHandler {
public:
    explicit RecordingThumbnailHandler(std::shared_ptr<RecordingManager> manager);

    HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params) override;

private:
    std::shared_ptr<RecordingManager> recording_manager_;
};

/**
 * @brief Handler for GET /api/status
 *
 * Returns server status information
 */
class StatusHandler : public ApiHandler {
public:
    explicit StatusHandler(std::shared_ptr<RecordingManager> manager);

    HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params) override;

private:
    std::shared_ptr<RecordingManager> recording_manager_;
    std::chrono::steady_clock::time_point start_time_;
};

#endif // API_HANDLERS_HPP
