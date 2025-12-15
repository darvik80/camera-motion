#include "multi_camera_manager.hpp"
#include "core/logging.hpp"

MultiCameraManager::~MultiCameraManager() {
    stopAll();
}

bool MultiCameraManager::addCamera(const CameraConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (cameras_.find(config.id) != cameras_.end()) {
        LOG_ERROR("Camera with ID '", config.id, "' already exists");
        return false;
    }

    auto camera = std::make_unique<CameraCapture>();
    if (!camera->initialize(config.device_id, config.width, config.height, config.fps, config.format)) {
        LOG_ERROR("Failed to initialize camera '", config.id, "' with device_id ", config.device_id);
        return false;
    }

    cameras_[config.id] = std::move(camera);

    // Set as default if it's the first camera
    if (default_camera_id_.empty()) {
        default_camera_id_ = config.id;
        LOG_INFO("Set default camera to: ", config.id);
    }

    LOG_INFO("Camera '", config.id, "' added successfully (device_id: ", config.device_id, ")");
    return true;
}

void MultiCameraManager::removeCamera(const std::string& camera_id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cameras_.find(camera_id);
    if (it != cameras_.end()) {
        it->second->stop();
        cameras_.erase(it);
        LOG_INFO("Camera '", camera_id, "' removed");

        // Update default camera if needed
        if (default_camera_id_ == camera_id) {
            default_camera_id_ = cameras_.empty() ? "" : cameras_.begin()->first;
            if (!default_camera_id_.empty()) {
                LOG_INFO("Default camera changed to: ", default_camera_id_);
            }
        }
    } else {
        LOG_ERROR("Camera '", camera_id, "' not found");
    }
}

bool MultiCameraManager::startCamera(const std::string& camera_id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cameras_.find(camera_id);
    if (it == cameras_.end()) {
        LOG_ERROR("Camera '", camera_id, "' not found");
        return false;
    }

    return it->second->start();
}

void MultiCameraManager::stopCamera(const std::string& camera_id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cameras_.find(camera_id);
    if (it != cameras_.end()) {
        it->second->stop();
    } else {
        LOG_ERROR("Camera '", camera_id, "' not found");
    }
}

void MultiCameraManager::startAll() {
    std::lock_guard<std::mutex> lock(mutex_);

    LOG_INFO("Starting all cameras (", cameras_.size(), " total)");
    for (auto& [id, camera] : cameras_) {
        if (camera->start()) {
            LOG_INFO("Camera '", id, "' started");
        } else {
            LOG_ERROR("Failed to start camera '", id, "'");
        }
    }
}

void MultiCameraManager::stopAll() {
    std::lock_guard<std::mutex> lock(mutex_);

    LOG_INFO("Stopping all cameras");
    for (auto& [id, camera] : cameras_) {
        camera->stop();
        LOG_INFO("Camera '", id, "' stopped");
    }
}

bool MultiCameraManager::getLatestFrame(const std::string& camera_id, cv::Mat& frame) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cameras_.find(camera_id);
    if (it == cameras_.end()) {
        LOG_ERROR("Camera '", camera_id, "' not found");
        return false;
    }

    return it->second->getLatestFrame(frame);
}

std::vector<uint8_t> MultiCameraManager::encodeToJpeg(const std::string& camera_id,
                                                       const cv::Mat& frame,
                                                       int quality) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cameras_.find(camera_id);
    if (it == cameras_.end()) {
        LOG_ERROR("Camera '", camera_id, "' not found");
        return std::vector<uint8_t>();
    }

    return it->second->encodeToJpeg(frame, quality);
}

std::vector<std::string> MultiCameraManager::getCameraList() const {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::string> list;
    list.reserve(cameras_.size());
    for (const auto& [id, _] : cameras_) {
        list.push_back(id);
    }
    return list;
}

bool MultiCameraManager::hasCamera(const std::string& camera_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cameras_.find(camera_id) != cameras_.end();
}

std::string MultiCameraManager::getDefaultCameraId() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return default_camera_id_;
}

size_t MultiCameraManager::getCameraCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cameras_.size();
}
