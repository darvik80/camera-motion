#include "video_capture_factory.h"
#include "opencvdemo.h"

#ifdef __APPLE__
#include "opencvdemo.h" // Using OpenCV for now, but could use custom AVFoundation implementation
#elif __linux__
#include "libcamerademo.h"
#include "v4l2demo.h"
#elif _WIN32
#include "mediademo.h"
#include "opencvdemo.h" // Could also use DirectShow
#endif

std::unique_ptr<VideoCapture> VideoCaptureFactory::create() {
#ifdef __APPLE__
    return std::make_unique<OpenCVDemo>();
#elif __linux__
    // In a real implementation, you might want to check what's available
    // and choose accordingly. For now, we'll default to LibCamera if available,
    // otherwise fall back to V4L2
    return std::make_unique<LibCameraDemo>();
#elif _WIN32
    // On Windows, we could use Media Foundation or DirectShow
    // For now, defaulting to Media Foundation
    return std::make_unique<MediaDemo>();
#else
    // Fallback to OpenCV for unsupported platforms
    return std::make_unique<OpenCVDemo>();
#endif
}
