#ifndef MULTI_CAMERA_MANAGER_HPP
#define MULTI_CAMERA_MANAGER_HPP

#include "camera_capture.hpp"
#include <string>
#include <memory>
#include <map>
#include <vector>
#include <mutex>
#include <opencv2/opencv.hpp>

/**
 * @brief Manager for multiple camera instances
 * 
 * Manages multiple CameraCapture instances, allowing concurrent capture
 * from multiple cameras with independent configurations.
 */
class MultiCameraManager {
public:
    struct CameraConfig {
        std::string id;
        int device_id;
        int width;
        int height;
        int fps;
        int format;  // Pixel format for libcamera (0 = AUTO, 1 = YUYV, 2 = MJPEG, etc.)

        CameraConfig() : device_id(0), width(640), height(480), fps(30), format(0) {}
    };

    MultiCameraManager() = default;
    ~MultiCameraManager();

    // Prevent copying
    MultiCameraManager(const MultiCameraManager&) = delete;
    MultiCameraManager& operator=(const MultiCameraManager&) = delete;

    /**
     * @brief Add a camera to the manager
     * @param config Camera configuration
     * @return true if camera was added successfully
     */
    bool addCamera(const CameraConfig& config);

    /**
     * @brief Remove a camera from the manager
     * @param camera_id Camera identifier
     */
    void removeCamera(const std::string& camera_id);

    /**
     * @brief Start capturing from a specific camera
     * @param camera_id Camera identifier
     * @return true if started successfully
     */
    bool startCamera(const std::string& camera_id);

    /**
     * @brief Stop capturing from a specific camera
     * @param camera_id Camera identifier
     */
    void stopCamera(const std::string& camera_id);

    /**
     * @brief Start all cameras
     */
    void startAll();

    /**
     * @brief Stop all cameras
     */
    void stopAll();

    /**
     * @brief Get the latest frame from a specific camera
     * @param camera_id Camera identifier
     * @param frame Output frame
     * @return true if frame was retrieved successfully
     */
    bool getLatestFrame(const std::string& camera_id, cv::Mat& frame) const;

    /**
     * @brief Encode frame to JPEG
     * @param camera_id Camera identifier
     * @param frame Frame to encode
     * @param quality JPEG quality (1-100)
     * @return JPEG encoded data
     */
    std::vector<uint8_t> encodeToJpeg(const std::string& camera_id, 
                                      const cv::Mat& frame, 
                                      int quality) const;

    /**
     * @brief Get list of all camera IDs
     * @return Vector of camera identifiers
     */
    std::vector<std::string> getCameraList() const;

    /**
     * @brief Check if a camera exists
     * @param camera_id Camera identifier
     * @return true if camera exists
     */
    bool hasCamera(const std::string& camera_id) const;

    /**
     * @brief Get the default camera ID (first added camera)
     * @return Default camera ID or empty string if no cameras
     */
    std::string getDefaultCameraId() const;

    /**
     * @brief Get camera count
     * @return Number of cameras
     */
    size_t getCameraCount() const;

private:
    mutable std::mutex mutex_;
    std::map<std::string, std::unique_ptr<CameraCapture>> cameras_;
    std::string default_camera_id_;
};

#endif // MULTI_CAMERA_MANAGER_HPP
