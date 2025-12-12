#include "recording_database.hpp"
#include "core/logging.hpp"
#include <sstream>
#include <iomanip>

RecordingDatabase::RecordingDatabase(const std::string& db_path)
    : db_path_(db_path), db_(nullptr) {
}

RecordingDatabase::~RecordingDatabase() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool RecordingDatabase::initialize() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    // Open database
    int rc = sqlite3_open(db_path_.c_str(), &db_);
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to open database: ", sqlite3_errmsg(db_));
        return false;
    }
    
    // Enable foreign keys
    executeSQL("PRAGMA foreign_keys = ON");
    
    // Create schema
    if (!createSchema()) {
        LOG_ERROR("Failed to create database schema");
        return false;
    }
    
    LOG_INFO("Recording database initialized: ", db_path_);
    return true;
}

bool RecordingDatabase::createSchema() {
    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS recordings (
            id TEXT PRIMARY KEY,
            filename TEXT NOT NULL,
            filepath TEXT NOT NULL UNIQUE,
            created_at INTEGER NOT NULL,
            size_bytes INTEGER NOT NULL,
            duration_seconds REAL NOT NULL,
            width INTEGER NOT NULL,
            height INTEGER NOT NULL,
            fps REAL NOT NULL,
            codec TEXT NOT NULL,
            indexed_at INTEGER DEFAULT (strftime('%s', 'now'))
        );
        
        CREATE INDEX IF NOT EXISTS idx_created_at ON recordings(created_at DESC);
        CREATE INDEX IF NOT EXISTS idx_size_bytes ON recordings(size_bytes);
        CREATE INDEX IF NOT EXISTS idx_duration ON recordings(duration_seconds);
    )";
    
    return executeSQL(sql);
}

bool RecordingDatabase::executeSQL(const std::string& sql) {
    char* error_msg = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &error_msg);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQL error: ", error_msg ? error_msg : "unknown");
        if (error_msg) {
            sqlite3_free(error_msg);
        }
        return false;
    }
    
    return true;
}

bool RecordingDatabase::upsertRecording(const RecordingInfo& info) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    const char* sql = R"(
        INSERT INTO recordings (
            id, filename, filepath, created_at, size_bytes,
            duration_seconds, width, height, fps, codec
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        ON CONFLICT(id) DO UPDATE SET
            filename = excluded.filename,
            filepath = excluded.filepath,
            created_at = excluded.created_at,
            size_bytes = excluded.size_bytes,
            duration_seconds = excluded.duration_seconds,
            width = excluded.width,
            height = excluded.height,
            fps = excluded.fps,
            codec = excluded.codec,
            indexed_at = strftime('%s', 'now')
    )";
    
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare statement: ", sqlite3_errmsg(db_));
        return false;
    }
    
    // Bind parameters
    sqlite3_bind_text(stmt, 1, info.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, info.filename.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, info.filepath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, timeToUnixEpoch(info.created_at));
    sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(info.size_bytes));
    sqlite3_bind_double(stmt, 6, info.duration_seconds);
    sqlite3_bind_int(stmt, 7, info.width);
    sqlite3_bind_int(stmt, 8, info.height);
    sqlite3_bind_double(stmt, 9, info.fps);
    sqlite3_bind_text(stmt, 10, info.codec.c_str(), -1, SQLITE_TRANSIENT);
    
    // Execute
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    
    if (rc != SQLITE_DONE) {
        LOG_ERROR("Failed to insert/update recording: ", sqlite3_errmsg(db_));
        return false;
    }
    
    return true;
}

bool RecordingDatabase::deleteRecording(const std::string& recording_id) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    const char* sql = "DELETE FROM recordings WHERE id = ?";
    
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare delete statement: ", sqlite3_errmsg(db_));
        return false;
    }
    
    sqlite3_bind_text(stmt, 1, recording_id.c_str(), -1, SQLITE_TRANSIENT);
    
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    
    if (rc != SQLITE_DONE) {
        LOG_ERROR("Failed to delete recording: ", sqlite3_errmsg(db_));
        return false;
    }
    
    return true;
}

std::vector<RecordingInfo> RecordingDatabase::getRecordings(const RecordingQuery& query) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    std::vector<RecordingInfo> results;
    
    // Build SQL query
    std::ostringstream sql;
    sql << "SELECT id, filename, filepath, created_at, size_bytes, "
        << "duration_seconds, width, height, fps, codec FROM recordings ";
    
    // Add ORDER BY clause
    sql << "ORDER BY ";
    if (query.sort == "date") {
        sql << "created_at";
    } else if (query.sort == "size") {
        sql << "size_bytes";
    } else if (query.sort == "duration") {
        sql << "duration_seconds";
    } else {
        sql << "created_at";
    }
    
    sql << (query.order == "asc" ? " ASC" : " DESC");
    
    // Add LIMIT and OFFSET
    sql << " LIMIT ? OFFSET ?";
    
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql.str().c_str(), -1, &stmt, nullptr);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare select statement: ", sqlite3_errmsg(db_));
        return results;
    }
    
    sqlite3_bind_int(stmt, 1, query.limit);
    sqlite3_bind_int(stmt, 2, query.offset);
    
    // Execute and fetch results
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        results.push_back(rowToRecordingInfo(stmt));
    }
    
    sqlite3_finalize(stmt);
    
    if (rc != SQLITE_DONE) {
        LOG_ERROR("Error fetching recordings: ", sqlite3_errmsg(db_));
    }
    
    return results;
}

std::unique_ptr<RecordingInfo> RecordingDatabase::getRecording(const std::string& recording_id) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    const char* sql = R"(
        SELECT id, filename, filepath, created_at, size_bytes,
               duration_seconds, width, height, fps, codec
        FROM recordings WHERE id = ?
    )";
    
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare select statement: ", sqlite3_errmsg(db_));
        return nullptr;
    }
    
    sqlite3_bind_text(stmt, 1, recording_id.c_str(), -1, SQLITE_TRANSIENT);
    
    std::unique_ptr<RecordingInfo> result = nullptr;
    
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        result = std::make_unique<RecordingInfo>(rowToRecordingInfo(stmt));
    }
    
    sqlite3_finalize(stmt);
    
    return result;
}

bool RecordingDatabase::recordingExists(const std::string& recording_id) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    const char* sql = "SELECT 1 FROM recordings WHERE id = ? LIMIT 1";
    
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare exists statement: ", sqlite3_errmsg(db_));
        return false;
    }
    
    sqlite3_bind_text(stmt, 1, recording_id.c_str(), -1, SQLITE_TRANSIENT);
    
    rc = sqlite3_step(stmt);
    bool exists = (rc == SQLITE_ROW);
    
    sqlite3_finalize(stmt);
    
    return exists;
}

size_t RecordingDatabase::getTotalCount() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    const char* sql = "SELECT COUNT(*) FROM recordings";
    
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
    
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare count statement: ", sqlite3_errmsg(db_));
        return 0;
    }
    
    size_t count = 0;
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        count = static_cast<size_t>(sqlite3_column_int64(stmt, 0));
    }
    
    sqlite3_finalize(stmt);
    
    return count;
}

bool RecordingDatabase::clearAll() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    
    const char* sql = "DELETE FROM recordings";
    
    return executeSQL(sql);
}

RecordingInfo RecordingDatabase::rowToRecordingInfo(sqlite3_stmt* stmt) {
    RecordingInfo info;
    
    info.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    info.filename = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    info.filepath = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    info.created_at = unixEpochToTime(sqlite3_column_int64(stmt, 3));
    info.size_bytes = static_cast<size_t>(sqlite3_column_int64(stmt, 4));
    info.duration_seconds = sqlite3_column_double(stmt, 5);
    info.width = sqlite3_column_int(stmt, 6);
    info.height = sqlite3_column_int(stmt, 7);
    info.fps = sqlite3_column_double(stmt, 8);
    info.codec = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
    
    return info;
}

int64_t RecordingDatabase::timeToUnixEpoch(
    const std::chrono::system_clock::time_point& time_point) {
    return std::chrono::duration_cast<std::chrono::seconds>(
        time_point.time_since_epoch()
    ).count();
}

std::chrono::system_clock::time_point RecordingDatabase::unixEpochToTime(int64_t unix_time) {
    return std::chrono::system_clock::time_point(
        std::chrono::seconds(unix_time)
    );
}
