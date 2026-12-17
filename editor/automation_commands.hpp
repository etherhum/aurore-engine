#pragma once

#include <aurore/core/math.hpp>

#include <functional>

namespace aurore::scene_io {
class Scene;
}

namespace aurore::editor {

class CommandRegistry;
struct CommandResult;
class EditHistory;
class SelectionState;

// Shared by the viewport's orbit controls and the camera commands. The camera
// matrices are derived from this state at the beginning of the next frame.
inline constexpr float kOrbitMinPitch = -1.5F;
inline constexpr float kOrbitMaxPitch = 1.5F;

struct OrbitCameraState {
    core::Vec3 target{0.0F, 0.0F, 0.0F};
    float yaw = 0.0F;
    float pitch = 0.32F;
    float distance = 6.32F; // Matches the original {0,2,6} camera position's length.

    [[nodiscard]] core::Vec3 position() const;
};

// Load, New and Play can replace both scene and history. Resolve them at dispatch.
void register_automation_commands(CommandRegistry& commands,
                                  std::function<scene_io::Scene&()> scene,
                                  std::function<EditHistory&()> history, SelectionState& selection,
                                  OrbitCameraState& orbit,
                                  std::function<CommandResult()> frame_selected,
                                  std::function<bool()> interaction_active,
                                  std::function<bool()> playing);

} // namespace aurore::editor
