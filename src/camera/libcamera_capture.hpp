#ifndef LIBCAMERA_CAPTURE_HPP
#define LIBCAMERA_CAPTURE_HPP

#ifdef PLATFORM_LINUX

#include <libcamera/libcamera.h>
#include <opencv2/opencv.hpp>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <queue>

#endif // PLATFORM_LINUX

/**
 * @brief Supported pixel formats for camera capture
 */
enum class CameraPixelFormat {
    YUYV,      // YUV 4:2:2 packed format
    MJPEG,     // Motion JPEG compressed format
    RGB888,    // RGB 24-bit format
    YUV420,    // YUV 4:2:0 planar format
    AUTO       // Automatically select best available format
};

/**
 * @brief LibCamera-based video capture implementation for Linux
 *
 * This class provides camera capture functionality using libcamera,
 * which is the modern camera stack for Linux systems, especially
 * popular on Raspberry Pi and other embedded Linux platforms.
 */
class LibCameraCapture {
public:
    LibCameraCapture();
    ~LibCameraCapture();

    /**
     * @brief Initialize the libcamera capture
     * @param camera_index Index of the camera to use (default: 0)
     * @param width Desired frame width
     * @param height Desired frame height
     * @param fps Desired frames per second
     * @param format Desired pixel format (default: AUTO)
     * @return true if initialization successful, false otherwise
     */
    bool initialize(int camera_index, int width, int height, int fps,
                    CameraPixelFormat format = CameraPixelFormat::AUTO);

    /**
     * @brief Start capturing frames
     * @return true if started successfully
     */
    bool start();

    /**
     * @brief Stop capturing frames
     */
    void stop();

    /**
     * @brief Get the latest captured frame
     * @param frame Output parameter for the captured frame
     * @return true if frame is available, false otherwise
     */
    bool getLatestFrame(cv::Mat& frame);

    /**
     * @brief Get the latest JPEG-encoded frame data (only available when using MJPEG format)
     * @param jpeg_data Output parameter for the JPEG data
     * @return true if JPEG data is available, false otherwise
     */
    bool getLatestJpegData(std::vector<uint8_t>& jpeg_data);

    /**
     * @brief Check if capture is active
     * @return true if capturing, false otherwise
     */
    bool isCapturing() const { return is_capturing_; }

    /**
     * @brief Get the current pixel format being used
     * @return Current pixel format
     */
    CameraPixelFormat getPixelFormat() const { return pixel_format_; }

private:
    /**
     * @brief Request completed callback
     * Called when a frame capture request is completed
     */
    void requestComplete(libcamera::Request *request);

    /**
     * @brief Convert libcamera frame buffer to OpenCV Mat
     * @param buffer Frame buffer from libcamera
     * @param stream Stream configuration
     * @return OpenCV Mat containing the frame
     */
    cv::Mat convertToMat(const libcamera::FrameBuffer *buffer);

    std::unique_ptr<libcamera::CameraManager> camera_manager_;
    std::shared_ptr<libcamera::Camera> camera_;
    std::unique_ptr<libcamera::CameraConfiguration> config_;
    std::unique_ptr<libcamera::FrameBufferAllocator> allocator_;

    libcamera::Stream *stream_;
    std::map<libcamera::FrameBuffer *, std::unique_ptr<libcamera::Request>> requests_;

    // Frame storage
    cv::Mat latest_frame_;
    std::vector<uint8_t> latest_jpeg_data_;  // For MJPEG optimization
    std::mutex frame_mutex_;
    std::condition_variable frame_cv_;
    bool frame_available_;
    bool jpeg_data_available_;

    // Configuration
    unsigned int width_;
    unsigned int height_;
    int fps_;
    CameraPixelFormat pixel_format_;
    libcamera::PixelFormat libcamera_format_;

    // State
    bool is_initialized_;
    bool is_capturing_;
};

#endif // LIBCAMERA_CAPTURE_HPP
