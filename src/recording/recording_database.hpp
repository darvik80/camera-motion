#ifndef RECORDING_DATABASE_HPP
#define RECORDING_DATABASE_HPP

#include "recording_manager.hpp"
#include <sqlite3.h>
#include <string>
#include <vector>
#include <memory>
#include <mutex>

/**
 * @brief SQLite database wrapper for recording metadata indexing
 * 
 * Provides persistent storage and fast querying of recording metadata
 * using SQLite database. Handles database initialization, CRUD operations,
 * and query execution.
 */
class RecordingDatabase {
public:
    /**
     * @brief Constructor
     * @param db_path Path to SQLite database file
     */
    explicit RecordingDatabase(const std::string& db_path);
    
    /**
     * @brief Destructor - closes database connection
     */
    ~RecordingDatabase();

    // Disable copy
    RecordingDatabase(const RecordingDatabase&) = delete;
    RecordingDatabase& operator=(const RecordingDatabase&) = delete;

    /**
     * @brief Initialize database and create tables if needed
     * @return true if successful
     */
    bool initialize();

    /**
     * @brief Insert or update recording metadata
     * @param info Recording information
     * @return true if successful
     */
    bool upsertRecording(const RecordingInfo& info);

    /**
     * @brief Delete recording from database
     * @param recording_id Recording identifier
     * @return true if successful
     */
    bool deleteRecording(const std::string& recording_id);

    /**
     * @brief Get all recordings with query parameters
     * @param query Query parameters for filtering and pagination
     * @return Vector of recording information
     */
    std::vector<RecordingInfo> getRecordings(const RecordingQuery& query = {});

    /**
     * @brief Get single recording by ID
     * @param recording_id Recording identifier
     * @return Recording information or nullptr if not found
     */
    std::unique_ptr<RecordingInfo> getRecording(const std::string& recording_id);

    /**
     * @brief Check if recording exists in database
     * @param recording_id Recording identifier
     * @return true if exists
     */
    bool recordingExists(const std::string& recording_id);

    /**
     * @brief Get total count of recordings
     * @return Total number of recordings
     */
    size_t getTotalCount();

    /**
     * @brief Clear all recordings from database
     * @return true if successful
     */
    bool clearAll();

private:
    std::string db_path_;
    sqlite3* db_;
    mutable std::mutex db_mutex_;

    /**
     * @brief Create database schema (tables and indices)
     * @return true if successful
     */
    bool createSchema();

    /**
     * @brief Execute SQL statement without results
     * @param sql SQL statement
     * @return true if successful
     */
    bool executeSQL(const std::string& sql);

    /**
     * @brief Convert SQLite row to RecordingInfo
     * @param stmt SQLite statement
     * @return Recording information
     */
    RecordingInfo rowToRecordingInfo(sqlite3_stmt* stmt);

    /**
     * @brief Convert timestamp to Unix epoch seconds
     * @param time_point System clock time point
     * @return Unix timestamp in seconds
     */
    int64_t timeToUnixEpoch(const std::chrono::system_clock::time_point& time_point);

    /**
     * @brief Convert Unix epoch seconds to timestamp
     * @param unix_time Unix timestamp in seconds
     * @return System clock time point
     */
    std::chrono::system_clock::time_point unixEpochToTime(int64_t unix_time);
};

#endif // RECORDING_DATABASE_HPP
