#ifndef VIDEO_RECORDER_HPP
#define VIDEO_RECORDER_HPP

#include <opencv2/opencv.hpp>
#include <string>
#include <chrono>
#include <memory>
#include <mutex>

/**
 * @brief Video recorder with motion-based recording
 * 
 * This class records video to disk when motion is detected, ensuring
 * a minimum recording duration. It automatically manages file creation,
 * recording, and proper cleanup.
 */
class VideoRecorder {
public:
    /**
     * @brief Configuration for video recording
     */
    struct Config {
        std::string output_dir = "./recordings";  // Output directory
        std::string codec = "avc1";               // Video codec (H264: avc1, MJPEG: MJPG)
        int min_duration_seconds = 60;            // Minimum recording duration (default: 1 minute)
        int post_motion_buffer_seconds = 5;       // Continue recording N seconds after last motion
        std::string filename_prefix = "motion_";  // Prefix for generated filenames
    };

    /**
     * @brief Recording state
     */
    enum class State {
        IDLE,           // Not recording
        RECORDING,      // Currently recording
        FINALIZING      // Finishing up minimum duration
    };

    /**
     * @brief Constructor
     */
    VideoRecorder();

    /**
     * @brief Destructor
     */
    ~VideoRecorder();

    /**
     * @brief Initialize recorder with configuration
     * @param config Recorder configuration
     * @param width Frame width
     * @param height Frame height
     * @param fps Frames per second
     * @return true if initialized successfully
     */
    bool initialize(const Config& config, int width, int height, int fps);

    /**
     * @brief Process a frame and record if necessary
     * @param frame Frame to record
     * @param has_motion Whether motion is detected in this frame
     * @return true if frame was recorded
     */
    bool processFrame(const cv::Mat& frame, bool has_motion);

    /**
     * @brief Check if currently recording
     * @return true if recording
     */
    bool isRecording() const { return state_ != State::IDLE; }

    /**
     * @brief Get current recording state
     * @return Current state
     */
    State getState() const { return state_; }

    /**
     * @brief Get current recording duration in seconds
     * @return Duration in seconds (0 if not recording)
     */
    double getRecordingDuration() const;

    /**
     * @brief Force stop current recording
     */
    void stopRecording();

    /**
     * @brief Get the path of the last saved recording
     * @return Path to last recording file
     */
    std::string getLastRecordingPath() const { return last_recording_path_; }

private:
    Config config_;
    cv::VideoWriter writer_;
    State state_;
    
    int width_;
    int height_;
    int fps_;
    
    std::chrono::steady_clock::time_point recording_start_time_;
    std::chrono::steady_clock::time_point last_motion_time_;
    
    std::string current_recording_path_;
    std::string last_recording_path_;
    
    mutable std::mutex mutex_;
    bool initialized_;

    /**
     * @brief Start a new recording
     * @return true if started successfully
     */
    bool startRecording();

    /**
     * @brief Finalize and close current recording
     */
    void finalizeRecording();

    /**
     * @brief Generate a unique filename with timestamp
     * @return Generated filename
     */
    std::string generateFilename() const;

    /**
     * @brief Ensure output directory exists
     * @return true if directory exists or was created
     */
    bool ensureOutputDirectory() const;

    /**
     * @brief Check if minimum duration requirement is met
     * @return true if minimum duration has passed
     */
    bool hasMetMinimumDuration() const;

    /**
     * @brief Check if post-motion buffer time has elapsed
     * @return true if buffer time has elapsed
     */
    bool hasPostMotionBufferElapsed() const;
};

#endif // VIDEO_RECORDER_HPP
