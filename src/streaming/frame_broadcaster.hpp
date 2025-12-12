#ifndef FRAME_BROADCASTER_HPP
#define FRAME_BROADCASTER_HPP

#include <memory>
#include <string>
#include <vector>

// Forward declaration
class ConnectionManager;

/**
 * @brief Broadcasts video frames to connected clients
 * 
 * Responsibilities:
 * - Distribute frames to subscribers
 * - Handle broadcast efficiency
 */
class FrameBroadcaster {
public:
    /**
     * @brief Constructor
     * @param connection_manager Connection manager reference
     */
    explicit FrameBroadcaster(std::shared_ptr<ConnectionManager> connection_manager);

    /**
     * @brief Broadcast a frame to clients subscribed to specific camera
     * @param camera_id Camera identifier
     * @param jpeg_data JPEG encoded image data
     */
    void broadcastFrame(
        const std::string& camera_id,
        const std::vector<uint8_t>& jpeg_data
    );

private:
    std::shared_ptr<ConnectionManager> connection_manager_;
};

#endif // FRAME_BROADCASTER_HPP
