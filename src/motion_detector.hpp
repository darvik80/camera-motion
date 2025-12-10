#ifndef MOTION_DETECTOR_HPP
#define MOTION_DETECTOR_HPP

#include <opencv2/opencv.hpp>
#include <opencv2/video/background_segm.hpp>
#include <memory>
#include <chrono>

/**
 * @brief Motion detection using background subtraction
 * 
 * This class detects motion in video frames using OpenCV's background
 * subtraction algorithms (MOG2). It can be configured with sensitivity
 * and minimum area thresholds to reduce false positives.
 */
class MotionDetector {
public:
    /**
     * @brief Configuration for motion detection
     */
    struct Config {
        int history = 500;              // Number of frames for background model
        double var_threshold = 16.0;    // Threshold for MOG2 algorithm
        bool detect_shadows = true;     // Whether to detect shadows
        int min_area = 500;             // Minimum contour area to detect motion
        double threshold = 25.0;        // Binary threshold for motion mask
        int blur_size = 21;             // Gaussian blur kernel size (must be odd)
    };

    /**
     * @brief Constructor
     */
    MotionDetector();

    /**
     * @brief Destructor
     */
    ~MotionDetector() = default;

    /**
     * @brief Initialize motion detector with configuration
     * @param config Motion detector configuration
     */
    void initialize(const Config& config);

    /**
     * @brief Process a frame and detect motion
     * @param frame Input frame to process
     * @return true if motion was detected
     */
    bool processFrame(const cv::Mat& frame);

    /**
     * @brief Check if motion is currently detected
     * @return true if motion is detected
     */
    bool hasMotion() const { return motion_detected_; }

    /**
     * @brief Get the motion mask (for visualization/debugging)
     * @param mask Output motion mask
     * @return true if mask is available
     */
    bool getMotionMask(cv::Mat& mask) const;

    /**
     * @brief Get the last time motion was detected
     * @return Time point of last motion detection
     */
    std::chrono::steady_clock::time_point getLastMotionTime() const {
        return last_motion_time_;
    }

    /**
     * @brief Reset the background model
     */
    void reset();

    /**
     * @brief Get motion percentage (0.0 to 100.0)
     * @return Percentage of frame with motion
     */
    double getMotionPercentage() const { return motion_percentage_; }

private:
    Config config_;
    cv::Ptr<cv::BackgroundSubtractorMOG2> bg_subtractor_;
    cv::Mat motion_mask_;
    bool motion_detected_;
    double motion_percentage_;
    std::chrono::steady_clock::time_point last_motion_time_;
    bool initialized_;
};

#endif // MOTION_DETECTOR_HPP
