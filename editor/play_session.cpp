#include "play_session.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/physics_eligibility.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

namespace aurore::editor {

namespace {

double milliseconds(double seconds) noexcept {
    return seconds * 1000.0;
}

} // namespace

float reference_yaw_from_view(core::Vec3 view_forward) noexcept {
    // planar_move_direction's forward at yaw y is (-sin y, 0, -cos y).
    constexpr float kMinHorizontalLength = 1.0e-4F;
    const float x = view_forward.x;
    const float z = view_forward.z;
    if (!std::isfinite(x) || !std::isfinite(z) || std::hypot(x, z) < kMinHorizontalLength) {
        return 0.0F;
    }
    return std::atan2(-x, -z);
}

RuntimeCopy copy_scene_for_play(scene_io::Scene& authored) {
    ecs::Registry& registry = authored.registry();
    std::vector<ecs::Entity> roots;
    for (auto [entity, transform] : ecs::View<world::Transform>(registry)) {
        static_cast<void>(transform);
        if (!registry.has<world::Parent>(entity)) {
            roots.push_back(entity);
        }
    }

    RuntimeCopy copy{.scene = std::make_unique<scene_io::Scene>(), .handles = {}};
    for (const ecs::Entity root : roots) {
        static_cast<void>(
            restore_subtree(*copy.scene, capture_subtree(registry, root), copy.handles));
    }
    copy.scene->set_environment(authored.environment());
    // Scene data like the environment (ADR-0033 section 6): the runtime copy renders with them.
    copy.scene->set_exposure(authored.exposure());
    copy.scene->set_sky(authored.sky());
    copy.scene->set_time_of_day(authored.time_of_day()); // ADR-0059
    copy.scene->set_fog(authored.fog());                 // ADR-0034 section 7, the same scene data
    copy.scene->set_wind(authored.wind());               // ADR-0037 section 5
    copy.scene->set_clouds(authored.clouds());           // ADR-0055
    copy.scene->set_particles(authored.particles());     // ADR-0056
    copy.scene->set_weather(authored.weather());
    return copy;
}

PhysicsBodyCount count_physics_bodies(ecs::Registry& registry) {
    PhysicsBodyCount bodies;
    for (auto [entity, transform] : ecs::View<world::Transform>(registry)) {
        static_cast<void>(transform);
        if (const auto body = world::classify_physics_body(registry, entity)) {
            ++bodies.total;
            bodies.moving += body->rigid_body->motion_type != physics::MotionType::Static ? 1U : 0U;
        }
    }
    // The terrain's height field is a backend body too (ADR-0035 section 3).
    if (world::colliding_terrain(registry)) {
        ++bodies.total;
    }
    // So is each tile of tree trunks (ADR-0045 Decision 3).
    bodies.total += world::tree_trunk_tiles(registry).size();
    return bodies;
}

PlaySession::~PlaySession() {
    // The camera system, the character system and the sync must go before the registry and backend
    // they reference; the owner normally stopped first.
    cameras_ = nullptr;
    characters_ = nullptr;
    sync_ = nullptr;
    backend_.reset();
}

PlayStartResult PlaySession::failed_play(const char* cause) {
    PlayStartResult result{.status = PlayStartStatus::Failed,
                           .bodies = 0,
                           .message = std::string("Play failed: ") + cause};
    AURORE_LOG_ERROR("Editor", "{}", result.message);
    return result;
}

PlayStartResult PlaySession::commit_play(RuntimeCopy copy,
                                         std::unique_ptr<scene_io::Scene>& current_scene,
                                         SelectionState& selection, Clock::time_point started,
                                         float reference_yaw_radians) {
    const PhysicsBodyCount count = count_physics_bodies(copy.scene->registry());
    const std::size_t bodies = count.total;
    if (bodies > physics::kMaxBodies) {
        PlayStartResult refused{.status = PlayStartStatus::TooManyBodies,
                                .bodies = bodies,
                                .message = "Play refused: the scene has " + std::to_string(bodies) +
                                           " physics bodies, more than the limit of " +
                                           std::to_string(physics::kMaxBodies)};
        AURORE_LOG_WARN("Editor", "{}", refused.message);
        return refused;
    }

    // Bodies are created now (reconciled without a tick), so a backend failure refuses Play
    // before anything is swapped.
    auto backend =
        physics::PhysicsBackend::create(physics::settings_for_scene(count.total, count.moving));
    auto sync = std::make_unique<simulation::PhysicsSync>(copy.scene->registry(), *backend);
    sync->reconcile();
    // The tree trunks, from the stored instances, once (ADR-0037 section 6).
    const std::size_t trunks = sync->create_tree_trunks();
    // The character too (ADR-0028 sections 3 and 4): at most one, created on the copy.
    auto characters =
        std::make_unique<simulation::CharacterSystem>(copy.scene->registry(), *backend);
    characters->spawn();
    // Without a follow camera kept for the session (ADR-0028 section 6); with one the camera
    // starts at this yaw and hands its live yaw over every tick (ADR-0029 section 5).
    characters->set_reference_yaw(reference_yaw_radians);
    // The follow camera (ADR-0029 sections 2 and 4), placed behind the character at once; inactive
    // without a character or an eligible camera. The editor's own camera is never touched.
    auto cameras = std::make_unique<simulation::CameraSystem>(copy.scene->registry(), *backend);
    cameras->start(characters->character_entity(), reference_yaw_radians);
    auto history = std::make_unique<EditHistory>();

    // Commit: nothing below throws.
    const std::span<const ecs::Entity> authored = selection.all(current_scene->registry());
    std::vector<ecs::Entity> selected(authored.begin(), authored.end());
    authored_ = std::move(current_scene);
    current_scene = std::move(copy.scene);
    handles_ = std::move(copy.handles);
    history_ = std::move(history);
    backend_ = std::move(backend);
    sync_ = std::move(sync);
    characters_ = std::move(characters);
    cameras_ = std::move(cameras);
    paused_ = false;
    clock_.reset();
    poses_.reset();
    animations_.reset();
    last_tick_actions_ = input::ActionState{};
    stats_ = PlaySessionStats{};
    stats_.bodies = bodies;

    selection.scene_replaced();
    std::ranges::transform(selected, selected.begin(),
                           [&](ecs::Entity entity) { return runtime_of(entity); });
    selection.select_all(current_scene->registry(), std::move(selected));

    stats_.copy_seconds = std::chrono::duration<double>(Clock::now() - started).count();
    if (trunks > 0) {
        AURORE_LOG_INFO("Editor", "Play: {} tree trunks from the vegetation in {} bodies", trunks,
                        sync_->tree_tiles().size());
    }
    return {.status = PlayStartStatus::Started, .bodies = bodies, .message = {}};
}

bool PlaySession::stop(std::unique_ptr<scene_io::Scene>& current_scene, SelectionState& selection) {
    if (!playing()) {
        return false;
    }
    const auto started = Clock::now();
    std::vector<ecs::Entity> selected;
    for (const ecs::Entity entity : selection.all(current_scene->registry())) {
        selected.push_back(authored_of(entity));
    }

    // Destruction order (ADR-0026 section 6): camera system, character system, sync, backend, Play
    // history (every Play edit is discarded), runtime scene; then the authored scene object goes
    // back into the slot.
    cameras_ = nullptr;
    characters_ = nullptr;
    sync_ = nullptr;
    backend_.reset();
    history_.reset();
    current_scene.reset();
    current_scene = std::move(authored_);
    handles_.clear();
    paused_ = false;
    poses_.reset();
    animations_.reset();

    selection.scene_replaced();
    selection.select_all(current_scene->registry(), std::move(selected));

    stats_.stop_seconds = std::chrono::duration<double>(Clock::now() - started).count();
    const double mean_seconds =
        stats_.frames == 0 ? 0.0 : stats_.frame_seconds_sum / static_cast<double>(stats_.frames);
    AURORE_LOG_INFO("Editor",
                    "Play session: {} bodies, {} frames, {} physics ticks, frame time mean "
                    "{:.3f} ms max {:.3f} ms, Play copy {:.3f} ms, Stop {:.3f} ms",
                    stats_.bodies, stats_.frames, stats_.ticks, milliseconds(mean_seconds),
                    milliseconds(stats_.frame_seconds_max), milliseconds(stats_.copy_seconds),
                    milliseconds(stats_.stop_seconds));
    return true;
}

void PlaySession::run_tick(ecs::Registry& registry, const input::ActionState& tick_actions) {
    // ADR-0029 section 5: the camera's `look` and its yaw handed to the character, then ADR-0028
    // section 3 (the character's velocity from this tick's snapshot, the one backend tick for
    // bodies and character together, the character's feet back to its entity), then the camera
    // follows the written-back feet and fits its boom against the bodies after the tick.
    // The display poses only read (ADR-0030 section 5): what this tick moves blends from here.
    poses_.before_tick(registry, characters_->character_entity(), cameras_.get());
    last_tick_actions_ = tick_actions;
    cameras_->apply_look(tick_actions);
    if (cameras_->active()) {
        characters_->set_reference_yaw(cameras_->yaw());
    }
    characters_->before_tick(tick_actions);
    sync_->tick();
    characters_->after_tick();
    cameras_->follow(characters_->character_entity());
    poses_.after_tick(registry, characters_->character_entity(), cameras_.get());
    animations_.after_tick(registry, characters_->character_entity(), characters_->state(),
                           clip_source_);
}

float PlaySession::display_alpha() const noexcept {
    return playing() && !paused_ ? clock_.remainder_fraction() : 1.0F;
}

double PlaySession::simulation_seconds() const noexcept {
    if (!playing()) {
        return 0.0;
    }
    const double ticks =
        static_cast<double>(clock_.total_ticks()) - 1.0 + static_cast<double>(display_alpha());
    return std::max(ticks, 0.0) * physics::kFixedTickSeconds;
}

world::Transform PlaySession::display_transform(ecs::Entity entity,
                                                const world::Transform& live) const {
    return playing() ? poses_.transform(entity, live, display_alpha()) : live;
}

std::optional<core::Camera> PlaySession::display_follow_camera(float aspect) const {
    if (!playing() || cameras_ == nullptr) {
        return std::nullopt;
    }
    const std::optional<simulation::CameraPose> pose = poses_.camera(display_alpha());
    return pose.has_value() ? cameras_->view(aspect, *pose) : cameras_->view(aspect);
}

std::optional<core::Camera> PlaySession::follow_camera(float aspect) const {
    if (!playing() || cameras_ == nullptr) {
        return std::nullopt;
    }
    return cameras_->view(aspect);
}

template <typename Run>
PlayFrameResult PlaySession::run_simulation(std::unique_ptr<scene_io::Scene>& current_scene,
                                            SelectionState& selection, Run&& run) {
    try {
        std::forward<Run>(run)();
    } catch (const std::exception& ex) {
        stats_.ticks = clock_.total_ticks();
        PlayFrameResult failure{.stepped = false,
                                .error = std::string("Play stopped: ") + ex.what()};
        AURORE_LOG_ERROR("Editor", "{}", failure.error);
        static_cast<void>(stop(current_scene, selection));
        return failure;
    }
    stats_.ticks = clock_.total_ticks();
    return {.stepped = true, .error = {}};
}

PlayFrameResult PlaySession::advance(std::unique_ptr<scene_io::Scene>& current_scene,
                                     SelectionState& selection, double frame_delta_seconds,
                                     const input::ActionState& frame_actions) {
    if (!playing() || paused_) {
        return {};
    }
    PlayFrameResult result = run_simulation(current_scene, selection, [&] {
        const int ticks = clock_.advance(frame_delta_seconds, frame_actions,
                                         [&](const input::ActionState& tick_actions) {
                                             run_tick(current_scene->registry(), tick_actions);
                                         });
        if (ticks == 0) {
            // Static edits apply at once even when the frame runs no tick (ADR-0013).
            sync_->reconcile();
        }
    });
    if (result.stepped) {
        ++stats_.frames;
        stats_.frame_seconds_sum += frame_delta_seconds;
        stats_.frame_seconds_max = std::max(stats_.frame_seconds_max, frame_delta_seconds);
    }
    return result;
}

PlayFrameResult PlaySession::rebuild_terrain(std::unique_ptr<scene_io::Scene>& current_scene,
                                             SelectionState& selection) {
    if (sync_ == nullptr) {
        return {};
    }
    return run_simulation(current_scene, selection, [&] { sync_->rebuild_terrain(); });
}

void PlaySession::pause() noexcept {
    if (playing()) {
        paused_ = true;
    }
}

void PlaySession::resume() noexcept {
    paused_ = false;
}

PlayFrameResult PlaySession::step_once(std::unique_ptr<scene_io::Scene>& current_scene,
                                       SelectionState& selection,
                                       const input::ActionState& frame_actions) {
    if (!paused()) {
        return {};
    }
    return run_simulation(current_scene, selection, [&] {
        clock_.run_one_tick(frame_actions, [&](const input::ActionState& tick_actions) {
            run_tick(current_scene->registry(), tick_actions);
        });
    });
}

std::optional<std::string> play_refusal(const PlaySession& session, PlayGuardedAction action) {
    if (!session.playing()) {
        return std::nullopt;
    }
    switch (action) {
    case PlayGuardedAction::SaveScene:
        return "Save refused: " + std::string(kStopPlayFirst);
    case PlayGuardedAction::LoadScene:
        return "Load refused: " + std::string(kStopPlayFirst);
    case PlayGuardedAction::ImportMesh:
        return "Import Mesh refused: " + std::string(kStopPlayFirst);
    case PlayGuardedAction::ImportEnvironment:
        return "Import Environment refused: " + std::string(kStopPlayFirst);
    case PlayGuardedAction::EditMaterialAsset:
        return "Material editing refused: " + std::string(kStopPlayToEditMaterials);
    case PlayGuardedAction::EditTerrainData:
        return "Terrain editing refused: " + std::string(kStopPlayToEditTerrain);
    case PlayGuardedAction::EditVegetationData:
        return "Vegetation editing refused: " + std::string(kStopPlayToEditVegetation);
    }
    return std::nullopt;
}

std::optional<std::string> refuse_while_playing(const PlaySession& session,
                                                PlayGuardedAction action) {
    std::optional<std::string> refusal = play_refusal(session, action);
    if (refusal.has_value()) {
        AURORE_LOG_WARN("Editor", "{}", *refusal);
    }
    return refusal;
}

ecs::Entity PlaySession::runtime_of(ecs::Entity authored) const noexcept {
    if (authored == ecs::kNullEntity) {
        return ecs::kNullEntity;
    }
    const auto it = std::ranges::find_if(
        handles_, [&](const HandleRemap& remap) { return remap.from == authored; });
    return it == handles_.end() ? ecs::kNullEntity : it->to;
}

ecs::Entity PlaySession::authored_of(ecs::Entity runtime) const noexcept {
    if (runtime == ecs::kNullEntity) {
        return ecs::kNullEntity;
    }
    const auto it = std::ranges::find_if(
        handles_, [&](const HandleRemap& remap) { return remap.to == runtime; });
    return it == handles_.end() ? ecs::kNullEntity : it->from;
}

} // namespace aurore::editor
