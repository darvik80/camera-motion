#ifndef CAMERA_CAPTURE_HPP
#define CAMERA_CAPTURE_HPP

#include <opencv2/opencv.hpp>
#include <memory>
#include <vector>
#include <mutex>
#include <thread>

// Forward declaration for libcamera support
#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
class LibCameraCapture;
#endif

/**
 * @brief Cross-platform camera capture using OpenCV
 * 
 * This class provides a unified interface for camera capture across different platforms:
 * - macOS: Uses AVFoundation backend
 * - Linux: Uses V4L2 or libcamera backend
 * - Windows: Uses DirectShow or Media Foundation backend
 */
class CameraCapture {
public:
    /**
     * @brief Constructor
     */
    CameraCapture();

    /**
     * @brief Destructor
     */
    ~CameraCapture();

    /**
     * @brief Initialize camera with given parameters
     * @param device_id Camera device ID (0 for default)
     * @param width Frame width
     * @param height Frame height
     * @param fps Frames per second
     * @param format Pixel format (only for libcamera, default: AUTO)
     * @return true if initialized successfully
     */
    bool initialize(int device_id, int width, int height, int fps, int format = 0);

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
     * @brief Check if camera is capturing
     */
    bool isCapturing() const { return is_capturing_; }

    /**
     * @brief Get the latest captured frame
     * @param frame Output frame
     * @return true if frame was retrieved successfully
     */
    bool getLatestFrame(cv::Mat& frame);

    /**
     * @brief Encode frame to JPEG format
     * @param frame Input frame
     * @param jpeg_quality JPEG quality (1-100)
     * @return JPEG encoded data
     */
    std::vector<uint8_t> encodeToJpeg(const cv::Mat& frame, int jpeg_quality = 85);

private:
    cv::VideoCapture capture_;
    cv::Mat latest_frame_;
    mutable std::mutex frame_mutex_;
    bool is_capturing_;
    bool is_initialized_;

#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
    std::unique_ptr<LibCameraCapture> libcamera_capture_;
    bool use_libcamera_;
#endif

    /**
     * @brief Capture thread function
     */
    void captureLoop();

    std::thread capture_thread_;
};

#endif // CAMERA_CAPTURE_HPP
