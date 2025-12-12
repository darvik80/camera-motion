#ifndef RECORDING_MANAGER_HPP
#define RECORDING_MANAGER_HPP

#include <string>
#include <vector>
#include <filesystem>
#include <chrono>
#include <mutex>
#include <memory>
#include <opencv2/opencv.hpp>

namespace fs = std::filesystem;

// Forward declaration
class RecordingDatabase;

/**
 * @brief Recording metadata structure
 */
struct RecordingInfo {
    std::string id;                    // Filename without extension
    std::string filename;              // Full filename
    std::string filepath;              // Full file path
    std::chrono::system_clock::time_point created_at;
    std::size_t size_bytes;            // File size in bytes
    double duration_seconds;           // Video duration
    int width;                         // Video width
    int height;                        // Video height
    double fps;                        // Frames per second
    std::string codec;                 // Video codec
};

/**
 * @brief Query parameters for recordings list
 */
struct RecordingQuery {
    int limit = 50;                    // Maximum number of results
    int offset = 0;                    // Offset for pagination
    std::string sort = "date";         // Sort field (date, size, duration)
    std::string order = "desc";        // Sort order (asc, desc)
};

/**
 * @brief Manager for video recordings
 * 
 * Provides functionality to list, access, and manage video recordings
 * stored on disk. Handles metadata extraction, file operations, and
 * thumbnail generation.
 */
class RecordingManager {
public:
    /**
     * @brief Constructor
     * @param recordings_dir Directory containing video recordings
     */
    explicit RecordingManager(const std::string& recordings_dir);

    /**
     * @brief Destructor
     */
    ~RecordingManager();

    /**
     * @brief Get list of recordings with optional filtering and pagination
     * @param query Query parameters
     * @return Vector of recording information
     */
    std::vector<RecordingInfo> getRecordings(const RecordingQuery& query = {});

    /**
     * @brief Get recording information by ID
     * @param recording_id Recording identifier (filename without extension)
     * @return Recording information or nullptr if not found
     */
    std::unique_ptr<RecordingInfo> getRecording(const std::string& recording_id);

    /**
     * @brief Delete recording by ID
     * @param recording_id Recording identifier
     * @return true if deleted successfully
     */
    bool deleteRecording(const std::string& recording_id);

    /**
     * @brief Get recording file path by ID
     * @param recording_id Recording identifier
     * @return File path or empty string if not found
     */
    std::string getRecordingPath(const std::string& recording_id);

    /**
     * @brief Generate thumbnail for recording
     * @param recording_id Recording identifier
     * @param time_seconds Time position in seconds (default: 1.0)
     * @param width Thumbnail width (default: 160)
     * @param height Thumbnail height (default: 120)
     * @return JPEG encoded thumbnail data
     */
    std::vector<uint8_t> generateThumbnail(const std::string& recording_id,
                                          double time_seconds = 1.0,
                                          int width = 160,
                                          int height = 120);

    /**
     * @brief Check if recording exists
     * @param recording_id Recording identifier
     * @return true if recording exists
     */
    bool recordingExists(const std::string& recording_id);

    /**
     * @brief Get total count of recordings
     * @return Total number of recordings
     */
    size_t getTotalCount();

    /**
     * @brief Refresh recordings cache
     */
    void refresh();

private:
    std::string recordings_dir_;
    std::unique_ptr<RecordingDatabase> database_;
    std::vector<RecordingInfo> recordings_cache_; // Fallback cache for database failures
    std::chrono::steady_clock::time_point last_scan_;
    mutable std::mutex cache_mutex_;
    static constexpr std::chrono::seconds CACHE_DURATION{30}; // Cache for 30 seconds

    /**
     * @brief Scan recordings directory and update cache
     */
    void scanRecordings();

    /**
     * @brief Extract metadata from video file
     * @param filepath Path to video file
     * @return Recording information
     */
    RecordingInfo extractMetadata(const fs::path& filepath);

    /**
     * @brief Parse timestamp from filename
     * @param filename Recording filename
     * @return Parsed timestamp or current time if parsing fails
     */
    std::chrono::system_clock::time_point parseTimestamp(const std::string& filename);

    /**
     * @brief Check if cache needs refresh
     * @return true if cache should be refreshed
     */
    bool needsRefresh() const;

    /**
     * @brief Sort recordings based on query parameters
     * @param recordings Recordings to sort
     * @param query Query parameters
     */
    void sortRecordings(std::vector<RecordingInfo>& recordings, const RecordingQuery& query);

    /**
     * @brief Apply pagination to recordings
     * @param recordings Recordings to paginate
     * @param query Query parameters
     * @return Paginated recordings
     */
    std::vector<RecordingInfo> applyPagination(const std::vector<RecordingInfo>& recordings,
                                              const RecordingQuery& query);
};

#endif // RECORDING_MANAGER_HPP
