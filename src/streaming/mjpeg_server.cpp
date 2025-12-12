#include "mjpeg_server.hpp"
#include "http_client_handler.hpp"
#include "mjpeg_streamer.hpp"
#include "connection_manager.hpp"
#include "frame_broadcaster.hpp"
#include "api/http_router.hpp"
#include "recording/recording_manager.hpp"
#include "core/logging.hpp"
#include <sstream>

// ==================== MjpegSession Implementation ====================

MjpegSession::MjpegSession(tcp::socket socket, const std::string& camera_id, MjpegServer* server)
    : socket_(std::move(socket)),
      buffer_(),
      is_active_(true),
      camera_id_(camera_id),
      server_(server),
      http_handler_(std::make_unique<HttpClientHandler>(
          socket_, buffer_,
          server->getRouter(),
          server->getRecordingManager()
      )),
      mjpeg_streamer_(std::make_unique<MjpegStreamer>(socket_, write_mutex_)) {
}

void MjpegSession::start() {
    auto self = shared_from_this();

    // Use HttpClientHandler to process request
    http_handler_->handleRequest(
        // Stream callback - when streaming is requested
        [this, self](const std::string& camera_id) {
            handleStreamRequest(camera_id);
        },
        // Error callback
        [this, self](beast::error_code ec, const char* what) {
            handleError(ec, what);
        }
    );
}

void MjpegSession::handleStreamRequest(const std::string& new_camera_id) {
    // Update camera ID if provided
    camera_id_ = new_camera_id;
    LOG_INFO("Starting MJPEG stream for camera: ", camera_id_);

    auto self = shared_from_this();

    // Use MjpegStreamer to send headers
    mjpeg_streamer_->sendHeaders(
        [this, self](beast::error_code ec, const char* what) {
            handleError(ec, what);
        }
    );
}

void MjpegSession::sendFrame(const std::vector<uint8_t>& jpeg_data) {
    if (!is_active_) {
        return;
    }

    auto self = shared_from_this();

    // Delegate to MjpegStreamer
    mjpeg_streamer_->sendFrame(
        jpeg_data,
        [this, self](beast::error_code ec, const char* what) {
            handleError(ec, what);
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
      recording_manager_(nullptr),
      connection_manager_(std::make_shared<ConnectionManager>()),
      frame_broadcaster_(std::make_shared<FrameBroadcaster>(connection_manager_)) {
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
      recording_manager_(recording_manager),
      connection_manager_(std::make_shared<ConnectionManager>()),
      frame_broadcaster_(std::make_shared<FrameBroadcaster>(connection_manager_)) {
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
    if (connection_manager_) {
        connection_manager_->clearAllSessions();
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
                    connection_manager_->addSession(session);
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

void MjpegServer::broadcastFrame(const std::string& camera_id, const std::vector<uint8_t>& jpeg_data) {
    // Delegate to FrameBroadcaster
    if (frame_broadcaster_) {
        frame_broadcaster_->broadcastFrame(camera_id, jpeg_data);
    }
}

size_t MjpegServer::getClientCount() const {
    // Delegate to ConnectionManager
    if (connection_manager_) {
        return connection_manager_->getSessionCount();
    }
    return 0;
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