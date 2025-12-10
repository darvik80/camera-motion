#ifndef LIBCAMERA_CAPTURE_HPP
#define LIBCAMERA_CAPTURE_HPP

#ifdef PLATFORM_LINUX

#include <libcamera/libcamera.h>
#include <opencv2/opencv.hpp>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <queue>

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
     * @return true if initialization successful, false otherwise
     */
    bool initialize(int camera_index, int width, int height, int fps);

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
     * @brief Check if capture is active
     * @return true if capturing, false otherwise
     */
    bool isCapturing() const { return is_capturing_; }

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
    cv::Mat convertToMat(const libcamera::FrameBuffer *buffer, 
                         const libcamera::Stream *stream);

    std::unique_ptr<libcamera::CameraManager> camera_manager_;
    std::shared_ptr<libcamera::Camera> camera_;
    std::unique_ptr<libcamera::CameraConfiguration> config_;
    std::unique_ptr<libcamera::FrameBufferAllocator> allocator_;
    
    libcamera::Stream *stream_;
    std::map<libcamera::FrameBuffer *, std::unique_ptr<libcamera::Request>> requests_;
    
    // Frame storage
    cv::Mat latest_frame_;
    std::mutex frame_mutex_;
    std::condition_variable frame_cv_;
    bool frame_available_;

    // Configuration
    int width_;
    int height_;
    int fps_;
    
    // State
    bool is_initialized_;
    bool is_capturing_;
};

#endif // PLATFORM_LINUX

#endif // LIBCAMERA_CAPTURE_HPP
