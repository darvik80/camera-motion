#include "recording_manager.hpp"
#include "recording_database.hpp"
#include "core/logging.hpp"
#include <algorithm>
#include <regex>
#include <iomanip>
#include <sstream>

RecordingManager::RecordingManager(const std::string& recordings_dir)
    : recordings_dir_(recordings_dir),
      database_(std::make_unique<RecordingDatabase>(recordings_dir_ + "/recordings.db")) {

    // Ensure recordings directory exists
    if (!fs::exists(recordings_dir_)) {
        fs::create_directories(recordings_dir_);
        LOG_INFO("Created recordings directory: ", recordings_dir_);
    }

    // Initialize database
    if (!database_->initialize()) {
        LOG_ERROR("Failed to initialize recording database, using fallback cache");
        database_.reset(); // Disable database, use cache as fallback
    }

    // Initial scan
    scanRecordings();
}

RecordingManager::~RecordingManager() = default;

std::vector<RecordingInfo> RecordingManager::getRecordings(const RecordingQuery& query) {
    std::lock_guard<std::mutex> lock(cache_mutex_);

    if (needsRefresh()) {
        scanRecordings();
    }

    // Try to get from database first
    if (database_) {
        try {
            return database_->getRecordings(query);
        } catch (const std::exception& e) {
            LOG_WARNING("Failed to get recordings from database, using cache: ", e.what());
        }
    }

    // Fallback to cache
    auto recordings = recordings_cache_;
    sortRecordings(recordings, query);
    return applyPagination(recordings, query);
}

std::unique_ptr<RecordingInfo> RecordingManager::getRecording(const std::string& recording_id) {
    std::lock_guard<std::mutex> lock(cache_mutex_);

    if (needsRefresh()) {
        scanRecordings();
    }

    // Try to get from database first
    if (database_) {
        try {
            return database_->getRecording(recording_id);
        } catch (const std::exception& e) {
            LOG_WARNING("Failed to get recording from database, using cache: ", e.what());
        }
    }

    // Fallback to cache
    auto it = std::find_if(recordings_cache_.begin(), recordings_cache_.end(),
        [&recording_id](const RecordingInfo& info) {
            return info.id == recording_id;
        });

    if (it != recordings_cache_.end()) {
        return std::make_unique<RecordingInfo>(*it);
    }

    return nullptr;
}

bool RecordingManager::deleteRecording(const std::string& recording_id) {
    std::string filepath = getRecordingPath(recording_id);
    if (filepath.empty()) {
        return false;
    }

    try {
        if (fs::remove(filepath)) {
            LOG_INFO("Deleted recording: ", recording_id);

            // Remove from database
            if (database_) {
                if (!database_->deleteRecording(recording_id)) {
                    LOG_WARNING("Failed to delete recording from database: ", recording_id);
                }
            }

            // Remove from cache with lock protection
            std::lock_guard<std::mutex> lock(cache_mutex_);
            recordings_cache_.erase(
                std::remove_if(recordings_cache_.begin(), recordings_cache_.end(),
                    [&recording_id](const RecordingInfo& info) {
                        return info.id == recording_id;
                    }),
                recordings_cache_.end()
            );
            return true;
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to delete recording ", recording_id, ": ", e.what());
    }

    return false;
}

std::string RecordingManager::getRecordingPath(const std::string& recording_id) {
    auto recording = getRecording(recording_id);
    if (recording) {
        return recording->filepath;
    }
    return "";
}

std::vector<uint8_t> RecordingManager::generateThumbnail(const std::string& recording_id,
                                                        double time_seconds,
                                                        int width,
                                                        int height) {
    std::string filepath = getRecordingPath(recording_id);
    if (filepath.empty()) {
        return {};
    }

    try {
        cv::VideoCapture cap(filepath);
        if (!cap.isOpened()) {
            LOG_ERROR("Failed to open video for thumbnail: ", filepath);
            return {};
        }

        // Seek to specified time
        double fps = cap.get(cv::CAP_PROP_FPS);
        int frame_number = static_cast<int>(time_seconds * fps);
        cap.set(cv::CAP_PROP_POS_FRAMES, frame_number);

        cv::Mat frame;
        if (!cap.read(frame) || frame.empty()) {
            // If seeking fails, try to get first frame
            cap.set(cv::CAP_PROP_POS_FRAMES, 0);
            if (!cap.read(frame) || frame.empty()) {
                LOG_ERROR("Failed to read frame for thumbnail: ", filepath);
                return {};
            }
        }

        // Resize frame
        cv::Mat thumbnail;
        cv::resize(frame, thumbnail, cv::Size(width, height));

        // Encode to JPEG
        std::vector<uint8_t> buffer;
        std::vector<int> params = {cv::IMWRITE_JPEG_QUALITY, 85};
        if (!cv::imencode(".jpg", thumbnail, buffer, params)) {
            LOG_ERROR("Failed to encode thumbnail to JPEG");
            return {};
        }

        return buffer;

    } catch (const std::exception& e) {
        LOG_ERROR("Exception generating thumbnail: ", e.what());
        return {};
    }
}

bool RecordingManager::recordingExists(const std::string& recording_id) {
    // Try database first
    if (database_) {
        try {
            return database_->recordingExists(recording_id);
        } catch (const std::exception& e) {
            LOG_WARNING("Failed to check recording existence in database: ", e.what());
        }
    }

    // Fallback to cache
    return getRecording(recording_id) != nullptr;
}

size_t RecordingManager::getTotalCount() {
    std::lock_guard<std::mutex> lock(cache_mutex_);

    if (needsRefresh()) {
        scanRecordings();
    }

    // Try to get from database first
    if (database_) {
        try {
            return database_->getTotalCount();
        } catch (const std::exception& e) {
            LOG_WARNING("Failed to get count from database, using cache: ", e.what());
        }
    }

    // Fallback to cache
    return recordings_cache_.size();
}

void RecordingManager::refresh() {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    scanRecordings();
}

void RecordingManager::scanRecordings() {
    recordings_cache_.clear();

    try {
        if (!fs::exists(recordings_dir_)) {
            LOG_WARNING("Recordings directory does not exist: ", recordings_dir_);
            return;
        }

        for (const auto& entry : fs::directory_iterator(recordings_dir_)) {
            if (entry.is_regular_file()) {
                auto ext = entry.path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

                if (ext == ".mp4" || ext == ".avi" || ext == ".mov") {
                    try {
                        auto info = extractMetadata(entry.path());

                        // Add to database
                        if (database_) {
                            if (!database_->upsertRecording(info)) {
                                LOG_WARNING("Failed to add recording to database: ", info.id);
                            }
                        }

                        recordings_cache_.push_back(info);
                    } catch (const std::exception& e) {
                        LOG_WARNING("Failed to extract metadata from ", 
                                   entry.path().string(), ": ", e.what());
                    }
                }
            }
        }
        
        last_scan_ = std::chrono::steady_clock::now();
        LOG_INFO("Scanned recordings directory, found ", recordings_cache_.size(), " recordings");
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to scan recordings directory: ", e.what());
    }
}

RecordingInfo RecordingManager::extractMetadata(const fs::path& filepath) {
    RecordingInfo info;
    info.filename = filepath.filename().string();
    info.id = filepath.stem().string(); // Filename without extension
    info.filepath = filepath.string();
    
    // Get file size
    info.size_bytes = fs::file_size(filepath);
    
    // Check if file is currently being written (modified within last 5 seconds)
    auto last_write_time = fs::last_write_time(filepath);
    auto now = fs::file_time_type::clock::now();
    auto time_since_write = std::chrono::duration_cast<std::chrono::seconds>(
        now - last_write_time
    );

    if (time_since_write.count() < 5) {
        // File is likely still being written, skip it
        throw std::runtime_error("File is currently being written");
    }

    // Parse timestamp from filename
    info.created_at = parseTimestamp(info.filename);

    // Extract video metadata using OpenCV
    cv::VideoCapture cap(filepath.string());
    if (!cap.isOpened()) {
        throw std::runtime_error("Could not open video file for metadata extraction");
    }

    info.width = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
    info.height = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    info.fps = cap.get(cv::CAP_PROP_FPS);

    // Validate essential metadata
    if (info.width == 0 || info.height == 0 || info.fps == 0) {
        throw std::runtime_error("Invalid video metadata: missing resolution or fps");
    }

    int frame_count = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_COUNT));
    if (info.fps > 0) {
        info.duration_seconds = frame_count / info.fps;
    } else {
        info.duration_seconds = 0.0;
    }

    // Try to determine codec
    int fourcc = static_cast<int>(cap.get(cv::CAP_PROP_FOURCC));
    if (fourcc != 0) {
        char codec_chars[5] = {0};
        codec_chars[0] = fourcc & 0xFF;
        codec_chars[1] = (fourcc >> 8) & 0xFF;
        codec_chars[2] = (fourcc >> 16) & 0xFF;
        codec_chars[3] = (fourcc >> 24) & 0xFF;
        info.codec = std::string(codec_chars);
    } else {
        // No codec information available - file might be corrupted
        throw std::runtime_error("No codec information available");
    }
    
    return info;
}

std::chrono::system_clock::time_point RecordingManager::parseTimestamp(const std::string& filename) {
    // Parse format: motion_YYYYMMDD_HHMMSS_mmm.mp4
    std::regex timestamp_regex(R"(motion_(\d{8})_(\d{6})_(\d{3}))");
    std::smatch matches;
    
    if (std::regex_search(filename, matches, timestamp_regex)) {
        try {
            std::string date_str = matches[1].str();
            std::string time_str = matches[2].str();
            std::string ms_str = matches[3].str();
            
            std::tm tm = {};
            tm.tm_year = std::stoi(date_str.substr(0, 4)) - 1900;
            tm.tm_mon = std::stoi(date_str.substr(4, 2)) - 1;
            tm.tm_mday = std::stoi(date_str.substr(6, 2));
            tm.tm_hour = std::stoi(time_str.substr(0, 2));
            tm.tm_min = std::stoi(time_str.substr(2, 2));
            tm.tm_sec = std::stoi(time_str.substr(4, 2));
            
            auto time_point = std::chrono::system_clock::from_time_t(std::mktime(&tm));
            auto milliseconds = std::chrono::milliseconds(std::stoi(ms_str));
            
            return time_point + milliseconds;
            
        } catch (const std::exception& e) {
            LOG_WARNING("Failed to parse timestamp from filename: ", filename);
        }
    }
    
    // Fallback to file modification time
    return std::chrono::system_clock::now();
}

bool RecordingManager::needsRefresh() const {
    auto now = std::chrono::steady_clock::now();
    return (now - last_scan_) > CACHE_DURATION;
}

void RecordingManager::sortRecordings(std::vector<RecordingInfo>& recordings, const RecordingQuery& query) {
    if (query.sort == "date") {
        std::sort(recordings.begin(), recordings.end(),
            [&query](const RecordingInfo& a, const RecordingInfo& b) {
                if (query.order == "asc") {
                    return a.created_at < b.created_at;
                } else {
                    return a.created_at > b.created_at;
                }
            });
    } else if (query.sort == "size") {
        std::sort(recordings.begin(), recordings.end(),
            [&query](const RecordingInfo& a, const RecordingInfo& b) {
                if (query.order == "asc") {
                    return a.size_bytes < b.size_bytes;
                } else {
                    return a.size_bytes > b.size_bytes;
                }
            });
    } else if (query.sort == "duration") {
        std::sort(recordings.begin(), recordings.end(),
            [&query](const RecordingInfo& a, const RecordingInfo& b) {
                if (query.order == "asc") {
                    return a.duration_seconds < b.duration_seconds;
                } else {
                    return a.duration_seconds > b.duration_seconds;
                }
            });
    }
}

std::vector<RecordingInfo> RecordingManager::applyPagination(const std::vector<RecordingInfo>& recordings,
                                                           const RecordingQuery& query) {
    if (query.offset >= static_cast<int>(recordings.size())) {
        return {};
    }
    
    auto start = recordings.begin() + query.offset;
    auto end = recordings.end();
    
    if (query.limit > 0 && query.offset + query.limit < static_cast<int>(recordings.size())) {
        end = start + query.limit;
    }
    
    return std::vector<RecordingInfo>(start, end);
}
