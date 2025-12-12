#include "connection_manager.hpp"
#include "mjpeg_server.hpp"

void ConnectionManager::addSession(std::shared_ptr<MjpegSession> session) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    sessions_.insert(session);
}

void ConnectionManager::cleanupSessions() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);

    auto it = sessions_.begin();
    while (it != sessions_.end()) {
        if (!(*it)->isActive()) {
            it = sessions_.erase(it);
        } else {
            ++it;
        }
    }
}

size_t ConnectionManager::getSessionCount() const {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    return sessions_.size();
}

std::vector<std::shared_ptr<MjpegSession>> ConnectionManager::getSessionsForCamera(
    const std::string& camera_id
) const {
    std::vector<std::shared_ptr<MjpegSession>> result;
    
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    
    for (const auto& session : sessions_) {
        if (session->isActive() && session->getCameraId() == camera_id) {
            result.push_back(session);
        }
    }
    
    return result;
}

void ConnectionManager::clearAllSessions() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    sessions_.clear();
}
