#include "config_manager.hpp"
#include "logging.hpp"
#include <fstream>

bool ConfigManager::load(const std::string& config_path) {
    try {
        YAML::Node config = YAML::LoadFile(config_path);

        // Load server configuration
        if (config["server"]) {
            server_config_.port = config["server"]["port"].as<int>();
            server_config_.address = config["server"]["address"].as<std::string>();
        } else {
            LOG_ERROR("Server configuration not found in config file");
            return false;
        }

        // Load camera configurations (support both single camera and multiple cameras)
        if (config["cameras"]) {
            // Multiple cameras configuration
            for (const auto& cam : config["cameras"]) {
                CameraConfig cam_config;
                cam_config.id = cam["id"].as<std::string>();
                cam_config.device_id = cam["device_id"].as<int>();
                cam_config.width = cam["width"].as<int>();
                cam_config.height = cam["height"].as<int>();
                cam_config.fps = cam["fps"].as<int>();
                camera_configs_.push_back(cam_config);
            }
            LOG_INFO("Loaded ", camera_configs_.size(), " camera configurations");
        } else if (config["camera"]) {
            // Legacy single camera configuration
            CameraConfig cam_config;
            cam_config.id = "default";
            cam_config.device_id = config["camera"]["device_id"].as<int>();
            cam_config.width = config["camera"]["width"].as<int>();
            cam_config.height = config["camera"]["height"].as<int>();
            cam_config.fps = config["camera"]["fps"].as<int>();
            camera_configs_.push_back(cam_config);
            LOG_INFO("Loaded single camera configuration (legacy mode)");
        } else {
            LOG_ERROR("Camera configuration not found in config file");
            return false;
        }

        // Load stream configuration
        if (config["stream"]) {
            stream_config_.jpeg_quality = config["stream"]["jpeg_quality"].as<int>();
            stream_config_.max_clients = config["stream"]["max_clients"].as<int>();
        } else {
            LOG_ERROR("Stream configuration not found in config file");
            return false;
        }

        // Load motion detection configuration (optional)
        if (config["motion_detection"]) {
            motion_detection_config_.enabled = config["motion_detection"]["enabled"].as<bool>(true);
            motion_detection_config_.history = config["motion_detection"]["history"].as<int>(500);
            motion_detection_config_.var_threshold = config["motion_detection"]["var_threshold"].as<double>(16.0);
            motion_detection_config_.detect_shadows = config["motion_detection"]["detect_shadows"].as<bool>(true);
            motion_detection_config_.min_area = config["motion_detection"]["min_area"].as<int>(500);
            motion_detection_config_.threshold = config["motion_detection"]["threshold"].as<double>(25.0);
            motion_detection_config_.blur_size = config["motion_detection"]["blur_size"].as<int>(21);
            LOG_INFO("Motion detection configuration loaded");
        } else {
            // Default motion detection config
            motion_detection_config_.enabled = false;
            LOG_INFO("Motion detection not configured, using defaults (disabled)");
        }

        // Load recording configuration (optional)
        if (config["recording"]) {
            recording_config_.enabled = config["recording"]["enabled"].as<bool>(true);
            recording_config_.output_dir = config["recording"]["output_dir"].as<std::string>("./recordings");
            recording_config_.codec = config["recording"]["codec"].as<std::string>("avc1");
            recording_config_.min_duration_seconds = config["recording"]["min_duration_seconds"].as<int>(60);
            recording_config_.post_motion_buffer_seconds = config["recording"]["post_motion_buffer_seconds"].as<int>(5);
            recording_config_.filename_prefix = config["recording"]["filename_prefix"].as<std::string>("motion_");
            LOG_INFO("Recording configuration loaded");
        } else {
            // Default recording config
            recording_config_.enabled = false;
            LOG_INFO("Recording not configured, using defaults (disabled)");
        }

        LOG_INFO("Configuration loaded successfully from: ", config_path);
        return true;

    } catch (const YAML::Exception& e) {
        LOG_ERROR("Error loading configuration: ", e.what());
        return false;
    }
}
