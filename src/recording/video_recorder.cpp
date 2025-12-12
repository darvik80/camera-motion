#include "video_recorder.hpp"
#include "core/logging.hpp"
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

VideoRecorder::VideoRecorder()
    : state_(State::IDLE),
      width_(0),
      height_(0),
      fps_(0),
      initialized_(false) {
}

VideoRecorder::~VideoRecorder() {
    stopRecording();
}

bool VideoRecorder::initialize(const Config& config, int width, int height, int fps) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    config_ = config;
    width_ = width;
    height_ = height;
    fps_ = fps;
    
    // Ensure output directory exists
    if (!ensureOutputDirectory()) {
        LOG_ERROR("Failed to create output directory: ", config_.output_dir);
        return false;
    }
    
    initialized_ = true;
    
    LOG_INFO("Video recorder initialized:");
    LOG_INFO("  Output directory: ", config_.output_dir);
    LOG_INFO("  Codec: ", config_.codec);
    LOG_INFO("  Resolution: ", width_, "x", height_);
    LOG_INFO("  FPS: ", fps_);
    LOG_INFO("  Min duration: ", config_.min_duration_seconds, " seconds");
    LOG_INFO("  Post-motion buffer: ", config_.post_motion_buffer_seconds, " seconds");
    
    return true;
}

bool VideoRecorder::processFrame(const cv::Mat& frame, bool has_motion) {
    if (!initialized_) {
        LOG_ERROR("Video recorder not initialized");
        return false;
    }
    
    if (frame.empty()) {
        return false;
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto now = std::chrono::steady_clock::now();
    
    // State machine for recording
    switch (state_) {
        case State::IDLE:
            // Start recording when motion is detected
            if (has_motion) {
                if (startRecording()) {
                    state_ = State::RECORDING;
                    last_motion_time_ = now;
                }
            }
            break;
            
        case State::RECORDING:
            // Update last motion time if motion detected
            if (has_motion) {
                last_motion_time_ = now;
            }
            
            // Check if we should transition to finalizing state
            // (minimum duration not met but no recent motion)
            if (!has_motion && !hasMetMinimumDuration() && hasPostMotionBufferElapsed()) {
                state_ = State::FINALIZING;
                LOG_INFO("Entering finalizing state - completing minimum duration");
            }
            
            // Check if we can stop recording
            // (minimum duration met and no recent motion)
            if (hasMetMinimumDuration() && hasPostMotionBufferElapsed()) {
                finalizeRecording();
                state_ = State::IDLE;
            }
            break;
            
        case State::FINALIZING:
            // In finalizing state, continue recording until minimum duration is met
            if (has_motion) {
                // Motion detected again, go back to recording state
                state_ = State::RECORDING;
                last_motion_time_ = now;
                LOG_INFO("Motion detected again - back to recording state");
            } else if (hasMetMinimumDuration()) {
                // Minimum duration met, finalize recording
                finalizeRecording();
                state_ = State::IDLE;
            }
            break;
    }
    
    // Write frame if we're recording or finalizing
    if (state_ != State::IDLE && writer_.isOpened()) {
        writer_.write(frame);
        return true;
    }
    
    return false;
}

bool VideoRecorder::startRecording() {
    current_recording_path_ = generateFilename();
    
    // Get codec fourcc
    int fourcc = cv::VideoWriter::fourcc(
        config_.codec[0],
        config_.codec[1],
        config_.codec[2],
        config_.codec[3]
    );
    
    // Open video writer
    writer_.open(current_recording_path_, fourcc, fps_, cv::Size(width_, height_), true);
    
    if (!writer_.isOpened()) {
        LOG_ERROR("Failed to open video writer: ", current_recording_path_);
        return false;
    }
    
    recording_start_time_ = std::chrono::steady_clock::now();
    last_motion_time_ = recording_start_time_;
    
    LOG_INFO("Started recording: ", current_recording_path_);
    return true;
}

void VideoRecorder::finalizeRecording() {
    if (writer_.isOpened()) {
        writer_.release();
        
        double duration = getRecordingDuration();
        last_recording_path_ = current_recording_path_;
        
        LOG_INFO("Recording saved: ", last_recording_path_);
        LOG_INFO("  Duration: ", std::fixed, std::setprecision(2), duration, " seconds");
        
        current_recording_path_.clear();
    }
}

void VideoRecorder::stopRecording() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (state_ != State::IDLE) {
        finalizeRecording();
        state_ = State::IDLE;
    }
}

double VideoRecorder::getRecordingDuration() const {
    if (state_ == State::IDLE) {
        return 0.0;
    }
    
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        now - recording_start_time_
    );
    
    return duration.count() / 1000.0;
}

std::string VideoRecorder::generateFilename() const {
    // Get current time
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()
    ) % 1000;
    
    // Format: motion_YYYYMMDD_HHMMSS_mmm.mp4
    std::stringstream ss;
    ss << config_.output_dir << "/"
       << config_.filename_prefix
       << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
       << "_" << std::setfill('0') << std::setw(3) << ms.count()
       << ".mp4";
    
    return ss.str();
}

bool VideoRecorder::ensureOutputDirectory() const {
    try {
        if (!fs::exists(config_.output_dir)) {
            fs::create_directories(config_.output_dir);
            LOG_INFO("Created output directory: ", config_.output_dir);
        }
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to create directory: ", e.what());
        return false;
    }
}

bool VideoRecorder::hasMetMinimumDuration() const {
    return getRecordingDuration() >= config_.min_duration_seconds;
}

bool VideoRecorder::hasPostMotionBufferElapsed() const {
    if (state_ == State::IDLE) {
        return true;
    }
    
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        now - last_motion_time_
    ).count();
    
    return elapsed >= config_.post_motion_buffer_seconds;
}
