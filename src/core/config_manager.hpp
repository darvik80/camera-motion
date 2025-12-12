#ifndef CONFIG_MANAGER_HPP
#define CONFIG_MANAGER_HPP

#include <string>
#include <memory>
#include <vector>
#include <yaml-cpp/yaml.h>

/**
 * @brief Configuration manager for reading YAML config
 */
class ConfigManager {
public:
    struct ServerConfig {
        int port;
        std::string address;
    };

    struct CameraConfig {
        std::string id;        // Camera identifier
        int device_id;
        int width;
        int height;
        int fps;
    };

    struct StreamConfig {
        int jpeg_quality;
        int max_clients;
    };

    struct MotionDetectionConfig {
        bool enabled;
        int history;
        double var_threshold;
        bool detect_shadows;
        int min_area;
        double threshold;
        int blur_size;
    };

    struct RecordingConfig {
        bool enabled;
        std::string output_dir;
        std::string codec;
        int min_duration_seconds;
        int post_motion_buffer_seconds;
        std::string filename_prefix;
    };

    /**
     * @brief Load configuration from YAML file
     * @param config_path Path to the configuration file
     * @return true if loaded successfully
     */
    bool load(const std::string& config_path);

    /**
     * @brief Get server configuration
     */
    const ServerConfig& getServerConfig() const { return server_config_; }

    /**
     * @brief Get camera configurations (list of all cameras)
     */
    const std::vector<CameraConfig>& getCameraConfigs() const { return camera_configs_; }

    /**
     * @brief Get stream configuration
     */
    const StreamConfig& getStreamConfig() const { return stream_config_; }

    /**
     * @brief Get motion detection configuration
     */
    const MotionDetectionConfig& getMotionDetectionConfig() const { return motion_detection_config_; }

    /**
     * @brief Get recording configuration
     */
    const RecordingConfig& getRecordingConfig() const { return recording_config_; }

private:
    ServerConfig server_config_;
    std::vector<CameraConfig> camera_configs_;
    StreamConfig stream_config_;
    MotionDetectionConfig motion_detection_config_;
    RecordingConfig recording_config_;
};

#endif // CONFIG_MANAGER_HPP
