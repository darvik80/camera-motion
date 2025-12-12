#ifndef HTTP_CLIENT_HANDLER_HPP
#define HTTP_CLIENT_HANDLER_HPP

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <memory>
#include <string>
#include <functional>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = net::ip::tcp;

// Forward declarations
class HttpRouter;
class RecordingManager;

/**
 * @brief Handles HTTP protocol parsing and routing
 * 
 * Responsibilities:
 * - Parse HTTP requests
 * - Route requests to appropriate handlers
 * - Send HTTP responses
 */
class HttpClientHandler {
public:
    using StreamCallback = std::function<void(const std::string& camera_id)>;
    using ErrorCallback = std::function<void(beast::error_code, const char*)>;

    /**
     * @brief Constructor
     * @param socket TCP socket reference
     * @param buffer Beast flat buffer reference
     * @param router HTTP router for API requests
     * @param recording_manager Recording manager for API
     */
    HttpClientHandler(
        tcp::socket& socket,
        beast::flat_buffer& buffer,
        std::shared_ptr<HttpRouter> router,
        std::shared_ptr<RecordingManager> recording_manager
    );

    /**
     * @brief Start reading and processing HTTP request
     * @param stream_callback Callback when stream request is detected
     * @param error_callback Callback on error
     */
    void handleRequest(
        StreamCallback stream_callback,
        ErrorCallback error_callback
    );

    /**
     * @brief Send HTTP not found response
     */
    void sendNotFound(unsigned int version);

    /**
     * @brief Send HTTP error response
     * @param status HTTP status code
     * @param message Error message
     * @param version HTTP version
     */
    void sendError(
        http::status status,
        const std::string& message,
        unsigned int version
    );

private:
    tcp::socket& socket_;
    beast::flat_buffer& buffer_;
    std::shared_ptr<HttpRouter> router_;
    std::shared_ptr<RecordingManager> recording_manager_;

    /**
     * @brief Handle API request
     */
    void handleApiRequest(
        const http::request<http::string_body>& req,
        ErrorCallback error_callback
    );

    /**
     * @brief Handle streaming request
     */
    void handleStreamRequest(
        const std::string& target,
        StreamCallback stream_callback
    );
};

#endif // HTTP_CLIENT_HANDLER_HPP
