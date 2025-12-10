cmake_minimum_required(VERSION 3.15)
project(motion)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Boost 1.89.0 REQUIRED)
# Find packages (same for all platforms when using Conan)
#find_package(Boost REQUIRED COMPONENTS system thread log log_setup)
find_package(OpenCV REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(nlohmann_json REQUIRED)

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

# Source files
set(SOURCES
    main.cpp
    src/mjpeg_server.cpp
    src/camera_capture.cpp
    src/multi_camera_manager.cpp
    src/config_manager.cpp
    src/logging.cpp
    src/motion_detector.cpp
    src/video_recorder.cpp
    src/http_router.cpp
    src/recording_manager.cpp
    src/api_handlers.cpp
)

# Add libcamera support on Linux if available
if(UNIX AND NOT APPLE AND HAVE_LIBCAMERA)
    list(APPEND SOURCES src/libcamera_capture.cpp)
endif()

# Headers
set(HEADERS
    src/mjpeg_server.hpp
    src/camera_capture.hpp
    src/multi_camera_manager.hpp
    src/config_manager.hpp
    src/logging.hpp
    src/motion_detector.hpp
    src/video_recorder.hpp

    src/http_router.hpp
    src/recording_manager.hpp
    src/api_handlers.hpp
)

# Add libcamera header on Linux if available
if(UNIX AND NOT APPLE AND HAVE_LIBCAMERA)
    list(APPEND HEADERS src/libcamera_capture.hpp)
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
    yaml-cpp::yaml-cpp
    nlohmann_json::nlohmann_json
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