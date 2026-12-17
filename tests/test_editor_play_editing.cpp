// Editing on the Play copy and the Play refusals (0029:T002a, ADR-0026 section 3).

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/environment_settings.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"

using aurore::core::AssetId;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::editor::capture_entity;
using aurore::editor::capture_physics;
using aurore::editor::EditHistory;
using aurore::editor::play_refusal;
using aurore::editor::PlayGuardedAction;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::refuse_while_playing;
using aurore::editor::SelectionState;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::SphereShape;
using aurore::scene_io::Scene;
using aurore::world::Children;
using aurore::world::Collider;
using aurore::world::EnvironmentSettings;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Parent;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {

Entity add(Scene& scene, const Transform& transform, const char* name,
           Entity parent = kNullEntity) {
    auto& registry = scene.registry();
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, transform);
    registry.emplace<Name>(entity, Name{.value = name});
    if (parent != kNullEntity) {
        scene.set_parent(entity, parent);
    }
    return entity;
}

// A floor, a falling box with a mesh and a material, a light with a child, and an environment.
std::unique_ptr<Scene> make_scene() {
    auto scene = std::make_unique<Scene>();
    auto& registry = scene->registry();
    const Entity floor = add(*scene, Transform{.position = {0.0F, -0.5F, 0.0F}}, "Floor");
    registry.emplace<RigidBody>(floor, RigidBody{.motion_type = MotionType::Static});
    registry.emplace<Collider>(floor,
                               Collider{.shape = BoxShape{.half_extents = {4.0F, 0.5F, 4.0F}}});
    const Entity box = add(*scene, Transform{.position = {0.0F, 3.0F, 0.0F}}, "Box");
    registry.emplace<RigidBody>(box, RigidBody{.motion_type = MotionType::Dynamic, .mass = 2.0F});
    registry.emplace<Collider>(box, Collider{.shape = SphereShape{.radius = 0.5F}});
    registry.emplace<MeshRenderer>(box, MeshRenderer{.mesh = AssetId::generate()});
    registry.emplace<MaterialRef>(box, MaterialRef{.material = AssetId::generate()});
    const Entity lamp = add(*scene, Transform{.position = {2.0F, 4.0F, 1.0F}}, "Lamp");
    registry.emplace<Light>(lamp, Light{.type = LightType::Point, .range = 5.0F});
    static_cast<void>(add(*scene, Transform{.position = {0.0F, 1.0F, 0.0F}}, "Bulb", lamp));
    scene->set_environment(EnvironmentSettings{.asset = AssetId::generate(), .intensity = 0.5F});
    // The exposure and the computed sky are scene data too (ADR-0033 section 6).
    scene->set_exposure({.ev100 = 13.5F});
    scene->set_sky(
        aurore::world::SkySettings{.aerosol_density = 2.0F, .ground_albedo = {0.2F, 0.3F, 0.4F}});
    // The fog too (ADR-0034 section 7, 0036:T003).
    scene->set_fog(aurore::world::FogSettings{.density = 0.07F, .anisotropy = 0.6F});
    return scene;
}

void no_prepare(Scene& /*scene*/) {}

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}

// The saved components, parent and children of every entity, in iteration order.
struct EntityRecord {
    Entity entity;
    nlohmann::json components;
    Entity parent;
    std::vector<Entity> children;
};

std::vector<EntityRecord> record_scene(Scene& scene) {
    std::vector<EntityRecord> records;
    auto& registry = scene.registry();
    for (auto [entity, transform] : aurore::ecs::View<Transform>(registry)) {
        static_cast<void>(transform);
        records.push_back(EntityRecord{
            .entity = entity,
            .components = capture_entity(registry, entity).components,
            .parent =
                registry.has<Parent>(entity) ? registry.get<Parent>(entity).parent : kNullEntity,
            .children = registry.has<Children>(entity) ? registry.get<Children>(entity).children
                                                       : std::vector<Entity>{}});
    }
    return records;
}

void check_same_records(const std::vector<EntityRecord>& expected,
                        const std::vector<EntityRecord>& actual) {
    REQUIRE(actual.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(actual[i].entity == expected[i].entity);
        CHECK(actual[i].components == expected[i].components);
        CHECK(actual[i].parent == expected[i].parent);
        CHECK(actual[i].children == expected[i].children);
    }
}

std::string file_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct ScopedFile {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("aurore_play_editing_" + AssetId::generate().to_string() + ".json");
    ScopedFile() = default;
    ScopedFile(const ScopedFile&) = delete;
    ScopedFile& operator=(const ScopedFile&) = delete;
    ~ScopedFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
};

// Every scene authoring path of ADR-0026 section 3, through `history` on `scene` (the paths the
// editor's panels take: a value change plus its history entry, or a history operation).
void author_everything(Scene& scene, SelectionState& selection, EditHistory& history) {
    auto& registry = scene.registry();
    const Entity box = named(registry, "Box");
    const Entity lamp = named(registry, "Lamp");
    const Entity bulb = named(registry, "Bulb");
    const Entity floor = named(registry, "Floor");

    // Transform (gizmo and fields).
    const Transform box_before = registry.get<Transform>(box);
    Transform box_after = box_before;
    box_after.position.x = 1.5F;
    registry.get<Transform>(box) = box_after;
    history.record_transform(box, box_before, box_after);
    // Name.
    registry.get<Name>(lamp).value = "Renamed Lamp";
    history.record_name(lamp, std::string("Lamp"), std::string("Renamed Lamp"));
    // Light.
    const Light light_before = registry.get<Light>(lamp);
    Light light_after = light_before;
    light_after.intensity = 7.0F;
    registry.get<Light>(lamp) = light_after;
    history.record_light(lamp, light_before, light_after);
    // Physics.
    const auto physics_before = capture_physics(registry, floor);
    registry.get<RigidBody>(floor).friction = 0.1F;
    history.record_physics(floor, physics_before, capture_physics(registry, floor));
    // Material assignment to an entity.
    const AssetId material_before = registry.get<MaterialRef>(box).material;
    const AssetId material_after = AssetId::generate();
    registry.get<MaterialRef>(box).material = material_after;
    history.record_material_assignment(box, material_before, material_after);
    // Environment.
    const auto environment_before = scene.environment();
    scene.set_environment(EnvironmentSettings{.asset = AssetId::generate(), .intensity = 3.0F});
    history.record_environment(environment_before, scene.environment());
    // Exposure and sky.
    const auto exposure_before = scene.exposure();
    scene.set_exposure({.ev100 = 8.0F});
    history.record_exposure(exposure_before, scene.exposure());
    const auto sky_before = scene.sky();
    scene.set_sky(std::nullopt);
    history.record_sky(sky_before, scene.sky());
    const auto fog_before = scene.fog();
    scene.set_fog(std::nullopt);
    history.record_fog(fog_before, scene.fog());
    // Create, duplicate (a second body), reparent, delete.
    const Entity created = history.create(scene, selection, kNullEntity);
    REQUIRE(registry.valid(created));
    REQUIRE(history.duplicate(scene, selection, box) != kNullEntity);
    REQUIRE(history.reparent(scene, bulb, kNullEntity));
    REQUIRE(history.erase(scene, selection, floor));
}

} // namespace

TEST_CASE("Edits in Play change only the copy and are discarded at Stop", "[editor][play]") {
    auto scene = make_scene();
    SelectionState selection;
    EditHistory authored_history;
    // An authored edit before Play, to prove the authored history is untouched and still usable.
    const Entity authored_created = authored_history.create(*scene, selection, kNullEntity);
    const std::size_t authored_undo = authored_history.undo_count();
    const Scene* authored_object = scene.get();
    const auto before = record_scene(*scene);
    ScopedFile saved_before;
    REQUIRE(scene->save(saved_before.path));

    PlaySession session;
    CHECK(session.play_history() == nullptr);
    CHECK(&session.active_history(authored_history) == &authored_history);
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    REQUIRE(session.play_history() != nullptr);
    EditHistory& play_history = session.active_history(authored_history);
    CHECK(&play_history == session.play_history());
    CHECK(&play_history != &authored_history);
    CHECK_FALSE(play_history.can_undo());

    author_everything(*scene, selection, play_history);
    CHECK(play_history.undo_count() == 13);
    // The copy is simulated with the edits (the duplicated body included, the deleted floor gone).
    for (int i = 0; i < 4; ++i) {
        CHECK(session.advance(scene, selection, 0.25F).error.empty());
    }
    CHECK(session.playing());
    CHECK(scene->registry().get<Light>(named(scene->registry(), "Renamed Lamp")).intensity == 7.0F);

    // Nothing reached the authored scene or its history while playing.
    CHECK(authored_history.undo_count() == authored_undo);
    CHECK_FALSE(authored_history.can_redo());

    REQUIRE(session.stop(scene, selection));
    CHECK(session.play_history() == nullptr);
    CHECK(&session.active_history(authored_history) == &authored_history);
    CHECK(scene.get() == authored_object);
    check_same_records(before, record_scene(*scene));
    CHECK(scene->exposure().ev100 == 13.5F);
    REQUIRE(scene->sky().has_value());
    CHECK(scene->sky()->aerosol_density == 2.0F);
    REQUIRE(scene->fog().has_value());
    CHECK(scene->fog()->density == 0.07F);
    ScopedFile saved_after;
    REQUIRE(scene->save(saved_after.path));
    CHECK(file_text(saved_after.path) == file_text(saved_before.path));

    // The authored history is the same and works on the authored scene.
    CHECK(authored_history.undo_count() == authored_undo);
    REQUIRE(authored_history.undo(*scene, selection));
    CHECK_FALSE(scene->registry().valid(authored_created));
    REQUIRE(authored_history.redo(*scene, selection));
    CHECK(named(scene->registry(), "Lamp") != kNullEntity);
}

TEST_CASE("Undo and redo in Play act on the Play history only", "[editor][play]") {
    auto scene = make_scene();
    SelectionState selection;
    EditHistory authored_history;
    static_cast<void>(authored_history.create(*scene, selection, kNullEntity));
    REQUIRE(authored_history.undo(*scene, selection)); // one redo entry left
    const std::size_t authored_undo = authored_history.undo_count();
    const std::size_t authored_redo = authored_history.redo_count();

    PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    EditHistory& play_history = session.active_history(authored_history);
    CHECK_FALSE(play_history.can_redo()); // the authored redo is not reachable in Play

    auto& registry = scene->registry();
    const Entity lamp = named(registry, "Lamp");
    const Light before = registry.get<Light>(lamp);
    Light after = before;
    after.range = 9.0F;
    registry.get<Light>(lamp) = after;
    play_history.record_light(lamp, before, after);
    const Entity created = play_history.create(*scene, selection, lamp);
    REQUIRE(registry.valid(created));

    REQUIRE(play_history.undo(*scene, selection));
    CHECK_FALSE(registry.valid(created));
    REQUIRE(play_history.undo(*scene, selection));
    CHECK(registry.get<Light>(lamp).range == 5.0F);
    CHECK_FALSE(play_history.undo(*scene, selection)); // nothing from before Play
    REQUIRE(play_history.redo(*scene, selection));
    CHECK(registry.get<Light>(lamp).range == 9.0F);
    CHECK(authored_history.undo_count() == authored_undo);
    CHECK(authored_history.redo_count() == authored_redo);

    REQUIRE(session.stop(scene, selection));
    CHECK(scene->registry().get<Light>(named(scene->registry(), "Lamp")).range == 5.0F);
    CHECK(authored_history.redo_count() == authored_redo);

    // A new session starts with an empty Play history.
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK_FALSE(session.active_history(authored_history).can_undo());
    CHECK_FALSE(session.active_history(authored_history).can_redo());
    REQUIRE(session.stop(scene, selection));
}

TEST_CASE("Save, Load, Import, material asset, terrain and vegetation data editing are refused "
          "while playing",
          "[editor][play]") {
    auto scene = make_scene();
    SelectionState selection;
    PlaySession session;

    for (const PlayGuardedAction action :
         {PlayGuardedAction::SaveScene, PlayGuardedAction::LoadScene, PlayGuardedAction::ImportMesh,
          PlayGuardedAction::ImportEnvironment, PlayGuardedAction::EditMaterialAsset,
          PlayGuardedAction::EditTerrainData, PlayGuardedAction::EditVegetationData}) {
        CHECK_FALSE(play_refusal(session, action).has_value());
        CHECK_FALSE(refuse_while_playing(session, action).has_value());
    }

    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(play_refusal(session, PlayGuardedAction::SaveScene) == "Save refused: Stop Play first");
    CHECK(play_refusal(session, PlayGuardedAction::LoadScene) == "Load refused: Stop Play first");
    CHECK(play_refusal(session, PlayGuardedAction::ImportMesh) ==
          "Import Mesh refused: Stop Play first");
    CHECK(play_refusal(session, PlayGuardedAction::ImportEnvironment) ==
          "Import Environment refused: Stop Play first");
    CHECK(play_refusal(session, PlayGuardedAction::EditMaterialAsset) ==
          "Material editing refused: Stop Play to edit materials");
    CHECK(play_refusal(session, PlayGuardedAction::EditTerrainData) ==
          "Terrain editing refused: Stop Play to edit terrain data");
    CHECK(play_refusal(session, PlayGuardedAction::EditVegetationData) ==
          "Vegetation editing refused: Stop Play to edit vegetation data");
    CHECK(refuse_while_playing(session, PlayGuardedAction::SaveScene) ==
          play_refusal(session, PlayGuardedAction::SaveScene));

    // The editor's guarded Save: refused in Play, nothing written; the same call saves after Stop.
    ScopedFile target;
    const auto guarded_save = [&] {
        if (refuse_while_playing(session, PlayGuardedAction::SaveScene).has_value()) {
            return false;
        }
        REQUIRE(scene->save(target.path));
        return true;
    };
    CHECK_FALSE(guarded_save());
    CHECK_FALSE(std::filesystem::exists(target.path));
    CHECK(session.playing());

    REQUIRE(session.stop(scene, selection));
    for (const PlayGuardedAction action :
         {PlayGuardedAction::SaveScene, PlayGuardedAction::LoadScene, PlayGuardedAction::ImportMesh,
          PlayGuardedAction::ImportEnvironment, PlayGuardedAction::EditMaterialAsset,
          PlayGuardedAction::EditTerrainData, PlayGuardedAction::EditVegetationData}) {
        CHECK_FALSE(play_refusal(session, action).has_value());
    }
    CHECK(guarded_save());
    CHECK(std::filesystem::exists(target.path));
}
