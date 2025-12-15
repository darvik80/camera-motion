#include "http_client_handler.hpp"
#include "api/http_router.hpp"
#include "recording/recording_manager.hpp"
#include "core/logging.hpp"
#include <sstream>

HttpClientHandler::HttpClientHandler(
    tcp::socket& socket,
    beast::flat_buffer& buffer,
    std::shared_ptr<HttpRouter> router,
    std::shared_ptr<RecordingManager> recording_manager
) : socket_(socket),
    buffer_(buffer),
    router_(router),
    recording_manager_(recording_manager) {
}

void HttpClientHandler::handleRequest(
    StreamCallback stream_callback,
    ErrorCallback error_callback
) {
    // Create a request parser as shared_ptr to ensure proper lifetime
    auto req = std::make_shared<http::request<http::string_body>>();

    // Clear buffer before reading new request to prevent data contamination
    buffer_.consume(buffer_.size());

    // Read the HTTP request
    http::async_read(
        socket_,
        buffer_,
        *req,
        [this, req, stream_callback, error_callback]
        (beast::error_code ec, std::size_t bytes_transferred) {
            boost::ignore_unused(bytes_transferred);

            if (ec) {
                error_callback(ec, "read");
                return;
            }

            // Parse URL
            std::string target = std::string(req->target());

            // Split path and query string
            std::string path = target;
            std::string query;
            size_t query_pos = target.find('?');
            if (query_pos != std::string::npos) {
                path = target.substr(0, query_pos);
                query = target.substr(query_pos + 1);
            }

            // Check if this is an API request
            if (path.find("/api/") == 0) {
                handleApiRequest(*req, error_callback);
            } else if (path == "/" || path == "/stream") {
                // Parse camera parameter from query string
                std::string camera_id = "default";
                if (!query.empty()) {
                    // Simple query parameter parsing for "camera=xxx"
                    size_t camera_pos = query.find("camera=");
                    if (camera_pos != std::string::npos) {
                        size_t start = camera_pos + 7; // length of "camera="
                        size_t end = query.find('&', start);
                        if (end != std::string::npos) {
                            camera_id = query.substr(start, end - start);
                        } else {
                            camera_id = query.substr(start);
                        }
                        LOG_INFO("Client requested camera from query: ", camera_id);
                    }
                }
                stream_callback(camera_id);
            } else if (path.find("/stream/") == 0) {
                // Extract camera_id from path /stream/{camera_id}
                std::string camera_id = path.substr(8); // Skip "/stream/"
                LOG_INFO("Client requested camera from path: ", camera_id);
                stream_callback(camera_id);
            } else {
                // Send 404 for unknown paths
                sendNotFound(req->version());
            }
        }
    );
}

void HttpClientHandler::handleApiRequest(
    const http::request<http::string_body>& req,
    ErrorCallback error_callback
) {
    std::string target = std::string(req.target());
    
    if (router_) {
        try {
            LOG_INFO("Processing API request: ", target);
            auto response = router_->route(req);

            // Handle variant response (string_body or file_body) using std::visit
            std::visit([this, error_callback](auto&& res) {
                using ResponseType = std::decay_t<decltype(res)>;

                // Create shared_ptr for response to ensure proper lifetime
                auto res_ptr = std::make_shared<ResponseType>(std::move(res));

                // For file_body responses, we need to use a serializer
                if constexpr (std::is_same_v<ResponseType, http::response<http::file_body>>) {
                    // Create a serializer for file_body responses
                    auto serializer = std::make_shared<http::response_serializer<http::file_body>>(*res_ptr);

                    // Use async_write with serializer for file_body
                    http::async_write(
                        socket_,
                        *serializer,
                        [this, res_ptr, serializer, error_callback]
                        (beast::error_code ec, std::size_t bytes_transferred) {
                            if (ec) {
                                LOG_ERROR("File transfer error: ", ec.message(), " bytes transferred: ", bytes_transferred);
                                error_callback(ec, "write");
                                return;
                            }

                            LOG_INFO("File response sent successfully, bytes transferred: ", bytes_transferred);

                            // Note: Do NOT call socket_.shutdown() here!
                            // Client will determine end of file from Content-Length header.
                            // Immediate shutdown can interrupt data still in OS send buffer.
                        }
                    );
                } else {
                    // For string_body and other response types, use regular async_write
                    http::async_write(
                        socket_,
                        *res_ptr,
                        [res_ptr, error_callback]
                        (beast::error_code ec, std::size_t bytes_transferred) {
                            if (ec) {
                                error_callback(ec, "write");
                                return;
                            }
                            LOG_INFO("Response sent successfully, bytes transferred: ", bytes_transferred);
                        }
                    );
                }
            }, response);
        } catch (const std::exception& e) {
            LOG_ERROR("API request error for ", target, ": ", e.what());
            sendError(http::status::internal_server_error, "Internal server error", req.version());
        }
    } else {
        LOG_ERROR("Router is null, cannot handle API request: ", target);
        sendError(http::status::service_unavailable, "API service unavailable", req.version());
    }
}

void HttpClientHandler::sendNotFound(unsigned int version) {
    auto res = std::make_shared<http::response<http::string_body>>(
        http::status::not_found, version);
    res->set(http::field::server, "Motion MJPEG Server");
    res->set(http::field::content_type, "text/plain");
    res->body() = "Not Found";
    res->prepare_payload();

    http::async_write(
        socket_,
        *res,
        [res](beast::error_code ec, std::size_t) {
            // Response sent or error occurred
            if (ec) {
                LOG_ERROR("Failed to send 404 response: ", ec.message());
            }
        }
    );
}

void HttpClientHandler::sendError(
    http::status status,
    const std::string& message,
    unsigned int version
) {
    auto res = std::make_shared<http::response<http::string_body>>(status, version);
    res->set(http::field::server, "Motion MJPEG Server");
    res->set(http::field::content_type, "application/json");
    res->body() = R"({"success": false, "error": ")" + message + R"("})";
    res->prepare_payload();

    http::async_write(
        socket_,
        *res,
        [res](beast::error_code ec, std::size_t) {
            if (ec) {
                LOG_ERROR("Failed to send error response: ", ec.message());
            }
        }
    );
}
