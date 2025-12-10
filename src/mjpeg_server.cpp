#include "mjpeg_server.hpp"
#include "http_router.hpp"
#include "recording_manager.hpp"
#include "logging.hpp"
#include <sstream>

// ==================== MjpegSession Implementation ====================

MjpegSession::MjpegSession(tcp::socket socket, const std::string& camera_id, MjpegServer* server)
    : socket_(std::move(socket)), buffer_(), is_active_(true), camera_id_(camera_id), server_(server) {
}

void MjpegSession::start() {
    doRead();
}

void MjpegSession::doRead() {
    auto self = shared_from_this();

    // Create a request parser as shared_ptr to ensure proper lifetime
    auto req = std::make_shared<http::request<http::string_body>>();

    // Clear buffer before reading new request to prevent data contamination
    buffer_.consume(buffer_.size());

    // Read the HTTP request
    http::async_read(
        socket_,
        buffer_,
        *req,
        [this, self, req](beast::error_code ec, std::size_t bytes_transferred) {
            boost::ignore_unused(bytes_transferred);

            // Check if session is still active before processing
            if (!is_active_) {
                return;
            }

            if (ec) {
                handleError(ec, "read");
                return;
            }

            // Parse URL to extract camera_id if specified
            std::string target = std::string(req->target());

            // Check if this is an API request
            if (server_ && target.find("/api/") == 0) {
                // Handle REST API request - get router once and keep reference
                auto router = server_->getRouter();
                if (router) {
                    try {
                        LOG_INFO("Processing API request: ", target);
                        auto response = router->route(*req);

                        // Handle variant response (string_body or file_body) using std::visit
                        std::visit([this, self](auto&& res) {
                            using ResponseType = std::decay_t<decltype(res)>;

                            // Create shared_ptr for response to ensure proper lifetime
                            auto res_ptr = std::make_shared<ResponseType>(std::move(res));

                            // Protect socket write operation with mutex
                            std::lock_guard<std::mutex> lock(write_mutex_);
                            http::async_write(
                                socket_,
                                *res_ptr,
                                [this, self, res_ptr](beast::error_code ec, std::size_t) {
                                    // Check if session is still active
                                    if (!is_active_) {
                                        return;
                                    }

                                    if (ec) {
                                        handleError(ec, "write");
                                    }
                                    is_active_ = false;
                                }
                            );
                        }, response);
                    } catch (const std::exception& e) {
                        LOG_ERROR("API request error for ", target, ": ", e.what());

                        // Send 500 Internal Server Error
                        auto error_res = std::make_shared<http::response<http::string_body>>(
                            http::status::internal_server_error, req->version());
                        error_res->set(http::field::server, "Motion MJPEG Server");
                        error_res->set(http::field::content_type, "application/json");
                        error_res->body() = R"({"success": false, "error": "Internal server error"})";
                        error_res->prepare_payload();

                        // Protect socket write operation with mutex
                        std::lock_guard<std::mutex> lock(write_mutex_);
                        http::async_write(
                            socket_,
                            *error_res,
                            [this, self, error_res](beast::error_code ec, std::size_t) {
                                // Check if session is still active
                                if (!is_active_) {
                                    return;
                                }

                                if (ec) {
                                    handleError(ec, "write");
                                }
                                is_active_ = false;
                            }
                        );
                    }
                } else {
                    LOG_ERROR("Router is null, cannot handle API request: ", target);

                    // Send 503 Service Unavailable
                    auto error_res = std::make_shared<http::response<http::string_body>>(
                        http::status::service_unavailable, req->version());
                    error_res->set(http::field::server, "Motion MJPEG Server");
                    error_res->set(http::field::content_type, "application/json");
                    error_res->body() = R"({"success": false, "error": "API service unavailable"})";
                    error_res->prepare_payload();

                    // Protect socket write operation with mutex
                    std::lock_guard<std::mutex> lock(write_mutex_);
                    http::async_write(
                        socket_,
                        *error_res,
                        [this, self, error_res](beast::error_code ec, std::size_t) {
                            // Check if session is still active
                            if (!is_active_) {
                                return;
                            }

                            if (ec) {
                                handleError(ec, "write");
                            }
                            is_active_ = false;
                        }
                    );
                }
            } else if (target == "/" || target == "/stream") {
                // Use default camera (already set in constructor)
                sendHeaders();
            } else if (target.find("/stream/") == 0) {
                // Extract camera_id from path /stream/{camera_id}
                camera_id_ = target.substr(8); // Skip "/stream/"
                LOG_INFO("Client requested camera: ", camera_id_);
                sendHeaders();
            } else {
                // Send 404 for unknown paths
                auto res = std::make_shared<http::response<http::string_body>>(
                    http::status::not_found, req->version());
                res->set(http::field::server, "Motion MJPEG Server");
                res->set(http::field::content_type, "text/plain");
                res->body() = "Not Found";
                res->prepare_payload();

                // Protect socket write operation with mutex
                std::lock_guard<std::mutex> lock(write_mutex_);
                http::async_write(
                    socket_,
                    *res,
                    [this, self, res](beast::error_code ec, std::size_t) {
                        // Check if session is still active
                        if (!is_active_) {
                            return;
                        }

                        if (ec) {
                            handleError(ec, "write");
                        }
                        is_active_ = false;
                    }
                );
            }
        }
    );
}

void MjpegSession::sendHeaders() {
    // Prepare MJPEG stream headers
    std::ostringstream headers;
    headers << "HTTP/1.1 200 OK\r\n"
            << "Server: Motion MJPEG Server\r\n"
            << "Content-Type: multipart/x-mixed-replace; boundary=frameboundary\r\n"
            << "Cache-Control: no-cache, no-store, must-revalidate\r\n"
            << "Pragma: no-cache\r\n"
            << "Expires: 0\r\n"
            << "Connection: close\r\n"
            << "\r\n";

    auto header_data = std::make_shared<std::string>(headers.str());
    auto self = shared_from_this();

    // Protect socket write operation with mutex
    std::lock_guard<std::mutex> lock(write_mutex_);
    net::async_write(
        socket_,
        net::buffer(*header_data),
        [this, self, header_data](beast::error_code ec, std::size_t bytes_transferred) {
            boost::ignore_unused(bytes_transferred);

            // Check if session is still active
            if (!is_active_) {
                return;
            }

            if (ec) {
                handleError(ec, "send_headers");
                return;
            }

            LOG_INFO("MJPEG stream headers sent to client");
        }
    );
}

void MjpegSession::sendFrame(const std::vector<uint8_t>& jpeg_data) {
    if (!is_active_) {
        return;
    }

    std::lock_guard<std::mutex> lock(write_mutex_);

    // Prepare frame with boundary and headers
    std::ostringstream frame_header;
    frame_header << "--frameboundary\r\n"
                 << "Content-Type: image/jpeg\r\n"
                 << "Content-Length: " << jpeg_data.size() << "\r\n"
                 << "\r\n";

    auto header_str = std::make_shared<std::string>(frame_header.str());
    auto jpeg_buffer = std::make_shared<std::vector<uint8_t>>(jpeg_data);
    auto self = shared_from_this();

    // Send frame header
    net::async_write(
        socket_,
        net::buffer(*header_str),
        [this, self, header_str, jpeg_buffer](beast::error_code ec, std::size_t) {
            // Check if session is still active
            if (!is_active_) {
                return;
            }

            if (ec) {
                handleError(ec, "send_frame_header");
                return;
            }

            // Send JPEG data
            net::async_write(
                socket_,
                net::buffer(*jpeg_buffer),
                [this, self, jpeg_buffer](beast::error_code ec, std::size_t) {
                    // Check if session is still active
                    if (!is_active_) {
                        return;
                    }

                    if (ec) {
                        handleError(ec, "send_frame_data");
                        return;
                    }

                    // Send trailing newline
                    auto newline = std::make_shared<std::string>("\r\n");
                    net::async_write(
                        socket_,
                        net::buffer(*newline),
                        [this, self, newline](beast::error_code ec, std::size_t) {
                            // Check if session is still active
                            if (!is_active_) {
                                return;
                            }

                            if (ec) {
                                handleError(ec, "send_frame_newline");
                            }
                        }
                    );
                }
            );
        }
    );
}

void MjpegSession::handleError(beast::error_code ec, const char* what) {
    // Atomically update is_active_ flag
    bool expected = true;
    if (!is_active_.compare_exchange_strong(expected, false)) {
        // Already inactive, nothing to do
        return;
    }

    // Handle Broken pipe as informational - client disconnected gracefully
    if (ec == boost::system::errc::broken_pipe) {
        LOG_INFO("Client disconnected during ", what);
    } else if (ec != net::error::operation_aborted &&
               ec != beast::error::timeout &&
               ec != net::error::eof) {
        LOG_ERROR("Session error (", what, "): ", ec.message());
    }

    // Close socket to ensure clean shutdown
    beast::error_code shutdown_ec;
    socket_.shutdown(tcp::socket::shutdown_both, shutdown_ec);
}

// ==================== MjpegServer Implementation ====================

MjpegServer::MjpegServer(const std::string& address, unsigned short port, int max_clients)
    : acceptor_(io_context_),
      address_(address),
      port_(port),
      max_clients_(max_clients),
      is_running_(false),
      router_(nullptr),
      recording_manager_(nullptr) {
}

MjpegServer::MjpegServer(const std::string& address, unsigned short port, int max_clients,
                        std::shared_ptr<HttpRouter> router,
                        std::shared_ptr<RecordingManager> recording_manager)
    : acceptor_(io_context_),
      address_(address),
      port_(port),
      max_clients_(max_clients),
      is_running_(false),
      router_(router),
      recording_manager_(recording_manager) {
}

MjpegServer::~MjpegServer() {
    stop();
}

bool MjpegServer::start() {
    if (is_running_) {
        LOG_ERROR("Server already running");
        return false;
    }

    try {
        // Parse address and create endpoint
        auto const address = net::ip::make_address(address_);
        tcp::endpoint endpoint{address, port_};

        // Open the acceptor
        acceptor_.open(endpoint.protocol());
        acceptor_.set_option(net::socket_base::reuse_address(true));
        acceptor_.bind(endpoint);
        acceptor_.listen(net::socket_base::max_listen_connections);

        LOG_INFO("MJPEG server listening on ", address_, ":", port_);

        // Start accepting connections
        doAccept();

        // Run server in a separate thread
        is_running_ = true;
        server_thread_ = std::thread(&MjpegServer::run, this);

        return true;

    } catch (const std::exception& e) {
        LOG_ERROR("Failed to start server: ", e.what());
        return false;
    }
}

void MjpegServer::stop() {
    if (!is_running_) {
        return;
    }

    LOG_INFO("Stopping MJPEG server...");

    is_running_ = false;

    // Close acceptor
    beast::error_code ec;
    acceptor_.close(ec);

    // Stop io_context
    io_context_.stop();

    // Wait for server thread to finish
    if (server_thread_.joinable()) {
        server_thread_.join();
    }

    // Clear all sessions
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        sessions_.clear();
    }

    LOG_INFO("MJPEG server stopped");
}

void MjpegServer::doAccept() {
    acceptor_.async_accept(
        [this](beast::error_code ec, tcp::socket socket) {
            if (!ec) {
                // Check if we have reached max clients
                if (getClientCount() >= static_cast<size_t>(max_clients_)) {
                    LOG_ERROR("Maximum clients reached, rejecting connection");
                    socket.close();
                } else {
                    // Create and start a new session with default camera
                    // Camera ID can be updated when request is read
                    auto session = std::make_shared<MjpegSession>(std::move(socket), "default", this);
                    addSession(session);
                    session->start();

                    LOG_INFO("New client connected. Total clients: ", getClientCount());
                }
            } else if (ec != net::error::operation_aborted) {
                LOG_ERROR("Accept error: ", ec.message());
            }

            // Accept next connection
            if (is_running_) {
                doAccept();
            }
        }
    );
}

void MjpegServer::addSession(std::shared_ptr<MjpegSession> session) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    sessions_.insert(session);
}

void MjpegServer::cleanupSessions() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);

    auto it = sessions_.begin();
    while (it != sessions_.end()) {
        if (!(*it)->isActive()) {
            it = sessions_.erase(it);
        } else {
            ++it;
        }
    }
}

void MjpegServer::broadcastFrame(const std::string& camera_id, const std::vector<uint8_t>& jpeg_data) {
    // Clean up inactive sessions first
    cleanupSessions();

    // Broadcast frame to sessions subscribed to this camera
    std::lock_guard<std::mutex> lock(sessions_mutex_);

    for (auto& session : sessions_) {
        if (session->isActive() && session->getCameraId() == camera_id) {
            session->sendFrame(jpeg_data);
        }
    }
}

size_t MjpegServer::getClientCount() const {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    return sessions_.size();
}

void MjpegServer::run() {
    while (is_running_) {
        try {
            io_context_.run();
            break; // Exit if io_context.run() returns normally
        } catch (const std::exception& e) {
            LOG_ERROR("Server error: ", e.what());
            if (!is_running_) {
                break;
            }
            // Restart io_context if still running
            io_context_.restart();
        }
    }
}