#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/asset_resolution.hpp"
#include "../editor/builtin_assets.hpp"
#include "../editor/demo_color.hpp"
#include "../editor/demo_scene.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::ResolveStatus;
using aurore::core::AssetId;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::editor::attach_default_renderables;
using aurore::editor::attach_demo_colors;
using aurore::editor::builtin_cube_id;
using aurore::editor::count_unresolved_meshes;
using aurore::editor::DemoColor;
using aurore::editor::EditHistory;
using aurore::editor::prepare_editor_scene;
using aurore::editor::resolve_material_references;
using aurore::editor::resolve_mesh_references;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Transform;

namespace {

// sphere.glb's committed identity (see test_asset_catalog.cpp).
const AssetId kSphereId = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");

// A temp project holding a copy of the committed sphere.glb and its sidecar.
struct SphereProject {
    TempDir dir{"aurore_editor_resolution_"};

    SphereProject() {
        aurore::test::write_project(dir.root, "Editor");
        const std::filesystem::path sandbox =
            std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets";
        const std::filesystem::path target = dir.root / "Assets" / "sphere.glb";
        std::filesystem::copy_file(sandbox / "sphere.glb", target);
        std::filesystem::copy_file(sandbox / "sphere.glb.meta.json",
                                   target.string() + ".meta.json");
    }
};

// What the editor's startup does: a manager over the device with the cube registered as a
// built-in mesh and the project open.
struct Session {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};

    explicit Session(const std::filesystem::path& project_root) {
        manager.register_builtin_mesh(builtin_cube_id(),
                                      MeshAsset{.vertex_buffer = {.id = 900},
                                                .index_buffer = {.id = 901},
                                                .index_count = 36,
                                                .bounds = {.min = {-0.5F, -0.5F, -0.5F},
                                                           .max = {0.5F, 0.5F, 0.5F},
                                                           .valid = true}});
        manager.database.open_project(aurore::assets::load_project(project_root).value());
    }
    // The frames that upload what the scene asked for.
    void finish_loads() {
        do {
            manager.residency.update();
        } while (manager.residency.stats().loading != 0);
    }
};

Entity add_renderer(Scene& scene, AssetId mesh, std::uint32_t first_index = 0) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<Transform>(entity, Transform{});
    scene.registry().emplace<MeshRenderer>(entity,
                                           MeshRenderer{.mesh = mesh, .first_index = first_index});
    return entity;
}

std::vector<std::string> saved_mesh_ids(const std::filesystem::path& scene_file) {
    std::ifstream file(scene_file);
    const nlohmann::json json = nlohmann::json::parse(file);
    std::vector<std::string> ids;
    for (const auto& entity : json.at("entities")) {
        if (entity.at("components").contains("MeshRenderer")) {
            ids.push_back(entity.at("components").at("MeshRenderer").at("mesh").get<std::string>());
        }
    }
    return ids;
}

} // namespace

TEST_CASE("Scene references resolve through the catalog without any preloading",
          "[editor][resolution]") {
    const SphereProject project;
    Session session(project.dir.root);
    Scene scene;
    add_renderer(scene, kSphereId, 0);
    add_renderer(scene, kSphereId, 3); // same asset, another sub-mesh: still one resolve
    add_renderer(scene, builtin_cube_id());

    REQUIRE(session.manager.find(kSphereId) == nullptr);

    const auto resolution = resolve_mesh_references(scene.registry(), session.manager);

    CHECK(resolution.distinct_ids == 2);
    CHECK(resolution.unresolved.empty());
    session.finish_loads();
    CHECK(session.manager.find(kSphereId) != nullptr);
    CHECK(session.manager.find(builtin_cube_id()) != nullptr);
    CHECK(count_unresolved_meshes(scene.registry(), session.manager) == 0);
    // sphere.glb uploads position, index and attribute buffers once however many entities use it.
    CHECK(session.device.buffers_created() == 3);
}

TEST_CASE("Only the models of plants are simplified", "[editor][resolution]") {
    using aurore::residency::Simplified;
    const SphereProject project;
    Session session(project.dir.root);
    Scene scene;
    add_renderer(scene, kSphereId); // also a plant below: loaded once, as a plant
    const Entity meadow = scene.registry().create();
    aurore::world::PlantType type;
    type.mesh = kSphereId;
    scene.registry().emplace<aurore::world::Vegetation>(meadow).plant_types.push_back(type);
    const auto simplified = [&] {
        return session.manager.residency.find_mesh(kSphereId).get()->simplified;
    };

    CHECK(resolve_mesh_references(scene.registry(), session.manager).distinct_ids == 1);
    session.finish_loads();
    CHECK(simplified() == Simplified::Wanted);
    CHECK(session.device.buffers_created() == 3);

    // A model that becomes a plant by an edit.
    Session other(project.dir.root);
    REQUIRE(other.manager.resolve(kSphereId).ok());
    CHECK(other.manager.residency.stats().simplifying == 0);
    simplify_plants(scene.registry(), other.manager);
    simplify_plants(scene.registry(), other.manager);
    CHECK(other.manager.residency.stats().simplifying == 1);
}

TEST_CASE("An unresolvable reference keeps its entity and reference and is reported once per id",
          "[editor][resolution]") {
    const SphereProject project;
    Session session(project.dir.root);
    Scene scene;
    const AssetId stale = AssetId::generate(); // e.g. a legacy scene's old random cube id
    const Entity first = add_renderer(scene, stale);
    const Entity second = add_renderer(scene, stale);
    const Entity third = add_renderer(scene, stale, 7);
    add_renderer(scene, AssetId::null()); // references nothing: neither resolved nor counted

    const auto resolution = resolve_mesh_references(scene.registry(), session.manager);

    CHECK(resolution.distinct_ids == 1);
    REQUIRE(resolution.unresolved.size() == 1); // one entry for three entities
    CHECK(resolution.unresolved[0].id == stale);
    CHECK(resolution.unresolved[0].status == ResolveStatus::NotInCatalog);
    CHECK(count_unresolved_meshes(scene.registry(), session.manager) == 1);
    for (const Entity entity : {first, second, third}) {
        REQUIRE(scene.registry().has<MeshRenderer>(entity));
        CHECK(scene.registry().get<MeshRenderer>(entity).mesh == stale);
    }
    CHECK(scene.registry().get<MeshRenderer>(third).first_index == 7);
    CHECK(session.manager.find(stale) == nullptr);
    CHECK(session.device.buffers_created() == 0); // nothing was substituted or uploaded
}

TEST_CASE("A deleted source and a broken source are reported with their cause, never thrown",
          "[editor][resolution]") {
    TempDir dir{"aurore_editor_bad_assets_"};
    aurore::test::write_project(dir.root, "Bad");
    const AssetId deleted = AssetId::generate();
    const AssetId broken = AssetId::generate();
    aurore::test::write_sidecar(dir.root / "Assets" / "gone.glb", deleted); // no source file
    aurore::test::write_text_file(dir.root / "Assets" / "broken.glb", "not a glb at all");
    aurore::test::write_sidecar(dir.root / "Assets" / "broken.glb", broken);

    Session session(dir.root);
    Scene scene;
    add_renderer(scene, deleted);
    add_renderer(scene, broken);

    const auto resolution = resolve_mesh_references(scene.registry(), session.manager);

    REQUIRE(resolution.unresolved.size() == 2);
    CHECK(resolution.unresolved[0].status == ResolveStatus::SourceMissing);
    CHECK(resolution.unresolved[1].status == ResolveStatus::ImportFailed);
    CHECK_FALSE(resolution.unresolved[1].detail.empty());
    CHECK(count_unresolved_meshes(scene.registry(), session.manager) == 2);
    CHECK(session.device.live_buffers() == 0);
}

TEST_CASE("count_unresolved_meshes follows the scene, not the last load", "[editor][resolution]") {
    const SphereProject project;
    Session session(project.dir.root);
    Scene scene;
    const Entity stale_entity = add_renderer(scene, AssetId::generate());
    add_renderer(scene, kSphereId); // cataloged but not resolved yet

    // Both are "not loaded" until resolution runs.
    CHECK(count_unresolved_meshes(scene.registry(), session.manager) == 2);
    static_cast<void>(resolve_mesh_references(scene.registry(), session.manager));
    session.finish_loads();
    CHECK(count_unresolved_meshes(scene.registry(), session.manager) == 1);

    // Deleting the entity that holds the stale reference clears the status without a reload.
    scene.registry().destroy(stale_entity);
    CHECK(count_unresolved_meshes(scene.registry(), session.manager) == 0);
}

TEST_CASE("A saved scene reloads in a fresh session with no preloading and keeps unresolved "
          "references through save and load",
          "[editor][resolution]") {
    const SphereProject project;
    TempDir files{"aurore_editor_scene_"};
    const std::filesystem::path scene_file = files.root / "level.json";
    const AssetId stale = AssetId::generate();

    {
        Scene scene;
        add_renderer(scene, builtin_cube_id());
        add_renderer(scene, kSphereId);
        add_renderer(scene, stale);
        REQUIRE(scene.save(scene_file));
    }

    Session fresh(project.dir.root); // a new process: nothing loaded yet
    REQUIRE(fresh.manager.find(kSphereId) == nullptr);
    auto current = std::make_unique<Scene>();
    SelectionState selection;
    EditHistory history;

    aurore::editor::SceneResolution resolution;
    REQUIRE(aurore::editor::load_scene_preserving_selection(
        current, selection, history, scene_file, [&](Scene& loaded) {
            resolution = prepare_editor_scene(loaded.registry(), fresh.manager);
        }));

    // The load succeeded although one reference cannot be resolved, and the others draw.
    CHECK(resolution.meshes.distinct_ids == 3);
    REQUIRE(resolution.meshes.unresolved.size() == 1);
    CHECK(resolution.meshes.unresolved[0].id == stale);
    CHECK(resolution.materials.distinct_ids == 0);
    CHECK(fresh.manager.find(builtin_cube_id()) != nullptr);
    fresh.finish_loads();
    CHECK(fresh.manager.find(kSphereId) != nullptr);
    CHECK(count_unresolved_meshes(current->registry(), fresh.manager) == 1);

    // Saving the loaded scene again keeps every reference, including the unresolved one.
    const std::filesystem::path resaved = files.root / "resaved.json";
    REQUIRE(current->save(resaved));
    auto ids = saved_mesh_ids(resaved);
    auto original = saved_mesh_ids(scene_file);
    std::sort(ids.begin(), ids.end());
    std::sort(original.begin(), original.end());
    CHECK(ids == original);
    CHECK(std::find(ids.begin(), ids.end(), stale.to_string()) != ids.end());
}

TEST_CASE("A failed load leaves the scene, selection and history untouched",
          "[editor][resolution]") {
    const SphereProject project;
    Session session(project.dir.root);
    TempDir files{"aurore_editor_failed_load_"};
    const std::filesystem::path good_scene = files.root / "good.json";
    {
        Scene scene;
        add_renderer(scene, kSphereId);
        REQUIRE(scene.save(good_scene));
    }

    auto current = std::make_unique<Scene>();
    const Entity kept = add_renderer(*current, builtin_cube_id());
    SelectionState selection;
    selection.select(current->registry(), kept);
    EditHistory history;
    static_cast<void>(history.create(*current, selection, kNullEntity));
    const Scene* const scene_before = current.get();
    const auto epoch_before = selection.scene_epoch();
    const auto undo_before = history.undo_count();
    const auto expect_untouched = [&] {
        CHECK(current.get() == scene_before);
        CHECK(selection.scene_epoch() == epoch_before);
        CHECK(history.undo_count() == undo_before);
        CHECK(current->registry().has<MeshRenderer>(kept));
    };

    SECTION("the file cannot be read, so preparation never runs") {
        bool prepare_ran = false;
        CHECK_FALSE(aurore::editor::load_scene_preserving_selection(
            current, selection, history, files.root / "missing.json", [&](Scene& loaded) {
                prepare_ran = true;
                static_cast<void>(prepare_editor_scene(loaded.registry(), session.manager));
            }));
        CHECK_FALSE(prepare_ran);
        expect_untouched();
    }
    SECTION("preparation itself fails after the file loaded") {
        CHECK_THROWS_AS(static_cast<void>(aurore::editor::load_scene_preserving_selection(
                            current, selection, history, good_scene,
                            [&](Scene& loaded) {
                                static_cast<void>(
                                    prepare_editor_scene(loaded.registry(), session.manager));
                                throw std::runtime_error("preparation failed");
                            })),
                        std::runtime_error);
        expect_untouched();
    }
}

TEST_CASE("After a load only DemoColor is re-attached; mesh-less entities stay mesh-less",
          "[editor][resolution]") {
    Scene scene;
    const Entity group = scene.registry().create(); // e.g. an imported model's stem-named root
    scene.registry().emplace<Transform>(group, Transform{});
    const Entity drawn = add_renderer(scene, builtin_cube_id());
    const Entity colored = add_renderer(scene, builtin_cube_id());
    scene.registry().emplace<DemoColor>(colored, DemoColor{.r = 0.1F, .g = 0.2F, .b = 0.3F});

    attach_demo_colors(scene.registry());

    CHECK_FALSE(scene.registry().has<MeshRenderer>(group)); // no default cube
    CHECK_FALSE(scene.registry().has<DemoColor>(group));    // nothing to color
    CHECK(scene.registry().has<DemoColor>(drawn));
    CHECK(scene.registry().get<DemoColor>(colored).g == 0.2F); // an existing color is kept
    CHECK(scene.registry().get<MeshRenderer>(drawn).mesh == builtin_cube_id());
}

namespace {

// Adds `<name>.material.json` (a default material) with a fresh sidecar to a project and returns
// its id; `text` replaces the file content when given (an invalid or hostile material file).
AssetId add_material(const SphereProject& project, const std::string& name,
                     const std::string* text = nullptr) {
    const std::filesystem::path file = project.dir.root / "Assets" / (name + ".material.json");
    if (text != nullptr) {
        aurore::test::write_text_file(file, *text);
    } else {
        aurore::assets::write_material_file(file, aurore::assets::MaterialAsset{});
    }
    const AssetId id = AssetId::generate();
    aurore::test::write_sidecar(file, id, aurore::assets::AssetKind::Material);
    return id;
}

Entity add_material_ref(Scene& scene, AssetId mesh, AssetId material) {
    const Entity entity = add_renderer(scene, mesh);
    scene.registry().emplace<MaterialRef>(entity, MaterialRef{.material = material});
    return entity;
}

} // namespace

TEST_CASE("Material references resolve once per distinct id and report an unresolved id once",
          "[editor][resolution][material]") {
    const SphereProject project;
    const AssetId good = add_material(project, "good");
    const std::string garbage = "{ not json";
    const AssetId broken = add_material(project, "broken", &garbage);
    const AssetId stale = AssetId::generate();
    Session session(project.dir.root);
    Scene scene;
    add_material_ref(scene, builtin_cube_id(), good);
    add_material_ref(scene, builtin_cube_id(), good); // same material: still one resolve
    add_material_ref(scene, builtin_cube_id(), broken);
    add_material_ref(scene, builtin_cube_id(), broken);
    add_material_ref(scene, builtin_cube_id(), stale);
    add_renderer(scene, builtin_cube_id()); // no reference: resolves nothing

    const auto resolution = resolve_material_references(scene.registry(), session.manager);

    CHECK(resolution.distinct_ids == 3);
    REQUIRE(resolution.unresolved.size() == 2); // one entry per id, not per entity
    CHECK(resolution.unresolved[0].id == broken);
    CHECK(resolution.unresolved[0].status == ResolveStatus::ImportFailed);
    CHECK_FALSE(resolution.unresolved[0].detail.empty());
    CHECK(resolution.unresolved[1].id == stale);
    CHECK(resolution.unresolved[1].status == ResolveStatus::NotInCatalog);
    CHECK(session.manager.find_material(good) != nullptr);
    CHECK(session.manager.find_material(broken) == nullptr);
    CHECK(session.manager.find_material(stale) == nullptr);
    // One slot for the one loadable material; the failures leaked none.
    CHECK(session.manager.residency.material_table().size() == 1);
}

TEST_CASE("A scene without material references resolves no material", "[editor][resolution]") {
    const SphereProject project;
    Session session(project.dir.root);
    Scene scene;
    add_renderer(scene, builtin_cube_id());
    // A reference that names nothing (the null id) is not resolved either.
    add_material_ref(scene, builtin_cube_id(), AssetId::null());

    const auto resolution = resolve_material_references(scene.registry(), session.manager);

    CHECK(resolution.distinct_ids == 0);
    CHECK(resolution.unresolved.empty());
    CHECK(session.manager.residency.material_table().records().empty());
}

TEST_CASE("A saved scene reloads its material references in a fresh session and keeps an "
          "unresolved one through save and load",
          "[editor][resolution][material]") {
    const SphereProject project;
    const AssetId good = add_material(project, "good");
    const AssetId stale = AssetId::generate();
    TempDir files{"aurore_editor_material_scene_"};
    const std::filesystem::path scene_file = files.root / "level.json";
    {
        Scene scene;
        add_material_ref(scene, builtin_cube_id(), good);
        add_material_ref(scene, kSphereId, stale);
        add_renderer(scene, builtin_cube_id());
        REQUIRE(scene.save(scene_file));
    }

    Session fresh(project.dir.root); // a new process: no material resident yet
    REQUIRE(fresh.manager.find_material(good) == nullptr);
    auto current = std::make_unique<Scene>();
    SelectionState selection;
    EditHistory history;
    aurore::editor::SceneResolution resolution;
    REQUIRE(aurore::editor::load_scene_preserving_selection(
        current, selection, history, scene_file, [&](Scene& loaded) {
            resolution = prepare_editor_scene(loaded.registry(), fresh.manager);
        }));

    CHECK(resolution.materials.distinct_ids == 2);
    REQUIRE(resolution.materials.unresolved.size() == 1);
    CHECK(resolution.materials.unresolved[0].id == stale);
    CHECK(fresh.manager.find_material(good) != nullptr);

    // Saving the loaded scene again keeps both references, the unresolved one unchanged.
    const std::filesystem::path resaved = files.root / "resaved.json";
    REQUIRE(current->save(resaved));
    std::vector<std::string> ids;
    std::ifstream file(resaved);
    for (const auto& entity : nlohmann::json::parse(file).at("entities")) {
        const auto& components = entity.at("components");
        if (components.contains("MaterialRef")) {
            ids.push_back(components.at("MaterialRef").at("material").get<std::string>());
        }
    }
    std::sort(ids.begin(), ids.end());
    std::vector<std::string> expected = {good.to_string(), stale.to_string()};
    std::sort(expected.begin(), expected.end());
    CHECK(ids == expected);
}

TEST_CASE("The initial demo scene still gives every Transform entity a cube and a color",
          "[editor][resolution]") {
    Scene scene;
    const Entity bare = scene.registry().create();
    scene.registry().emplace<Transform>(bare, Transform{});
    const Entity with_mesh = add_renderer(scene, kSphereId, 5);

    attach_default_renderables(scene.registry(), builtin_cube_id());

    REQUIRE(scene.registry().has<MeshRenderer>(bare));
    CHECK(scene.registry().get<MeshRenderer>(bare).mesh == builtin_cube_id());
    CHECK(scene.registry().has<DemoColor>(bare));
    // An entity that already has a mesh keeps it (the demo sphere).
    CHECK(scene.registry().get<MeshRenderer>(with_mesh).mesh == kSphereId);
    CHECK(scene.registry().get<MeshRenderer>(with_mesh).first_index == 5);
    CHECK(scene.registry().has<DemoColor>(with_mesh));
}

TEST_CASE("A vegetation's plant meshes and part materials resolve with the scene's references",
          "[editor][resolution][vegetation]") {
    // 0038:T003: a stored plant draws its type's mesh with its parts' materials, so a scene load
    // makes them resident like an entity's mesh and material.
    const SphereProject project;
    const AssetId leaf = add_material(project, "leaf");
    Session session(project.dir.root);
    Scene scene;
    add_renderer(scene, kSphereId); // shared with a plant type: still one resolve
    aurore::world::Vegetation vegetation;
    aurore::world::PlantType type;
    type.mesh = kSphereId;
    aurore::world::PlantPart part;
    part.material = leaf;
    type.parts = {part, part};
    aurore::world::PlantType missing;
    missing.mesh = AssetId::generate();
    vegetation.plant_types = {type, missing};
    const Entity holder = scene.registry().create();
    scene.registry().emplace<aurore::world::Vegetation>(holder, vegetation);

    const auto meshes = resolve_mesh_references(scene.registry(), session.manager);
    CHECK(meshes.distinct_ids == 2);
    REQUIRE(meshes.unresolved.size() == 1);
    CHECK(meshes.unresolved[0].id == missing.mesh);
    session.finish_loads();
    CHECK(session.manager.find(kSphereId) != nullptr);

    const auto materials = resolve_material_references(scene.registry(), session.manager);
    CHECK(materials.distinct_ids == 1);
    CHECK(materials.unresolved.empty());
    CHECK(session.manager.find_material(leaf) != nullptr);
}
