#ifndef MJPEG_STREAMER_HPP
#define MJPEG_STREAMER_HPP

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <memory>
#include <string>
#include <vector>
#include <mutex>
#include <functional>

namespace beast = boost::beast;
namespace net = boost::asio;
using tcp = net::ip::tcp;

/**
 * @brief Handles MJPEG streaming protocol
 * 
 * Responsibilities:
 * - Send MJPEG stream headers
 * - Format and send JPEG frames
 * - Handle frame boundaries
 */
class MjpegStreamer {
public:
    using ErrorCallback = std::function<void(beast::error_code, const char*)>;

    /**
     * @brief Constructor
     * @param socket TCP socket reference
     * @param write_mutex Mutex for socket write operations
     */
    MjpegStreamer(tcp::socket& socket, std::mutex& write_mutex);

    /**
     * @brief Send MJPEG stream headers
     * @param error_callback Callback on error
     */
    void sendHeaders(ErrorCallback error_callback);

    /**
     * @brief Send a JPEG frame
     * @param jpeg_data JPEG encoded image data
     * @param error_callback Callback on error
     */
    void sendFrame(
        const std::vector<uint8_t>& jpeg_data,
        ErrorCallback error_callback
    );

private:
    tcp::socket& socket_;
    std::mutex& write_mutex_;
};

#endif // MJPEG_STREAMER_HPP
