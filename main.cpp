#include <iostream>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>
#include "core/config_manager.hpp"
#include "camera/camera_capture.hpp"
#include "streaming/mjpeg_server.hpp"
#include "motion/motion_detector.hpp"
#include "recording/video_recorder.hpp"
#include "api/http_router.hpp"
#include "recording/recording_manager.hpp"
#include "api/api_handlers.hpp"

// Global flag for graceful shutdown
std::atomic<bool> running(true);

/**
 * @brief Signal handler for graceful shutdown
 */
void signalHandler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        std::cout << "\nReceived shutdown signal, stopping..." << std::endl;
        running = false;
    }
}

int main(int argc, char* argv[]) {
    std::cout << "Motion - MJPEG Streaming Server" << std::endl;
    std::cout << "================================" << std::endl;

    // Setup signal handlers
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    // Determine config file path
    std::string config_path = "config.yaml";
    if (argc > 1) {
        config_path = argv[1];
    }

    // Load configuration
    ConfigManager config;
    if (!config.load(config_path)) {
        std::cerr << "Failed to load configuration from: " << config_path << std::endl;
        return 1;
    }

    auto server_config = config.getServerConfig();
    auto camera_configs = config.getCameraConfigs();
    auto stream_config = config.getStreamConfig();
    auto motion_config = config.getMotionDetectionConfig();
    auto recording_config = config.getRecordingConfig();

    // Check if we have at least one camera configured
    if (camera_configs.empty()) {
        std::cerr << "No cameras configured in config file" << std::endl;
        return 1;
    }

    // For now, use the first camera
    const auto& camera_config = camera_configs[0];

    // Initialize camera
    std::cout << "\nInitializing camera..." << std::endl;
    CameraCapture camera;
    if (!camera.initialize(
        camera_config.device_id,
        camera_config.width,
        camera_config.height,
        camera_config.fps
    )) {
        std::cerr << "Failed to initialize camera" << std::endl;
        return 1;
    }

    // Start camera capture
    if (!camera.start()) {
        std::cerr << "Failed to start camera capture" << std::endl;
        return 1;
    }

    // Initialize motion detector if enabled
    std::unique_ptr<MotionDetector> motion_detector;
    if (motion_config.enabled) {
        std::cout << "\nInitializing motion detector..." << std::endl;
        motion_detector = std::make_unique<MotionDetector>();

        MotionDetector::Config md_config;
        md_config.history = motion_config.history;
        md_config.var_threshold = motion_config.var_threshold;
        md_config.detect_shadows = motion_config.detect_shadows;
        md_config.min_area = motion_config.min_area;
        md_config.threshold = motion_config.threshold;
        md_config.blur_size = motion_config.blur_size;

        motion_detector->initialize(md_config);
        std::cout << "Motion detector initialized" << std::endl;
    }

    // Initialize video recorder if enabled
    std::unique_ptr<VideoRecorder> video_recorder;
    if (recording_config.enabled && motion_config.enabled) {
        std::cout << "\nInitializing video recorder..." << std::endl;
        video_recorder = std::make_unique<VideoRecorder>();

        VideoRecorder::Config rec_config;
        rec_config.output_dir = recording_config.output_dir;
        rec_config.codec = recording_config.codec;
        rec_config.min_duration_seconds = recording_config.min_duration_seconds;
        rec_config.post_motion_buffer_seconds = recording_config.post_motion_buffer_seconds;
        rec_config.filename_prefix = recording_config.filename_prefix;

        if (!video_recorder->initialize(
            rec_config,
            camera_config.width,
            camera_config.height,
            camera_config.fps
        )) {
            std::cerr << "Failed to initialize video recorder" << std::endl;
            return 1;
        }
        std::cout << "Video recorder initialized" << std::endl;
    } else if (recording_config.enabled && !motion_config.enabled) {
        std::cout << "\nWarning: Recording is enabled but motion detection is disabled." << std::endl;
        std::cout << "Recording requires motion detection to be enabled." << std::endl;
    }

    // Initialize REST API components
    std::cout << "\nInitializing REST API..." << std::endl;

    // Create RecordingManager
    auto recording_manager = std::make_shared<RecordingManager>(recording_config.output_dir);

    // Create HttpRouter
    auto router = std::make_shared<HttpRouter>();

    // Create and register API handlers
    auto recordings_list_handler = std::make_shared<RecordingsListHandler>(recording_manager);
    auto recording_info_handler = std::make_shared<RecordingInfoHandler>(recording_manager);
    auto recording_stream_handler = std::make_shared<RecordingStreamHandler>(recording_manager);
    auto recording_delete_handler = std::make_shared<RecordingDeleteHandler>(recording_manager);
    auto recording_thumbnail_handler = std::make_shared<RecordingThumbnailHandler>(recording_manager);
    auto status_handler = std::make_shared<StatusHandler>(recording_manager);

    // Register API routes
    router->addRoute(http::verb::get, "/api/recordings", recordings_list_handler);
    router->addRoute(http::verb::get, "/api/recordings/{id}/info", recording_info_handler);
    router->addRoute(http::verb::get, "/api/recordings/{id}", recording_stream_handler);
    router->addRoute(http::verb::delete_, "/api/recordings/{id}", recording_delete_handler);
    router->addRoute(http::verb::get, "/api/recordings/{id}/thumbnail", recording_thumbnail_handler);
    router->addRoute(http::verb::get, "/api/status", status_handler);

    std::cout << "REST API initialized with " << 6 << " endpoints" << std::endl;

    // Initialize MJPEG server with REST API support
    std::cout << "\nInitializing MJPEG server..." << std::endl;
    MjpegServer server(
        server_config.address,
        server_config.port,
        stream_config.max_clients,
        router,
        recording_manager
    );

    if (!server.start()) {
        std::cerr << "Failed to start MJPEG server" << std::endl;
        camera.stop();
        return 1;
    }

    std::cout << "\nServer is running!" << std::endl;
    std::cout << "Stream URL: http://" << server_config.address
              << ":" << server_config.port << "/stream" << std::endl;
    std::cout << "REST API URL: http://" << server_config.address
              << ":" << server_config.port << "/api/" << std::endl;
    if (motion_config.enabled) {
        std::cout << "Motion detection: ENABLED" << std::endl;
    }
    if (recording_config.enabled && motion_config.enabled) {
        std::cout << "Video recording: ENABLED" << std::endl;
        std::cout << "Recording directory: " << recording_config.output_dir << std::endl;
    }
    std::cout << "Press Ctrl+C to stop..." << std::endl;

    // Main streaming loop
    cv::Mat frame;
    int frame_count = 0;
    int motion_count = 0;
    auto last_status_time = std::chrono::steady_clock::now();

    while (running) {
        // Get latest frame from camera
        if (camera.getLatestFrame(frame)) {
            bool has_motion = false;

            // Process frame through motion detector if enabled
            if (motion_detector) {
                has_motion = motion_detector->processFrame(frame);
                if (has_motion) {
                    motion_count++;
                }
            }

            // Process frame through video recorder if enabled
            if (video_recorder) {
                video_recorder->processFrame(frame, has_motion);
            }

            // Encode frame to JPEG
            auto jpeg_data = camera.encodeToJpeg(frame, stream_config.jpeg_quality);

            if (!jpeg_data.empty()) {
                // Broadcast frame to all connected clients
                server.broadcastFrame(camera_config.id, jpeg_data);
                frame_count++;
            }
        }

        // Print status every 5 seconds
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            now - last_status_time
        ).count();

        if (elapsed >= 5) {
            std::cout << "Status: " << frame_count << " frames sent, "
                      << server.getClientCount() << " client(s) connected";

            if (motion_detector) {
                std::cout << ", " << motion_count << " motion events";
            }

            if (video_recorder && video_recorder->isRecording()) {
                std::cout << ", RECORDING ("
                          << std::fixed << std::setprecision(1)
                          << video_recorder->getRecordingDuration()
                          << "s)";
            }

            std::cout << std::endl;

            frame_count = 0;
            motion_count = 0;
            last_status_time = now;
        }

        // Small delay to prevent busy waiting
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    // Cleanup
    std::cout << "\nShutting down..." << std::endl;

    // Stop video recorder first to finalize any ongoing recording
    if (video_recorder) {
        video_recorder->stopRecording();
    }

    server.stop();
    camera.stop();

    std::cout << "Server stopped successfully" << std::endl;
    return 0;
}
