cmake_minimum_required(VERSION 3.15)
project(motion)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Platform-specific settings
if(APPLE)
    find_library(AVFOUNDATION_FRAMEWORK AVFoundation)
    find_library(COCOA_FRAMEWORK Cocoa)
    find_library(COREMEDIA_FRAMEWORK CoreMedia)
    find_library(COREVIDEO_FRAMEWORK CoreVideo)

    set(PLATFORM_LIBS
        ${AVFOUNDATION_FRAMEWORK}
        ${COCOA_FRAMEWORK}
        ${COREMEDIA_FRAMEWORK}
        ${COREVIDEO_FRAMEWORK}
    )
elseif(UNIX AND NOT APPLE)
    # Linux specific libraries
    find_package(PkgConfig REQUIRED)

    # Try to find libcamera
    pkg_check_modules(LIBCAMERA libcamera)
    find_package(Threads REQUIRED)

    if(LIBCAMERA_FOUND)
        message(STATUS "libcamera found: ${LIBCAMERA_VERSION}")
        set(PLATFORM_LIBS
            ${LIBCAMERA_LIBRARIES}
            Threads::Threads
        )
        set(HAVE_LIBCAMERA ON)
    else()
        message(WARNING "libcamera not found, will use V4L2/OpenCV fallback")
        set(PLATFORM_LIBS
            Threads::Threads
        )
        set(HAVE_LIBCAMERA OFF)
    endif()
elseif(WIN32)
    # Windows specific libraries
    set(PLATFORM_LIBS
        strmiids
        ole32
        oleaut32
        uuid
    )
endif()

# Find packages (same for all platforms when using Conan)
find_package(Boost REQUIRED COMPONENTS system thread log log_setup)
find_package(OpenCV REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(nlohmann_json REQUIRED)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SQLITE3 REQUIRED sqlite3)
#find_package(sqlite3 REQUIRED)

# Source files - organized by module
set(SOURCES
    main.cpp
    # Core
    src/core/config_manager.cpp
    src/core/logging.cpp
    # Camera
    src/camera/camera_capture.cpp
    src/camera/multi_camera_manager.cpp
    # Motion detection
    src/motion/motion_detector.cpp
    # Recording
    src/recording/video_recorder.cpp
    src/recording/recording_manager.cpp
    src/recording/recording_database.cpp
    # API
    src/api/http_router.cpp
    src/api/api_handlers.cpp
    # Streaming
    src/streaming/mjpeg_server.cpp
    src/streaming/http_client_handler.cpp
    src/streaming/mjpeg_streamer.cpp
    src/streaming/connection_manager.cpp
    src/streaming/frame_broadcaster.cpp
)

# Add libcamera support on Linux if available
if(UNIX AND NOT APPLE AND HAVE_LIBCAMERA)
    list(APPEND SOURCES src/camera/libcamera_capture.cpp)
endif()

# Headers - organized by module
set(HEADERS
    # Core
    src/core/config_manager.hpp
    src/core/logging.hpp
    # Camera
    src/camera/camera_capture.hpp
    src/camera/multi_camera_manager.hpp
    # Motion detection
    src/motion/motion_detector.hpp
    # Recording
    src/recording/video_recorder.hpp
    src/recording/recording_manager.hpp
    # API
    src/api/http_router.hpp
    src/api/api_handlers.hpp
    # Streaming
    src/streaming/mjpeg_server.hpp
    src/streaming/http_client_handler.hpp
    src/streaming/mjpeg_streamer.hpp
    src/streaming/connection_manager.hpp
    src/streaming/frame_broadcaster.hpp
)

# Add libcamera header on Linux if available
if(UNIX AND NOT APPLE AND HAVE_LIBCAMERA)
    list(APPEND HEADERS src/camera/libcamera_capture.hpp)
endif()

# Add executable
add_executable(motion ${SOURCES} ${HEADERS})

# Include directories
target_include_directories(motion PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Link libraries (using Conan-provided targets)
target_link_libraries(motion PRIVATE
    ${PLATFORM_LIBS}
    Boost::thread
    Boost::log
    Boost::log_setup
    ${OpenCV_LIBS}
    yaml-cpp
    nlohmann_json::nlohmann_json
    sqlite3
)

# Platform-specific compile definitions
if(APPLE)
    target_compile_definitions(motion PRIVATE PLATFORM_MACOS)
elseif(UNIX AND NOT APPLE)
    target_compile_definitions(motion PRIVATE PLATFORM_LINUX)

    # Add libcamera support if available
    if(HAVE_LIBCAMERA)
        target_compile_definitions(motion PRIVATE HAVE_LIBCAMERA)
        target_include_directories(motion PRIVATE ${LIBCAMERA_INCLUDE_DIRS})
        target_link_directories(motion PRIVATE ${LIBCAMERA_LIBRARY_DIRS})
    endif()
elseif(WIN32)
    target_compile_definitions(motion PRIVATE PLATFORM_WINDOWS)
endif()

# Enable warnings
if(MSVC)
    target_compile_options(motion PRIVATE /W4)
else()
    target_compile_options(motion PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Installation rules
install(TARGETS motion
    RUNTIME DESTINATION bin
)

# Install configuration file
install(FILES config.yaml
    DESTINATION etc/motion
)

# Install API documentation
install(FILES docs/api-documentation.yaml
    DESTINATION share/doc/motion
)

# CPack configuration for DEB package
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "motion")
set(CPACK_PACKAGE_VERSION_MAJOR "1")
set(CPACK_PACKAGE_VERSION_MINOR "0")
set(CPACK_PACKAGE_VERSION_PATCH "0")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Multi-camera motion detection and streaming system")
set(CPACK_PACKAGE_DESCRIPTION "Motion detection system with support for multiple cameras,
video recording, MJPEG streaming, and REST API for remote control and monitoring.")
set(CPACK_PACKAGE_VENDOR "motion-system")
set(CPACK_PACKAGE_CONTACT "ivan.kishchenko@lazada.com")

# DEB-specific settings
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Ivan Kishchenko <ivan.kishchenko@lazada.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "video")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")

# Automatically detect architecture for Debian package
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "arm64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "i686|i386")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "i386")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "armv7")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armhf")
else()
    # Fallback to system processor name if not recognized
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE ${CMAKE_SYSTEM_PROCESSOR})
    message(WARNING "Unknown architecture: ${CMAKE_SYSTEM_PROCESSOR}, using as-is")
endif()

message(STATUS "Building DEB package for architecture: ${CPACK_DEBIAN_PACKAGE_ARCHITECTURE}")

# Automatically detect dependencies
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

# Additional dependencies that might not be auto-detected
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libboost-system1.74.0 | libboost-system1.81.0 | libboost-system1.83.0, \
libboost-thread1.74.0 | libboost-thread1.81.0 | libboost-thread1.83.0, \
libboost-log1.74.0 | libboost-log1.81.0 | libboost-log1.83.0, \
libopencv-core4.5 | libopencv-core4.6 | libopencv-core4.8, \
libopencv-imgproc4.5 | libopencv-imgproc4.6 | libopencv-imgproc4.8, \
libopencv-videoio4.5 | libopencv-videoio4.6 | libopencv-videoio4.8, \
libyaml-cpp0.7 | libyaml-cpp0.8, \
libsqlite3-0")

# DEB package filename format
set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")

# Include CPack module
include(CPack)