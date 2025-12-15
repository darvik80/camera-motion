#include "camera_capture.hpp"
#include "core/logging.hpp"
#include <thread>
#include <chrono>

#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
#include "libcamera_capture.hpp"
#endif

CameraCapture::CameraCapture()
    : is_capturing_(false), is_initialized_(false) {
#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
    libcamera_capture_ = std::make_unique<LibCameraCapture>();
    use_libcamera_ = true;
#endif
}

CameraCapture::~CameraCapture() {
    stop();
}

bool CameraCapture::initialize(int device_id, int width, int height, int fps, int format) {
    if (is_initialized_) {
        LOG_ERROR("Camera already initialized");
        return false;
    }

    LOG_INFO("Attempting to open camera device: ", device_id);

#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
    // Try libcamera first on Linux if available
    if (use_libcamera_ && libcamera_capture_) {
        LOG_INFO("Attempting to use libcamera backend");
        // Cast format to CameraPixelFormat (0 = AUTO by default)
        CameraPixelFormat pixel_format = static_cast<CameraPixelFormat>(format);
        if (libcamera_capture_->initialize(device_id, width, height, fps, pixel_format)) {
            is_initialized_ = true;
            LOG_INFO("Successfully initialized with libcamera");
            return true;
        } else {
            LOG_WARNING("libcamera initialization failed, falling back to OpenCV");
            use_libcamera_ = false;
        }
    }
#endif

    // Open camera with platform-specific backend
#ifdef PLATFORM_MACOS
    // macOS: Try multiple approaches with AVFoundation
    LOG_INFO("Using AVFoundation backend on macOS");

    // First attempt: with explicit AVFoundation backend
    capture_.open(device_id, cv::CAP_AVFOUNDATION);

    // If that fails, try without specifying backend (let OpenCV choose)
    if (!capture_.isOpened()) {
        LOG_WARNING("Failed to open with CAP_AVFOUNDATION, trying default backend");
        capture_.open(device_id);
    }

    // If still fails, try with CAP_ANY
    if (!capture_.isOpened()) {
        LOG_WARNING("Failed with default backend, trying CAP_ANY");
        capture_.open(device_id, cv::CAP_ANY);
    }

#elif defined(PLATFORM_LINUX)
    // Linux: OpenCV will use V4L2 or libcamera backend
    LOG_INFO("Using V4L2 backend on Linux");
    capture_.open(device_id, cv::CAP_V4L2);

    if (!capture_.isOpened()) {
        LOG_WARNING("Failed to open with CAP_V4L2, trying default backend");
        capture_.open(device_id);
    }

#elif defined(PLATFORM_WINDOWS)
    // Windows: OpenCV will use DirectShow or Media Foundation backend
    LOG_INFO("Using DirectShow backend on Windows");
    capture_.open(device_id, cv::CAP_DSHOW);

    if (!capture_.isOpened()) {
        LOG_WARNING("Failed to open with CAP_DSHOW, trying default backend");
        capture_.open(device_id);
    }

#else
    // Default: let OpenCV choose the backend
    LOG_INFO("Using default OpenCV backend");
    capture_.open(device_id);
#endif

    if (!capture_.isOpened()) {
        LOG_ERROR("Failed to open camera device: ", device_id);
        LOG_ERROR("Possible reasons:");
        LOG_ERROR("  1. Camera is being used by another application");
        LOG_ERROR("  2. No camera permissions granted (check System Preferences > Security & Privacy > Camera on macOS)");
        LOG_ERROR("  3. Invalid device ID (try device_id: 0, 1, or 2)");
        LOG_ERROR("  4. Camera is not connected or not functioning");
        return false;
    }

    LOG_INFO("Camera device opened successfully");

    // Set camera properties
    capture_.set(cv::CAP_PROP_FRAME_WIDTH, width);
    capture_.set(cv::CAP_PROP_FRAME_HEIGHT, height);
    capture_.set(cv::CAP_PROP_FPS, fps);

    // Verify actual settings
    int actual_width = static_cast<int>(capture_.get(cv::CAP_PROP_FRAME_WIDTH));
    int actual_height = static_cast<int>(capture_.get(cv::CAP_PROP_FRAME_HEIGHT));
    int actual_fps = static_cast<int>(capture_.get(cv::CAP_PROP_FPS));

    LOG_INFO("Camera initialized:");
    LOG_INFO("  Resolution: ", actual_width, "x", actual_height);
    LOG_INFO("  FPS: ", actual_fps);

    is_initialized_ = true;
    return true;
}

bool CameraCapture::start() {
    if (!is_initialized_) {
        LOG_ERROR("Camera not initialized");
        return false;
    }

    if (is_capturing_) {
        LOG_ERROR("Camera already capturing");
        return false;
    }

#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
    if (use_libcamera_ && libcamera_capture_) {
        is_capturing_ = true;
        bool success = libcamera_capture_->start();
         if (success) {
             is_capturing_ = true;
             LOG_INFO("Camera capture started with libcamera");
         }
        return success;
    }
#endif

    is_capturing_ = true;
    capture_thread_ = std::thread(&CameraCapture::captureLoop, this);

    LOG_INFO("Camera capture started");
    return true;
}

void CameraCapture::stop() {
    if (!is_capturing_) {
        return;
    }

#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
    if (use_libcamera_ && libcamera_capture_) {
        libcamera_capture_->stop();
        is_capturing_ = false;
        is_initialized_ = false;
        LOG_INFO("Camera capture stopped (libcamera)");
        return;
    }
#endif

    is_capturing_ = false;

    if (capture_thread_.joinable()) {
        capture_thread_.join();
    }

    LOG_INFO("Camera capture stopped");

    if (capture_.isOpened()) {
        capture_.release();
    }

    is_initialized_ = false;
}

void CameraCapture::captureLoop() {
    while (is_capturing_) {
        cv::Mat frame;

        if (capture_.read(frame)) {
            if (!frame.empty()) {
                std::lock_guard<std::mutex> lock(frame_mutex_);
                latest_frame_ = frame.clone();
            }
        } else {
            LOG_ERROR("Failed to read frame from camera");
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

bool CameraCapture::getLatestFrame(cv::Mat& frame) {
#if defined(PLATFORM_LINUX) && defined(HAVE_LIBCAMERA)
    if (use_libcamera_ && libcamera_capture_) {
        return libcamera_capture_->getLatestFrame(frame);
    }
#endif

    std::lock_guard<std::mutex> lock(frame_mutex_);
    
    if (latest_frame_.empty()) {
        return false;
    }

    frame = latest_frame_.clone();
    return true;
}

std::vector<uint8_t> CameraCapture::encodeToJpeg(const cv::Mat& frame, int jpeg_quality) {
    std::vector<uint8_t> buffer;
    
    if (frame.empty()) {
        return buffer;
    }

    // Set JPEG compression parameters
    std::vector<int> params = {
        cv::IMWRITE_JPEG_QUALITY, jpeg_quality
    };

    // Encode frame to JPEG
    if (!cv::imencode(".jpg", frame, buffer, params)) {
        LOG_ERROR("Failed to encode frame to JPEG");
        buffer.clear();
    }

    return buffer;
}
