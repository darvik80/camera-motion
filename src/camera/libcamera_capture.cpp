#ifdef PLATFORM_LINUX

#include "libcamera_capture.hpp"
#include "core/logging.hpp"
#include <libcamera/control_ids.h>
#include <libcamera/property_ids.h>
#include <sys/mman.h>
#include <cstring>

using namespace libcamera;

LibCameraCapture::LibCameraCapture()
    : stream_(nullptr),
      frame_available_(false),
      jpeg_data_available_(false),
      width_(640),
      height_(480),
      fps_(30),
      pixel_format_(CameraPixelFormat::AUTO),
      is_initialized_(false),
      is_capturing_(false) {
}

LibCameraCapture::~LibCameraCapture() {
    stop();

    if (camera_) {
        camera_->release();
        camera_.reset();
    }

    if (camera_manager_) {
        camera_manager_->stop();
        camera_manager_.reset();
    }
}

bool LibCameraCapture::initialize(int camera_index, int width, int height, int fps,
                                   CameraPixelFormat format) {
    if (is_initialized_) {
        LOG_ERROR("LibCamera already initialized");
        return false;
    }

    width_ = width;
    height_ = height;
    fps_ = fps;
    pixel_format_ = format;

    // Initialize camera manager
    camera_manager_ = std::make_unique<CameraManager>();
    int ret = camera_manager_->start();
    if (ret) {
        LOG_ERROR("Failed to start camera manager: ", ret);
        return false;
    }

    // Get list of cameras
    auto cameras = camera_manager_->cameras();
    if (cameras.empty()) {
        LOG_ERROR("No cameras available");
        return false;
    }

    // Check if requested camera index is valid
    if (camera_index >= static_cast<int>(cameras.size())) {
        LOG_ERROR("Camera index ", camera_index, " out of range (available: ", cameras.size(), ")");
        return false;
    }

    // Get the camera
    camera_ = camera_manager_->get(cameras[camera_index]->id());
    if (!camera_) {
        LOG_ERROR("Failed to get camera");
        return false;
    }

    // Acquire the camera
    ret = camera_->acquire();
    if (ret) {
        LOG_ERROR("Failed to acquire camera: ", ret);
        return false;
    }

    // Generate camera configuration
    config_ = camera_->generateConfiguration({StreamRole::Viewfinder});
    if (!config_) {
        LOG_ERROR("Failed to generate camera configuration");
        return false;
    }

    // Configure the stream
    StreamConfiguration &stream_config = config_->at(0);
    stream_config.size = { width_, height_ };

    // Select pixel format based on preference and camera support
    const auto& supportedFormats = stream_config.formats().pixelformats();

    // Helper lambda to check if format is supported
    auto isFormatSupported = [&supportedFormats](const PixelFormat& fmt) {
        return std::find(supportedFormats.begin(), supportedFormats.end(), fmt) != supportedFormats.end();
    };

    // Select format based on user preference
    bool formatSelected = false;

    switch (pixel_format_) {
        case CameraPixelFormat::MJPEG:
            if (isFormatSupported(formats::MJPEG)) {
                stream_config.pixelFormat = formats::MJPEG;
                libcamera_format_ = formats::MJPEG;
                formatSelected = true;
                LOG_INFO("Selected MJPEG format");
            }
            break;

        case CameraPixelFormat::YUYV:
            if (isFormatSupported(formats::YUYV)) {
                stream_config.pixelFormat = formats::YUYV;
                libcamera_format_ = formats::YUYV;
                formatSelected = true;
                LOG_INFO("Selected YUYV format");
            }
            break;

        case CameraPixelFormat::RGB888:
            if (isFormatSupported(formats::RGB888)) {
                stream_config.pixelFormat = formats::RGB888;
                libcamera_format_ = formats::RGB888;
                formatSelected = true;
                LOG_INFO("Selected RGB888 format");
            } else if (isFormatSupported(formats::BGR888)) {
                stream_config.pixelFormat = formats::BGR888;
                libcamera_format_ = formats::BGR888;
                formatSelected = true;
                LOG_INFO("Selected BGR888 format (alternative to RGB888)");
            }
            break;

        case CameraPixelFormat::YUV420:
            if (isFormatSupported(formats::YUV420)) {
                stream_config.pixelFormat = formats::YUV420;
                libcamera_format_ = formats::YUV420;
                formatSelected = true;
                LOG_INFO("Selected YUV420 format");
            }
            break;

        case CameraPixelFormat::AUTO:
            // Try formats in order of preference: MJPEG (efficient) -> YUYV -> RGB -> YUV420
            if (isFormatSupported(formats::MJPEG)) {
                stream_config.pixelFormat = formats::MJPEG;
                libcamera_format_ = formats::MJPEG;
                pixel_format_ = CameraPixelFormat::MJPEG;
                LOG_INFO("Auto-selected MJPEG format");
            } else if (isFormatSupported(formats::YUYV)) {
                stream_config.pixelFormat = formats::YUYV;
                libcamera_format_ = formats::YUYV;
                pixel_format_ = CameraPixelFormat::YUYV;
                LOG_INFO("Auto-selected YUYV format");
            } else if (isFormatSupported(formats::RGB888)) {
                stream_config.pixelFormat = formats::RGB888;
                libcamera_format_ = formats::RGB888;
                pixel_format_ = CameraPixelFormat::RGB888;
                LOG_INFO("Auto-selected RGB888 format");
            } else if (isFormatSupported(formats::YUV420)) {
                stream_config.pixelFormat = formats::YUV420;
                libcamera_format_ = formats::YUV420;
                pixel_format_ = CameraPixelFormat::YUV420;
                LOG_INFO("Auto-selected YUV420 format");
            }
            formatSelected = true;
            break;
    }

    // Fallback to YUYV if requested format not available
    if (!formatSelected) {
        LOG_WARNING("Requested format not supported, falling back to YUYV");
        if (isFormatSupported(formats::YUYV)) {
            stream_config.pixelFormat = formats::YUYV;
            libcamera_format_ = formats::YUYV;
            pixel_format_ = CameraPixelFormat::YUYV;
        } else if (!supportedFormats.empty()) {
            // Use first available format as last resort
            stream_config.pixelFormat = supportedFormats[0];
            libcamera_format_ = supportedFormats[0];
            LOG_WARNING("Using first available format: ", supportedFormats[0].toString());
        } else {
            LOG_ERROR("No supported formats found");
            return false;
        }
    }

    // Validate configuration
    CameraConfiguration::Status validation = config_->validate();
    if (validation == CameraConfiguration::Invalid) {
        LOG_ERROR("Camera configuration invalid");
        return false;
    }

    if (validation == CameraConfiguration::Adjusted) {
        LOG_WARNING("Camera configuration adjusted");
        LOG_INFO("Adjusted resolution: ",
                 stream_config.size.width, "x", stream_config.size.height);
        width_ = stream_config.size.width;
        height_ = stream_config.size.height;
    }

    // Apply configuration
    ret = camera_->configure(config_.get());
    if (ret) {
        LOG_ERROR("Failed to configure camera: ", ret);
        return false;
    }

    // Allocate buffers
    stream_ = stream_config.stream();
    allocator_ = std::make_unique<FrameBufferAllocator>(camera_);
    ret = allocator_->allocate(stream_);
    if (ret < 0) {
        LOG_ERROR("Failed to allocate buffers: ", ret);
        return false;
    }

    LOG_INFO("Supported formats for stream:");
    for (const auto &fmt : stream_->configuration().formats().pixelformats()) {
        LOG_INFO("  - ", fmt.toString());
    }
    //

    LOG_INFO("Allocated ", ret, " buffers for stream");

    // Create requests
    const std::vector<std::unique_ptr<FrameBuffer>> &buffers = allocator_->buffers(stream_);
    for (const std::unique_ptr<FrameBuffer> &buffer : buffers) {
        std::unique_ptr<Request> request = camera_->createRequest();
        if (!request) {
            LOG_ERROR("Failed to create request");
            return false;
        }

        ret = request->addBuffer(stream_, buffer.get());
        if (ret < 0) {
            LOG_ERROR("Failed to add buffer to request: ", ret);
            return false;
        }

        // Store the request
        requests_[buffer.get()] = std::move(request);
    }

    // Set frame rate
    // ControlList controls;
    // int64_t frame_time = 1000000 / fps_; // microseconds
    // controls.set(controls::FrameDurationLimits,
    //              libcamera::Span<const int64_t, 2>({frame_time, frame_time}));
    // camera_->start(&controls);

    is_initialized_ = true;

    LOG_INFO("LibCamera initialized successfully");
    LOG_INFO("  Camera: ", camera_->id());
    LOG_INFO("  Resolution: ", width_, "x", height_);
    LOG_INFO("  FPS: ", fps_);

    LOG_INFO("Actual configured format: ", stream_config.pixelFormat);

    return true;
}

bool LibCameraCapture::start() {
    if (!is_initialized_) {
        LOG_ERROR("LibCamera not initialized");
        return false;
    }

    if (is_capturing_) {
        LOG_ERROR("LibCamera already capturing");
        return false;
    }

    // Set up request completed callback
    camera_->requestCompleted.connect(this, &LibCameraCapture::requestComplete);

    // Start camera
    int ret = camera_->start();
    if (ret) {
        LOG_ERROR("Failed to start camera: ", ret);
        return false;
    }

    // Queue all requests
    for (auto &[buffer, request] : requests_) {
        ret = camera_->queueRequest(request.get());
        if (ret < 0) {
            LOG_ERROR("Failed to queue request: ", ret);
            camera_->stop();
            return false;
        }
    }

    is_capturing_ = true;
    LOG_INFO("LibCamera capture started");

    return true;
}

void LibCameraCapture::stop() {
    if (!is_capturing_) {
        return;
    }

    is_capturing_ = false;

    if (camera_) {
        camera_->stop();
        camera_->requestCompleted.disconnect(this, &LibCameraCapture::requestComplete);
    }

    LOG_INFO("LibCamera capture stopped");
}

bool LibCameraCapture::getLatestFrame(cv::Mat& frame) {
    std::unique_lock<std::mutex> lock(frame_mutex_);

    if (!frame_available_ || latest_frame_.empty()) {
        return false;
    }

    frame = latest_frame_.clone();
    return true;
}

bool LibCameraCapture::getLatestJpegData(std::vector<uint8_t>& jpeg_data) {
    std::unique_lock<std::mutex> lock(frame_mutex_);

    if (!jpeg_data_available_ || latest_jpeg_data_.empty()) {
        return false;
    }

    jpeg_data = latest_jpeg_data_;
    return true;
}

void LibCameraCapture::requestComplete(Request *request) {
    if (request->status() == Request::RequestCancelled) {
        return;
    }

    // Get the buffer
    FrameBuffer *buffer = request->buffers().begin()->second;

    // For MJPEG format, extract raw JPEG data for optimization
    if (pixel_format_ == CameraPixelFormat::MJPEG) {
        const auto &planes = buffer->planes();
        if (!planes.empty()) {
            const FrameBuffer::Plane &plane = planes[0];

            // Map the buffer to get JPEG data
            void *mem = mmap(nullptr, plane.length, PROT_READ, MAP_SHARED,
                           plane.fd.get(), plane.offset);
            if (mem != MAP_FAILED) {
                std::lock_guard<std::mutex> lock(frame_mutex_);

                // Store raw JPEG data
                latest_jpeg_data_.assign(
                    static_cast<uint8_t*>(mem),
                    static_cast<uint8_t*>(mem) + plane.length
                );
                jpeg_data_available_ = true;

                munmap(mem, plane.length);
            }
        }
    }

    // Convert to OpenCV Mat
    cv::Mat frame = convertToMat(buffer);

    if (!frame.empty()) {
        std::lock_guard<std::mutex> lock(frame_mutex_);
        latest_frame_ = frame;
        frame_available_ = true;
    }

    // Reuse the request
    request->reuse(Request::ReuseBuffers);
    if (is_capturing_) {
        camera_->queueRequest(request);
    }
}

cv::Mat LibCameraCapture::convertToMat(const FrameBuffer *buffer) {
    const auto &planes = buffer->planes();

    if (planes.empty()) {
        LOG_ERROR("No planes in buffer");
        return cv::Mat();
    }

    const FrameBuffer::Plane &plane = planes[0];

    // Map the buffer
    void *mem = mmap(nullptr, plane.length, PROT_READ, MAP_SHARED,
                    plane.fd.get(), plane.offset);
    if (mem == MAP_FAILED) {
        LOG_ERROR("Failed to map buffer");
        return cv::Mat();
    }

    cv::Mat result;

    // Handle different pixel formats
    switch (pixel_format_) {
        case CameraPixelFormat::MJPEG: {
            // Decode JPEG data
            std::vector<uint8_t> jpeg_data(
                static_cast<uint8_t*>(mem),
                static_cast<uint8_t*>(mem) + plane.length
            );
            result = cv::imdecode(jpeg_data, cv::IMREAD_COLOR);
            if (result.empty()) {
                LOG_ERROR("Failed to decode MJPEG frame");
            }
            break;
        }

        case CameraPixelFormat::YUYV: {
            // Check expected size for YUYV: 2 bytes per pixel
            size_t expectedSize = static_cast<size_t>(width_ * height_ * 2);
            if (plane.length < expectedSize) {
                LOG_WARNING("YUYV buffer smaller than expected: ",
                         plane.length, " < ", expectedSize);
            }

            // Create cv::Mat for YUYV data (CV_8UC2: 2 bytes per pixel)
            cv::Mat yuyv(height_, width_, CV_8UC2, mem);

            // Convert YUYV to BGR
            cv::Mat bgr;
            cv::cvtColor(yuyv, bgr, cv::COLOR_YUV2BGR_YUYV);
            result = bgr.clone();
            break;
        }

        case CameraPixelFormat::RGB888: {
            // RGB888: 3 bytes per pixel
            size_t expectedSize = static_cast<size_t>(width_ * height_ * 3);
            if (plane.length < expectedSize) {
                LOG_WARNING("RGB888 buffer smaller than expected: ",
                         plane.length, " < ", expectedSize);
            }

            cv::Mat rgb(height_, width_, CV_8UC3, mem);

            // Check if we have RGB or BGR based on libcamera format
            if (libcamera_format_ == formats::RGB888) {
                // Convert RGB to BGR (OpenCV uses BGR)
                cv::Mat bgr;
                cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
                result = bgr.clone();
            } else {
                // Already BGR888
                result = rgb.clone();
            }
            break;
        }

        case CameraPixelFormat::YUV420: {
            // YUV420: 1.5 bytes per pixel (Y plane + U/V planes)
            size_t expectedSize = static_cast<size_t>(width_ * height_ * 3 / 2);
            if (plane.length < expectedSize) {
                LOG_WARNING("YUV420 buffer smaller than expected: ",
                         plane.length, " < ", expectedSize);
            }

            // Create YUV420 image and convert to BGR
            cv::Mat yuv420(height_ * 3 / 2, width_, CV_8UC1, mem);
            cv::Mat bgr;
            cv::cvtColor(yuv420, bgr, cv::COLOR_YUV2BGR_I420);
            result = bgr.clone();
            break;
        }

        default:
            LOG_ERROR("Unsupported pixel format for conversion");
            break;
    }

    // Unmap the buffer
    munmap(mem, plane.length);

    return result;
}

#endif // PLATFORM_LINUX
