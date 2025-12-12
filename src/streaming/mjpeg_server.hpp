#ifndef MJPEG_SERVER_HPP
#define MJPEG_SERVER_HPP

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <memory>
#include <string>
#include <vector>
#include <atomic>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = net::ip::tcp;

// Forward declarations
class HttpRouter;
class RecordingManager;
class HttpClientHandler;
class MjpegStreamer;
class ConnectionManager;
class FrameBroadcaster;

// Forward declaration
class MjpegServer;

/**
 * @brief Session for handling individual client connections
 */
class MjpegSession : public std::enable_shared_from_this<MjpegSession> {
public:
    // Maximum buffer size to prevent memory issues (1MB)
    static constexpr std::size_t MAX_BUFFER_SIZE = 1024 * 1024;

    /**
     * @brief Constructor
     * @param socket TCP socket
     * @param camera_id Camera identifier for this session
     * @param server Pointer to parent server for API access
     */
    MjpegSession(tcp::socket socket, const std::string& camera_id, MjpegServer* server);

    /**
     * @brief Start the session
     */
    void start();

    /**
     * @brief Send a JPEG frame to the client
     * @param jpeg_data JPEG encoded image data
     */
    void sendFrame(const std::vector<uint8_t>& jpeg_data);

    /**
     * @brief Check if session is active
     */
    bool isActive() const { return is_active_; }

    /**
     * @brief Get camera ID for this session
     */
    const std::string& getCameraId() const { return camera_id_; }

private:
    tcp::socket socket_;
    beast::flat_buffer buffer_;
    std::atomic<bool> is_active_;
    std::string camera_id_;
    std::mutex write_mutex_;
    MjpegServer* server_;

    // New components for separation of concerns
    std::unique_ptr<HttpClientHandler> http_handler_;
    std::unique_ptr<MjpegStreamer> mjpeg_streamer_;

    /**
     * @brief Handle errors
     */
    void handleError(beast::error_code ec, const char* what);

    /**
     * @brief Handle streaming request (start MJPEG stream)
     */
    void handleStreamRequest(const std::string& camera_id);
};

/**
 * @brief MJPEG streaming server with REST API support using Boost.Beast
 */
class MjpegServer {
public:
    /**
     * @brief Constructor
     * @param address Server bind address
     * @param port Server port
     * @param max_clients Maximum number of concurrent clients
     */
    MjpegServer(const std::string& address, unsigned short port, int max_clients);

    /**
     * @brief Constructor with REST API support
     * @param address Server bind address
     * @param port Server port
     * @param max_clients Maximum number of concurrent clients
     * @param router HTTP router for REST API
     * @param recording_manager Recording manager for API endpoints
     */
    MjpegServer(const std::string& address, unsigned short port, int max_clients,
               std::shared_ptr<HttpRouter> router,
               std::shared_ptr<RecordingManager> recording_manager);

    /**
     * @brief Destructor
     */
    ~MjpegServer();

    /**
     * @brief Start the server
     * @return true if started successfully
     */
    bool start();

    /**
     * @brief Stop the server
     */
    void stop();

    /**
     * @brief Broadcast a frame to clients subscribed to specific camera
     * @param camera_id Camera identifier
     * @param jpeg_data JPEG encoded image data
     */
    void broadcastFrame(const std::string& camera_id, const std::vector<uint8_t>& jpeg_data);

    /**
     * @brief Get number of connected clients
     */
    size_t getClientCount() const;

    /**
     * @brief Get HTTP router (for API access)
     */
    std::shared_ptr<HttpRouter> getRouter() const { return router_; }

    /**
     * @brief Get recording manager (for API access)
     */
    std::shared_ptr<RecordingManager> getRecordingManager() const { return recording_manager_; }

private:
    net::io_context io_context_;
    tcp::acceptor acceptor_;
    std::string address_;
    unsigned short port_;
    int max_clients_;
    bool is_running_;

    std::thread server_thread_;

    // REST API support
    std::shared_ptr<HttpRouter> router_;
    std::shared_ptr<RecordingManager> recording_manager_;

    // New components for separation of concerns
    std::shared_ptr<ConnectionManager> connection_manager_;
    std::shared_ptr<FrameBroadcaster> frame_broadcaster_;

    /**
     * @brief Accept incoming connections
     */
    void doAccept();

    /**
     * @brief Server main loop
     */
    void run();
};

#endif // MJPEG_SERVER_HPP
