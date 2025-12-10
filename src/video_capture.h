#ifndef VIDEO_CAPTURE_H
#define VIDEO_CAPTURE_H

#include <opencv2/opencv.hpp>

class VideoCapture {
public:
    virtual ~VideoCapture() = default;
    
    /**
     * @brief Initialize the video capture device
     * @param deviceIndex Index of the camera device to use
     * @return true if initialization successful, false otherwise
     */
    virtual bool initialize(int deviceIndex = 0) = 0;
    
    /**
     * @brief Capture a single frame from the camera
     * @param frame Output frame captured from the camera
     * @return true if frame captured successfully, false otherwise
     */
    virtual bool captureFrame(cv::Mat& frame) = 0;
    
    /**
     * @brief Release the video capture device
     */
    virtual void release() = 0;
};

#endif // VIDEO_CAPTURE_H
