#include "mjpeg_streamer.hpp"
#include "core/logging.hpp"
#include <sstream>

MjpegStreamer::MjpegStreamer(tcp::socket& socket, std::mutex& write_mutex)
    : socket_(socket), write_mutex_(write_mutex) {
}

void MjpegStreamer::sendHeaders(ErrorCallback error_callback) {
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

    // Protect socket write operation with mutex
    std::lock_guard<std::mutex> lock(write_mutex_);
    net::async_write(
        socket_,
        net::buffer(*header_data),
        [header_data, error_callback](beast::error_code ec, std::size_t bytes_transferred) {
            boost::ignore_unused(bytes_transferred);

            if (ec) {
                error_callback(ec, "send_headers");
                return;
            }

            LOG_INFO("MJPEG stream headers sent to client");
        }
    );
}

void MjpegStreamer::sendFrame(
    const std::vector<uint8_t>& jpeg_data,
    ErrorCallback error_callback
) {
    std::lock_guard<std::mutex> lock(write_mutex_);

    // Prepare frame with boundary and headers
    std::ostringstream frame_header;
    frame_header << "--frameboundary\r\n"
                 << "Content-Type: image/jpeg\r\n"
                 << "Content-Length: " << jpeg_data.size() << "\r\n"
                 << "\r\n";

    auto header_str = std::make_shared<std::string>(frame_header.str());
    auto jpeg_buffer = std::make_shared<std::vector<uint8_t>>(jpeg_data);

    // Send frame header
    net::async_write(
        socket_,
        net::buffer(*header_str),
        [this, header_str, jpeg_buffer, error_callback]
        (beast::error_code ec, std::size_t) {
            if (ec) {
                error_callback(ec, "send_frame_header");
                return;
            }

            // Send JPEG data
            net::async_write(
                socket_,
                net::buffer(*jpeg_buffer),
                [this, jpeg_buffer, error_callback]
                (beast::error_code ec, std::size_t) {
                    if (ec) {
                        error_callback(ec, "send_frame_data");
                        return;
                    }

                    // Send trailing newline
                    auto newline = std::make_shared<std::string>("\r\n");
                    net::async_write(
                        socket_,
                        net::buffer(*newline),
                        [newline, error_callback]
                        (beast::error_code ec, std::size_t) {
                            if (ec) {
                                error_callback(ec, "send_frame_newline");
                            }
                        }
                    );
                }
            );
        }
    );
}
