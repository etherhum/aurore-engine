#include "play_session.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/physics_eligibility.hpp>

#include <algorithm>
#include <limits>

namespace aurore::editor {

namespace {

// The physics backend's documented step contract (ADR-0013, physics_backend.hpp): 1/60 s ticks,
// the frame delta clamped to 0.25 s, at most 15 ticks per call, the remainder kept. Used only to
// count ticks for the session log line.
constexpr double kFixedStepSeconds = 1.0 / 60.0;
constexpr double kMaxFrameSeconds = 0.25;
constexpr int kMaxTicksPerCall = 15;
constexpr float kStepSeconds = static_cast<float>(kFixedStepSeconds);

std::uint64_t count_ticks(double& accumulator, float delta_seconds) noexcept {
    accumulator += std::min(static_cast<double>(delta_seconds), kMaxFrameSeconds);
    constexpr double boundary_tolerance =
        kFixedStepSeconds * 8.0 * std::numeric_limits<double>::epsilon();
    std::uint64_t ticks = 0;
    for (int tick = 0;
         tick < kMaxTicksPerCall && accumulator + boundary_tolerance >= kFixedStepSeconds; ++tick) {
        accumulator = std::max(0.0, accumulator - kFixedStepSeconds);
        ++ticks;
    }
    return ticks;
}

double milliseconds(double seconds) noexcept {
    return seconds * 1000.0;
}

} // namespace

RuntimeCopy copy_scene_for_play(scene::Scene& authored) {
    ecs::Registry& registry = authored.registry();
    std::vector<ecs::Entity> roots;
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        static_cast<void>(transform);
        if (!registry.has<scene::Parent>(entity)) {
            roots.push_back(entity);
        }
    }

    RuntimeCopy copy{.scene = std::make_unique<scene::Scene>(), .handles = {}};
    for (const ecs::Entity root : roots) {
        static_cast<void>(instantiate_subtree(*copy.scene, capture_subtree(registry, root),
                                              ecs::kNullEntity, &copy.handles));
    }
    copy.scene->set_environment(authored.environment());
    return copy;
}

std::size_t count_physics_bodies(ecs::Registry& registry) {
    std::size_t bodies = 0;
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        static_cast<void>(transform);
        if (scene::classify_physics_body(registry, entity).has_value()) {
            ++bodies;
        }
    }
    return bodies;
}

PlaySession::~PlaySession() {
    // The sync must go before the registry it references; the owner normally stopped first.
    sync_.reset();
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
                                         std::unique_ptr<scene::Scene>& current_scene,
                                         SelectionState& selection, Clock::time_point started) {
    const std::size_t bodies = count_physics_bodies(copy.scene->registry());
    if (bodies > kMaxPlayBodies) {
        PlayStartResult refused{.status = PlayStartStatus::TooManyBodies,
                                .bodies = bodies,
                                .message = "Play refused: the scene has " + std::to_string(bodies) +
                                           " physics bodies, more than the limit of " +
                                           std::to_string(kMaxPlayBodies)};
        AURORE_LOG_WARN("Editor", "{}", refused.message);
        return refused;
    }

    // Bodies are created now (a zero delta reconciles without a tick), so a backend failure
    // refuses Play before anything is swapped.
    auto backend = physics::PhysicsBackend::create();
    auto sync = std::make_unique<simulation::PhysicsSync>(copy.scene->registry(), *backend);
    sync->step(0.0F);
    auto history = std::make_unique<EditHistory>();

    // Commit: nothing below throws.
    const ecs::Entity authored_selection = selection.selected(current_scene->registry());
    authored_ = std::move(current_scene);
    current_scene = std::move(copy.scene);
    handles_ = std::move(copy.handles);
    history_ = std::move(history);
    backend_ = std::move(backend);
    sync_ = std::move(sync);
    paused_ = false;
    tick_accumulator_ = 0.0;
    stats_ = PlaySessionStats{};
    stats_.bodies = bodies;

    selection.scene_replaced();
    const ecs::Entity runtime_selection = runtime_of(authored_selection);
    if (runtime_selection != ecs::kNullEntity) {
        selection.select(current_scene->registry(), runtime_selection);
    }

    stats_.copy_seconds = std::chrono::duration<double>(Clock::now() - started).count();
    return {.status = PlayStartStatus::Started, .bodies = bodies, .message = {}};
}

bool PlaySession::stop(std::unique_ptr<scene::Scene>& current_scene, SelectionState& selection) {
    if (!playing()) {
        return false;
    }
    const auto started = Clock::now();
    const ecs::Entity authored_selection =
        authored_of(selection.selected(current_scene->registry()));

    // Destruction order (ADR-0026 section 6): sync, backend, Play history (every Play edit is
    // discarded), runtime scene; then the authored scene object goes back into the slot.
    sync_.reset();
    backend_.reset();
    history_.reset();
    current_scene.reset();
    current_scene = std::move(authored_);
    handles_.clear();
    paused_ = false;

    selection.scene_replaced();
    if (authored_selection != ecs::kNullEntity) {
        selection.select(current_scene->registry(), authored_selection);
    }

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

PlayFrameResult PlaySession::step_simulation(std::unique_ptr<scene::Scene>& current_scene,
                                             SelectionState& selection, float delta_seconds) {
    try {
        sync_->step(delta_seconds);
    } catch (const std::exception& ex) {
        PlayFrameResult failure{.stepped = false,
                                .error = std::string("Play stopped: ") + ex.what()};
        AURORE_LOG_ERROR("Editor", "{}", failure.error);
        static_cast<void>(stop(current_scene, selection));
        return failure;
    }
    stats_.ticks += count_ticks(tick_accumulator_, delta_seconds);
    return {.stepped = true, .error = {}};
}

PlayFrameResult PlaySession::advance(std::unique_ptr<scene::Scene>& current_scene,
                                     SelectionState& selection, float frame_delta_seconds) {
    if (!playing() || paused_) {
        return {};
    }
    PlayFrameResult result = step_simulation(current_scene, selection, frame_delta_seconds);
    if (result.stepped) {
        ++stats_.frames;
        stats_.frame_seconds_sum += frame_delta_seconds;
        stats_.frame_seconds_max =
            std::max(stats_.frame_seconds_max, static_cast<double>(frame_delta_seconds));
    }
    return result;
}

void PlaySession::pause() noexcept {
    if (playing()) {
        paused_ = true;
    }
}

void PlaySession::resume() noexcept {
    paused_ = false;
}

PlayFrameResult PlaySession::step_once(std::unique_ptr<scene::Scene>& current_scene,
                                       SelectionState& selection) {
    if (!paused()) {
        return {};
    }
    // The backend keeps less than one tick of remainder after every call, so one tick's delta
    // always runs exactly one tick.
    return step_simulation(current_scene, selection, kStepSeconds);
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
