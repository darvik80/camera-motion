#ifndef CONNECTION_MANAGER_HPP
#define CONNECTION_MANAGER_HPP

#include <memory>
#include <set>
#include <mutex>
#include <vector>
#include <string>

// Forward declaration
class MjpegSession;

/**
 * @brief Manages client connections and sessions
 * 
 * Responsibilities:
 * - Track active sessions
 * - Clean up inactive sessions
 * - Provide session access
 */
class ConnectionManager {
public:
    /**
     * @brief Constructor
     */
    ConnectionManager() = default;

    /**
     * @brief Add a new session
     * @param session Session to add
     */
    void addSession(std::shared_ptr<MjpegSession> session);

    /**
     * @brief Remove inactive sessions
     */
    void cleanupSessions();

    /**
     * @brief Get number of active sessions
     */
    size_t getSessionCount() const;

    /**
     * @brief Get sessions for specific camera
     * @param camera_id Camera identifier
     * @return Vector of sessions subscribed to the camera
     */
    std::vector<std::shared_ptr<MjpegSession>> getSessionsForCamera(
        const std::string& camera_id
    ) const;

    /**
     * @brief Clear all sessions
     */
    void clearAllSessions();

private:
    std::set<std::shared_ptr<MjpegSession>> sessions_;
    mutable std::mutex sessions_mutex_;
};

#endif // CONNECTION_MANAGER_HPP
