#pragma once

#include <aurore/core/camera.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/simulation/animation_states.hpp>
#include <aurore/simulation/camera_system.hpp>
#include <aurore/simulation/character_system.hpp>
#include <aurore/simulation/display_poses.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/simulation/tick_clock.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "edit_history.hpp"
#include "entity_ops.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

// The editor's Play mode (ADR-0026 sections 2, 4, 6 and 7). ImGui-free; main thread only.
//
// Play builds a runtime copy of the authored scene, parks the authored `Scene` object untouched
// in this session and puts the copy in the editor's scene slot, so every panel, the renderer and
// picking use it. The copy's rigid bodies are simulated by a `simulation::PhysicsSync` over a
// physics backend owned by this session, its one character (ADR-0028) by a
// `simulation::CharacterSystem` over the same backend, and its follow camera (ADR-0029) by a
// `simulation::CameraSystem` that only reads them. Stop destroys the camera system, the character
// system, the sync, then the backend, then the runtime scene, and puts the authored scene object
// back:
// exactness is by construction (same
// object, handles, values, hierarchy and environment). The selection follows both swaps through
// the copy's handle map. Nothing here is serialized or recorded in the authored edit history.
//
// Editing in Play (ADR-0026 section 3): the session owns a separate Play `EditHistory`, created
// at Play and destroyed at Stop. The editor's authoring paths act on the active scene (the copy)
// and record into active_history(), so undo/redo during Play act on the Play history only and
// every Play edit is discarded with the copy. File operations and material asset editing are
// refused while playing (refuse_while_playing).
//
// The owner calls stop() before destroying the session or the scene slot (quitting while playing
// stops first). A session destroyed while playing frees the parked authored scene.

// The reference yaw for Play (ADR-0028 section 6) from the view's forward direction: the yaw about
// +Y, in the convention of simulation::planar_move_direction, whose forward is `view_forward`
// projected on the ground (so "forward" walks away from the viewer). A view looking (nearly)
// straight up or down has no horizontal facing and gives 0 (forward -Z). Non-finite input gives 0.
[[nodiscard]] float reference_yaw_from_view(core::Vec3 view_forward) noexcept;

// The runtime copy and, for every copied entity, its authored handle (`from`) and its runtime
// handle (`to`), in copy order.
struct RuntimeCopy {
    std::unique_ptr<scene_io::Scene> scene;
    std::vector<HandleRemap> handles;
};

// Copies every root subtree of `authored` (the roots a save writes: entities with a Transform and
// no Parent, in their iteration order) through capture_subtree/restore_subtree, retaining GUIDs,
// every component_registry() entry, DemoColor and Children order. Also copies scene settings.
// `authored` is not modified (non-const only because ecs::View needs it).
[[nodiscard]] RuntimeCopy copy_scene_for_play(scene_io::Scene& authored);

// The backend bodies Play creates for `registry`: the entities that become physics bodies
// (world::classify_physics_body) plus the colliding terrain's height field
// (world::colliding_terrain) and the tiles of tree trunks (world::tree_trunk_tiles).
struct PhysicsBodyCount {
    std::size_t total = 0;
    std::size_t moving = 0; // kinematic and dynamic
};
[[nodiscard]] PhysicsBodyCount count_physics_bodies(ecs::Registry& registry);

enum class PlayStartStatus : std::uint8_t {
    Started,
    AlreadyPlaying,
    TooManyBodies, // nothing changed; `message` gives the count
    Failed,        // nothing changed; `message` gives the cause
};

struct PlayStartResult {
    PlayStartStatus status = PlayStartStatus::Failed;
    std::size_t bodies = 0;
    std::string message;
};

// One frame or one Step. `error` non-empty: the backend failed, Play stopped and the authored
// scene is back in the slot.
struct PlayFrameResult {
    bool stepped = false;
    std::string error;
};

// What one Play session measured, logged once at Stop (ADR-0026 section 8).
struct PlaySessionStats {
    std::size_t bodies = 0;
    std::uint64_t frames = 0;     // frames that stepped the simulation (not paused)
    std::uint64_t ticks = 0;      // 1/60 s physics ticks, including Steps
    double frame_seconds_sum = 0; // over `frames`
    double frame_seconds_max = 0;
    double copy_seconds = 0; // Play: copy, prepare, body creation
    double stop_seconds = 0; // Stop: teardown and restore
};

class PlaySession {
public:
    PlaySession() = default;
    ~PlaySession();
    PlaySession(const PlaySession&) = delete;
    PlaySession& operator=(const PlaySession&) = delete;
    PlaySession(PlaySession&&) = delete;
    PlaySession& operator=(PlaySession&&) = delete;

    // Starts Play on `current_scene`. `prepare(Scene&)` runs on the copy before it is used (the
    // editor passes prepare_editor_scene). `reference_yaw_radians` is the editor view's yaw at
    // Play start (the editor passes reference_yaw_from_view; simulation::planar_move_direction):
    // with a follow camera it is the camera's starting yaw and `move` then follows the live camera
    // yaw (ADR-0029 sections 2 and 5); without one `move` stays relative to it for the whole
    // session (ADR-0028 section 6).
    // Refused when already playing or when the copy has more than physics::kMaxBodies bodies; any
    // failure leaves the scene slot, the selection and this session unchanged.
    template <typename PrepareScene>
    PlayStartResult play(std::unique_ptr<scene_io::Scene>& current_scene, SelectionState& selection,
                         PrepareScene&& prepare, float reference_yaw_radians = 0.0F) {
        if (playing()) {
            return {.status = PlayStartStatus::AlreadyPlaying,
                    .bodies = 0,
                    .message = "Already playing"};
        }
        const auto started = Clock::now();
        try {
            RuntimeCopy copy = copy_scene_for_play(*current_scene);
            std::forward<PrepareScene>(prepare)(*copy.scene);
            return commit_play(std::move(copy), current_scene, selection, started,
                               reference_yaw_radians);
        } catch (const std::exception& ex) {
            return failed_play(ex.what());
        }
    }

    // Ends Play and restores the authored scene. Returns false (nothing done) when not playing.
    bool stop(std::unique_ptr<scene_io::Scene>& current_scene, SelectionState& selection);

    // Advances the simulation by one frame unless paused, through the simulation tick clock
    // (ADR-0027 section 5: 1/60 s ticks, 0.25 s clamp, at most 15 ticks). `frame_actions` are
    // this frame's input actions; each tick gets its own snapshot. Tick order (ADR-0029 section
    // 5): the camera's `look`, the camera yaw handed to the character as its reference yaw, the
    // character's velocity, the physics tick, the character write-back, the camera's follow and
    // obstruction. A frame that runs no tick still reconciles the bodies.
    PlayFrameResult advance(std::unique_ptr<scene_io::Scene>& current_scene,
                            SelectionState& selection, double frame_delta_seconds,
                            const input::ActionState& frame_actions = {});

    // Pause and resume while playing; ignored otherwise.
    void pause() noexcept;
    void resume() noexcept;

    // While paused: exactly one 1/60 s tick. Not stepped otherwise.
    PlayFrameResult step_once(std::unique_ptr<scene_io::Scene>& current_scene,
                              SelectionState& selection,
                              const input::ActionState& frame_actions = {});

    // The action snapshot of the last tick run in this session (none yet: all zero).
    [[nodiscard]] const input::ActionState& last_tick_actions() const noexcept {
        return last_tick_actions_;
    }

    [[nodiscard]] bool playing() const noexcept {
        return authored_ != nullptr;
    }
    [[nodiscard]] bool paused() const noexcept {
        return playing() && paused_;
    }

    // The Play history while playing (edits on the runtime copy), nullptr otherwise.
    [[nodiscard]] EditHistory* play_history() noexcept {
        return history_.get();
    }
    // The history every authoring path records into: the Play history while playing, `authored`
    // otherwise.
    [[nodiscard]] EditHistory& active_history(EditHistory& authored) noexcept {
        return history_ != nullptr ? *history_ : authored;
    }

    // Rebuilds the Play terrain's height field from its current samples (the end of a sculpt
    // stroke, or the undo or redo of one; ADR-0035 section 3). Does nothing outside Play. A backend
    // failure stops Play like a failed tick (the result's error).
    PlayFrameResult rebuild_terrain(std::unique_ptr<scene_io::Scene>& current_scene,
                                    SelectionState& selection);

    // The current session's measurements while playing, the last session's after Stop.
    [[nodiscard]] const PlaySessionStats& stats() const noexcept {
        return stats_;
    }

    // The runtime entity of the Play character while playing (ADR-0028 section 4), otherwise
    // ecs::kNullEntity.
    [[nodiscard]] ecs::Entity character_entity() const noexcept {
        return characters_ != nullptr ? characters_->character_entity() : ecs::kNullEntity;
    }

    // The character's reference yaw while playing (the live camera yaw with a follow camera, the
    // Play-start yaw otherwise), otherwise 0.
    [[nodiscard]] float reference_yaw() const noexcept {
        return characters_ != nullptr ? characters_->reference_yaw() : 0.0F;
    }

    // The camera system while playing (inactive without a character or an eligible camera),
    // nullptr otherwise.
    [[nodiscard]] const simulation::CameraSystem* camera_system() const noexcept {
        return cameras_.get();
    }

    // The follow camera while Play runs, paused or not, with a character and an eligible camera
    // (ADR-0029 section 4): the editor renders, picks and places gizmos through it. nullopt
    // otherwise: the editor uses its own camera, exactly as in M28. The editor's camera is never
    // read or written by Play.
    [[nodiscard]] std::optional<core::Camera> follow_camera(float aspect) const;

    // Display interpolation (ADR-0030 section 5). The blend weight for the display poses: the tick
    // clock's remainder fraction while Play runs, 1 (the exact tick state) while paused, right
    // after a Step and when not playing.
    [[nodiscard]] float display_alpha() const noexcept;
    // The simulation time the displayed state shows (ADR-0037 section 5, 0038:T003a), in seconds
    // since Play started: the display blend between the last two ticks while Play runs (the ticks
    // minus one, plus display_alpha(), times the 1/60 s tick), the last tick's time while paused
    // or right after a Step (so Pause holds and Step advances exactly one tick), 0 when not
    // playing. The editor animates the plants' wind on it in Play.
    [[nodiscard]] double simulation_seconds() const noexcept;
    // The runtime-only display poses fed by every tick of this session (empty when not playing).
    [[nodiscard]] const simulation::DisplayPoses& display_poses() const noexcept {
        return poses_;
    }
    // How the characters move after the ticks of this session (ADR-0057 Decision 7), for a display
    // at display_alpha().
    [[nodiscard]] const simulation::AnimationStates& animations() const noexcept {
        return animations_;
    }
    // Where the clips of an Animator come from, for every session from now on. Without it none
    // moves.
    void set_clip_source(simulation::AnimationStates::ClipSource source) {
        clip_source_ = std::move(source);
    }
    // The Transform to draw the runtime `entity` with: its blended pose at display_alpha() when it
    // is a moved root with two tick states, `live` otherwise. Picking, gizmos and the Inspector
    // keep using the tick state (`live`).
    [[nodiscard]] world::Transform display_transform(ecs::Entity entity,
                                                     const world::Transform& live) const;
    // follow_camera() from the blended camera state at display_alpha().
    [[nodiscard]] std::optional<core::Camera> display_follow_camera(float aspect) const;

private:
    using Clock = std::chrono::steady_clock;

    PlayStartResult commit_play(RuntimeCopy copy, std::unique_ptr<scene_io::Scene>& current_scene,
                                SelectionState& selection, Clock::time_point started,
                                float reference_yaw_radians);
    static PlayStartResult failed_play(const char* cause);
    // Runs `run` (the clock's frame or single tick); a backend failure stops Play.
    template <typename Run>
    PlayFrameResult run_simulation(std::unique_ptr<scene_io::Scene>& current_scene,
                                   SelectionState& selection, Run&& run);
    void run_tick(ecs::Registry& registry, const input::ActionState& tick_actions);
    [[nodiscard]] ecs::Entity runtime_of(ecs::Entity authored) const noexcept;
    [[nodiscard]] ecs::Entity authored_of(ecs::Entity runtime) const noexcept;

    // Declared in reverse destruction order (ADR-0026 section 6): the camera system, the character
    // system and the sync go before the backend they use, then the Play history, then the parked
    // authored scene (the runtime scene lives in the owner's slot).
    std::unique_ptr<scene_io::Scene> authored_;
    std::unique_ptr<EditHistory> history_;
    std::unique_ptr<physics::PhysicsBackend> backend_;
    std::unique_ptr<simulation::PhysicsSync> sync_;
    std::unique_ptr<simulation::CharacterSystem> characters_;
    std::unique_ptr<simulation::CameraSystem> cameras_;
    // Runtime-only, never written to the registry (ADR-0030 section 5); reset at Play and Stop.
    simulation::DisplayPoses poses_;
    simulation::AnimationStates animations_;
    simulation::AnimationStates::ClipSource clip_source_;
    std::vector<HandleRemap> handles_; // from = authored, to = runtime
    bool paused_ = false;
    // Drives every tick of the session; its tick count is the session line's tick count.
    simulation::TickClock clock_;
    input::ActionState last_tick_actions_;
    PlaySessionStats stats_;
};

// The operations refused while playing (ADR-0026 section 3): each changes nothing and says why.
enum class PlayGuardedAction : std::uint8_t {
    SaveScene,
    LoadScene,
    ImportMesh,
    ImportEnvironment,
    EditMaterialAsset, // material parameters, texture slots and New Material (asset files)
    // Terrain data (0037:T003, ADR-0035 section 5: Play never changes terrain data): create, add,
    // remove, regenerate, resize, import and apply rules. Its settings stay editable in Play.
    EditTerrainData,
    // Vegetation data (0038:T004, the same rule): create, add, remove, plant types, scatter and the
    // plant brushes. Its settings stay editable in Play.
    EditVegetationData,
};

// The approved reasons.
inline constexpr std::string_view kStopPlayFirst = "Stop Play first";
inline constexpr std::string_view kStopPlayToEditMaterials = "Stop Play to edit materials";
inline constexpr std::string_view kStopPlayToEditTerrain = "Stop Play to edit terrain data";
inline constexpr std::string_view kStopPlayToEditVegetation = "Stop Play to edit vegetation data";

// The one-line refusal of `action` while `session` is playing ("Save refused: Stop Play first"),
// nullopt when it is allowed.
[[nodiscard]] std::optional<std::string> play_refusal(const PlaySession& session,
                                                      PlayGuardedAction action);

// play_refusal, and a refusal is also logged once (a warning). Every guarded operation calls this
// first and, on a refusal, changes nothing and shows the returned line.
[[nodiscard]] std::optional<std::string> refuse_while_playing(const PlaySession& session,
                                                              PlayGuardedAction action);

} // namespace aurore::editor
