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
      width_(640),
      height_(480),
      fps_(30),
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

bool LibCameraCapture::initialize(int camera_index, int width, int height, int fps) {
    if (is_initialized_) {
        LOG_ERROR("LibCamera already initialized");
        return false;
    }

    width_ = width;
    height_ = height;
    fps_ = fps;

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
    stream_config.pixelFormat = formats::YUYV;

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

void LibCameraCapture::requestComplete(Request *request) {
    if (request->status() == Request::RequestCancelled) {
        return;
    }

    // Get the buffer
    FrameBuffer *buffer = request->buffers().begin()->second;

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

    // YUYV обычно в одной плоскости
    const FrameBuffer::Plane &plane = planes[0];

    // Map the buffer
    void *mem = mmap(nullptr, plane.length, PROT_READ, MAP_SHARED,
                    plane.fd.get(), plane.offset);
    if (mem == MAP_FAILED) {
        LOG_ERROR("Failed to map YUYV buffer");
        return cv::Mat();
    }

    // Проверяем размер данных
    // YUYV: 2 байта на пиксель (Y0 U0 Y1 V0 Y2 U1 Y3 V1 ...)
    size_t expectedSize = static_cast<size_t>(width_ * height_ * 2);

    if (plane.length < expectedSize) {
        LOG_WARNING("YUYV buffer smaller than expected: "
                 , plane.length, " < ", expectedSize);
        // Можно продолжить с меньшим размером, но будем осторожны
    }

    // Создаем cv::Mat для YUYV данных
    // CV_8UC2: 2 байта на пиксель (Y и U/V чередуются)
    cv::Mat yuyv(height_, width_, CV_8UC2, mem);

    // Конвертируем YUYV в BGR
    cv::Mat bgr;
    cv::cvtColor(yuyv, bgr, cv::COLOR_YUV2BGR_YUYV);

    // Клонируем результат перед unmapping
    cv::Mat result = bgr.clone();

    // Unmap the buffer
    munmap(mem, plane.length);

    return result;
}

#endif // PLATFORM_LINUX
