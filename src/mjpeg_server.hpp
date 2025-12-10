#ifndef MJPEG_SERVER_HPP
#define MJPEG_SERVER_HPP

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <memory>
#include <string>
#include <vector>
#include <set>
#include <mutex>
#include <functional>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = net::ip::tcp;

/**
 * @brief Session for handling individual client connections
 */
class MjpegSession : public std::enable_shared_from_this<MjpegSession> {
public:
    /**
     * @brief Constructor
     * @param socket TCP socket
     * @param camera_id Camera identifier for this session
     */
    MjpegSession(tcp::socket socket, const std::string& camera_id);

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
    bool is_active_;
    std::string camera_id_;
    std::mutex write_mutex_;

    /**
     * @brief Read HTTP request from client
     */
    void doRead();

    /**
     * @brief Send HTTP headers for MJPEG stream
     */
    void sendHeaders();

    /**
     * @brief Handle errors
     */
    void handleError(beast::error_code ec, const char* what);
};

/**
 * @brief MJPEG streaming server using Boost.Beast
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

private:
    net::io_context io_context_;
    tcp::acceptor acceptor_;
    std::string address_;
    unsigned short port_;
    int max_clients_;
    bool is_running_;

    std::set<std::shared_ptr<MjpegSession>> sessions_;
    mutable std::mutex sessions_mutex_;

    std::thread server_thread_;

    /**
     * @brief Accept incoming connections
     */
    void doAccept();

    /**
     * @brief Add a new session
     */
    void addSession(std::shared_ptr<MjpegSession> session);

    /**
     * @brief Remove inactive sessions
     */
    void cleanupSessions();

    /**
     * @brief Server main loop
     */
    void run();
};

#endif // MJPEG_SERVER_HPP
