#include "frame_broadcaster.hpp"
#include "connection_manager.hpp"
#include "mjpeg_server.hpp"

FrameBroadcaster::FrameBroadcaster(std::shared_ptr<ConnectionManager> connection_manager)
    : connection_manager_(connection_manager) {
}

void FrameBroadcaster::broadcastFrame(
    const std::string& camera_id,
    const std::vector<uint8_t>& jpeg_data
) {
    // Clean up inactive sessions first
    connection_manager_->cleanupSessions();

    // Get sessions for this camera and broadcast frame
    auto sessions = connection_manager_->getSessionsForCamera(camera_id);
    
    for (auto& session : sessions) {
        if (session->isActive()) {
            session->sendFrame(jpeg_data);
        }
    }
}
