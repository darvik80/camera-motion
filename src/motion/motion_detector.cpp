#include "motion_detector.hpp"
#include "core/logging.hpp"
#include <vector>

MotionDetector::MotionDetector()
    : motion_detected_(false), 
      motion_percentage_(0.0),
      initialized_(false) {
}

void MotionDetector::initialize(const Config& config) {
    config_ = config;
    
    // Create MOG2 background subtractor
    bg_subtractor_ = cv::createBackgroundSubtractorMOG2(
        config_.history,
        config_.var_threshold,
        config_.detect_shadows
    );
    
    initialized_ = true;
    LOG_INFO("Motion detector initialized:");
    LOG_INFO("  History: ", config_.history, " frames");
    LOG_INFO("  Variance threshold: ", config_.var_threshold);
    LOG_INFO("  Min area: ", config_.min_area, " pixels");
    LOG_INFO("  Threshold: ", config_.threshold);
}

bool MotionDetector::processFrame(const cv::Mat& frame) {
    if (!initialized_) {
        LOG_ERROR("Motion detector not initialized");
        return false;
    }
    
    if (frame.empty()) {
        return false;
    }
    
    // Apply background subtraction
    cv::Mat fg_mask;
    bg_subtractor_->apply(frame, fg_mask);
    
    // Remove shadows (they are marked as 127 in MOG2)
    if (config_.detect_shadows) {
        cv::threshold(fg_mask, fg_mask, 200, 255, cv::THRESH_BINARY);
    }
    
    // Apply threshold
    cv::threshold(fg_mask, fg_mask, config_.threshold, 255, cv::THRESH_BINARY);
    
    // Apply morphological operations to remove noise
    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5));
    cv::morphologyEx(fg_mask, fg_mask, cv::MORPH_OPEN, kernel);
    cv::morphologyEx(fg_mask, fg_mask, cv::MORPH_CLOSE, kernel);
    
    // Apply Gaussian blur to reduce noise
    if (config_.blur_size > 0 && config_.blur_size % 2 == 1) {
        cv::GaussianBlur(fg_mask, fg_mask, cv::Size(config_.blur_size, config_.blur_size), 0);
        cv::threshold(fg_mask, fg_mask, 25, 255, cv::THRESH_BINARY);
    }
    
    // Store motion mask for potential visualization
    motion_mask_ = fg_mask.clone();
    
    // Find contours to detect significant motion
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(fg_mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    
    // Check if any contour is large enough to be considered motion
    motion_detected_ = false;
    double total_motion_area = 0.0;
    
    for (const auto& contour : contours) {
        double area = cv::contourArea(contour);
        if (area >= config_.min_area) {
            motion_detected_ = true;
            total_motion_area += area;
        }
    }
    
    // Calculate motion percentage
    if (frame.rows > 0 && frame.cols > 0) {
        double frame_area = frame.rows * frame.cols;
        motion_percentage_ = (total_motion_area / frame_area) * 100.0;
    }
    
    // Update last motion time if motion detected
    if (motion_detected_) {
        last_motion_time_ = std::chrono::steady_clock::now();
    }
    
    return motion_detected_;
}

bool MotionDetector::getMotionMask(cv::Mat& mask) const {
    if (motion_mask_.empty()) {
        return false;
    }
    
    mask = motion_mask_.clone();
    return true;
}

void MotionDetector::reset() {
    if (initialized_ && bg_subtractor_) {
        // Recreate background subtractor to reset the model
        bg_subtractor_ = cv::createBackgroundSubtractorMOG2(
            config_.history,
            config_.var_threshold,
            config_.detect_shadows
        );
        
        motion_detected_ = false;
        motion_percentage_ = 0.0;
        motion_mask_.release();
        
        LOG_INFO("Motion detector reset");
    }
}
