#ifndef VIDEO_CAPTURE_FACTORY_H
#define VIDEO_CAPTURE_FACTORY_H

#include "video_capture.h"

class VideoCaptureFactory {
public:
    /**
     * @brief Create a platform-specific video capture instance
     * @return Pointer to a VideoCapture object
     */
    static std::unique_ptr<VideoCapture> create();
};

#endif // VIDEO_CAPTURE_FACTORY_H
