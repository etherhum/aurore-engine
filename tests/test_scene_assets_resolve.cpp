#include <aurore/assets/asset_metadata.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <vector>

#include "../editor/builtin_assets.hpp"
#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::ResolveStatus;
using aurore::core::AssetId;
using aurore::editor::builtin_cube_id;
using aurore::editor::SceneAssets;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

// sphere.glb's committed identity (see test_asset_catalog.cpp).
const AssetId kSphereId = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");

// A temp project whose Assets/models/ holds a copy of the committed sphere.glb with its sidecar.
struct SphereProject {
    TempDir dir{"aurore_resolve_"};
    std::filesystem::path source;

    SphereProject() {
        write_project(dir.root, "Resolve");
        const std::filesystem::path sandbox =
            std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets";
        source = dir.root / "Assets" / "models" / "sphere.glb";
        std::filesystem::create_directories(source.parent_path());
        std::filesystem::copy_file(sandbox / "sphere.glb", source);
        std::filesystem::copy_file(sandbox / "sphere.glb.meta.json",
                                   source.string() + ".meta.json");
    }
    [[nodiscard]] aurore::assets::Project open() const {
        return aurore::assets::load_project(dir.root).value();
    }
};

MeshAsset cube_like_mesh() {
    return MeshAsset{
        .vertex_buffer = {.id = 900},
        .index_buffer = {.id = 901},
        .index_count = 36,
        .bounds = {.min = {-0.5F, -0.5F, -0.5F}, .max = {0.5F, 0.5F, 0.5F}, .valid = true}};
}

} // namespace

TEST_CASE("resolve loads a cataloged id without any manual preloading", "[assets][resolve]") {
    const SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    REQUIRE(manager.find(kSphereId) == nullptr);
    CHECK(device.buffers_created() == 0);

    const auto result = manager.resolve(kSphereId);

    CHECK(result.status == ResolveStatus::Loaded);
    CHECK(result.ok());
    const MeshAsset* mesh = manager.find(kSphereId);
    REQUIRE(mesh != nullptr);
    CHECK(mesh->vertex_buffer.valid());
    CHECK(mesh->index_buffer.valid());
    CHECK(mesh->index_count > 0);
    CHECK(mesh->bounds.valid);
}

TEST_CASE("Resolving the same id again, or load_mesh of its path, uploads exactly once",
          "[assets][resolve]") {
    const SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    REQUIRE(manager.resolve(kSphereId).status == ResolveStatus::Loaded);
    const std::size_t buffers = device.buffers_created();
    const std::size_t uploads = device.uploads();
    REQUIRE(buffers == 3); // position, index and attribute buffers
    REQUIRE(uploads == 3);
    const MeshAsset first = *manager.find(kSphereId);

    CHECK(manager.resolve(kSphereId).status == ResolveStatus::AlreadyLoaded);
    CHECK(manager.load_mesh(project.source) == kSphereId);

    CHECK(device.buffers_created() == buffers);
    CHECK(device.uploads() == uploads);
    const MeshAsset* again = manager.find(kSphereId);
    REQUIRE(again != nullptr);
    CHECK(again->vertex_buffer == first.vertex_buffer);
    CHECK(again->index_buffer == first.index_buffer);
}

TEST_CASE("resolve reports every failure as a status with a cause and never substitutes a mesh",
          "[assets][resolve]") {
    SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};

    SECTION("no project is open") {
        const auto result = manager.resolve(kSphereId);
        CHECK(result.status == ResolveStatus::NotInCatalog);
        CHECK_THAT(result.detail, ContainsSubstring("no project is open"));
    }
    SECTION("a stale id that no sidecar claims") {
        manager.database.open_project(project.open());
        const AssetId stale = AssetId::generate();
        const auto result = manager.resolve(stale);
        CHECK(result.status == ResolveStatus::NotInCatalog);
        CHECK_THAT(result.detail, ContainsSubstring(stale.to_string()));
        CHECK(manager.find(stale) == nullptr);
    }
    SECTION("a lost sidecar: the source exists but its identity is gone") {
        std::filesystem::remove(project.source.string() + ".meta.json");
        manager.database.open_project(project.open());
        const auto result = manager.resolve(kSphereId);
        CHECK(result.status == ResolveStatus::NotInCatalog);
        CHECK(std::filesystem::exists(project.source));
        CHECK(manager.find(kSphereId) == nullptr);
    }
    SECTION("the source file was deleted") {
        manager.database.open_project(project.open());
        std::filesystem::remove(project.source);
        const auto result = manager.resolve(kSphereId);
        CHECK(result.status == ResolveStatus::SourceMissing);
        CHECK_THAT(result.detail, ContainsSubstring("sphere.glb"));
        CHECK(manager.find(kSphereId) == nullptr);
    }
    SECTION("the source exists but is not a valid glTF") {
        const AssetId broken = AssetId::generate();
        const auto broken_source = project.dir.root / "Assets" / "broken.glb";
        write_text_file(broken_source, "this is not a glTF file");
        write_sidecar(broken_source, broken);
        manager.database.open_project(project.open());

        const auto result = manager.resolve(broken);

        CHECK(result.status == ResolveStatus::ImportFailed);
        CHECK_THAT(result.detail, ContainsSubstring("broken.glb"));
        CHECK(manager.find(broken) == nullptr);
        // A parse failure happens before any GPU buffer exists (cleanup after a later upload
        // failure is covered by the lifetime test below).
        CHECK(device.live_buffers() == 0);
        // One bad asset does not stop another from resolving.
        CHECK(manager.resolve(kSphereId).status == ResolveStatus::Loaded);
    }
    CHECK(device.buffers_created() <= 3); // at most the one sphere import (3 buffers)
}

TEST_CASE("A fresh SceneAssets over the same project resolves the same ids after a relaunch",
          "[assets][resolve]") {
    const SphereProject project;
    {
        CountingDevice first_launch;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{first_launch, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(project.open());
        REQUIRE(manager.resolve(kSphereId).ok());
    }

    CountingDevice second_launch;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{second_launch, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    CHECK(manager.find(kSphereId) == nullptr); // nothing carried over; nothing preloaded
    CHECK(manager.resolve(kSphereId).status == ResolveStatus::Loaded);
    CHECK(manager.find(kSphereId) != nullptr);
}

TEST_CASE("A project moved to another folder still resolves its ids", "[assets][resolve]") {
    const SphereProject project;
    const TempDir elsewhere("aurore_resolve_moved_");
    const auto moved_root = elsewhere.root / "Relocated" / "MyGame";
    std::filesystem::create_directories(moved_root.parent_path());
    std::filesystem::rename(project.dir.root, moved_root);

    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(moved_root).value());

    CHECK(manager.resolve(kSphereId).status == ResolveStatus::Loaded);
    CHECK(manager.find(kSphereId) != nullptr);
}

TEST_CASE("resolve_path finds a catalog id by its project-relative source path without loading",
          "[assets][resolve]") {
    const SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};

    CHECK_FALSE(manager.database.resolve_path("models/sphere.glb").has_value()); // no project yet

    manager.database.open_project(project.open());
    REQUIRE(manager.database.resolve_path("models/sphere.glb").has_value());
    CHECK(*manager.database.resolve_path("models/sphere.glb") == kSphereId);
    CHECK(manager.database.resolve_path("models/./sphere.glb") ==
          std::optional<AssetId>(kSphereId));
    CHECK_FALSE(manager.database.resolve_path("models/missing.glb").has_value());
    CHECK_FALSE(manager.database.resolve_path("sphere.glb").has_value());
    CHECK(manager.find(kSphereId) == nullptr);
    CHECK(device.buffers_created() == 0);
}

TEST_CASE("open_project rescans, and a failed open keeps the previous project and catalog",
          "[assets][resolve]") {
    const SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.database.catalog().size() == 1);

    const AssetId added = AssetId::generate();
    write_text_file(project.dir.root / "Assets" / "later.glb", "x");
    write_sidecar(project.dir.root / "Assets" / "later.glb", added);
    CHECK(manager.database.catalog().find(added) ==
          nullptr); // derived index: only a rescan sees it
    manager.database.open_project(project.open());
    CHECK(manager.database.catalog().find(added) != nullptr);

    const TempDir other("aurore_resolve_nodir_");
    aurore::assets::Project unreadable;
    unreadable.root = other.root / "nowhere";
    unreadable.name = "Unreadable";
    REQUIRE_THROWS_AS(manager.database.open_project(unreadable), std::runtime_error);
    REQUIRE(manager.database.project().has_value());
    CHECK(manager.database.project()->name == "Resolve");
    CHECK(manager.database.catalog().find(added) != nullptr);
}

TEST_CASE("register_builtin_mesh adopts a mesh under a stable id and rejects bad ids",
          "[assets][resolve]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};

    SECTION("registered id is findable and resolves as already loaded without a project") {
        manager.register_builtin_mesh(builtin_cube_id(), cube_like_mesh());
        const MeshAsset* mesh = manager.find(builtin_cube_id());
        REQUIRE(mesh != nullptr);
        CHECK(mesh->index_count == 36);
        CHECK(manager.resolve(builtin_cube_id()).status == ResolveStatus::AlreadyLoaded);
    }
    SECTION("the null id is rejected") {
        REQUIRE_THROWS_AS(manager.register_builtin_mesh(AssetId::null(), cube_like_mesh()),
                          std::invalid_argument);
    }
    SECTION("an id registered twice is rejected and the first mesh is kept") {
        manager.register_builtin_mesh(builtin_cube_id(), cube_like_mesh());
        MeshAsset other = cube_like_mesh();
        other.index_count = 3;
        REQUIRE_THROWS_AS(manager.register_builtin_mesh(builtin_cube_id(), other),
                          std::invalid_argument);
        CHECK(manager.find(builtin_cube_id())->index_count == 36);
    }
    SECTION("an id already loaded from a project is rejected") {
        const SphereProject project;
        manager.database.open_project(project.open());
        REQUIRE(manager.resolve(kSphereId).ok());
        REQUIRE_THROWS_AS(manager.register_builtin_mesh(kSphereId, cube_like_mesh()),
                          std::invalid_argument);
    }
    SECTION("procedural ids stay distinct, session-only ids") {
        const AssetId a = manager.register_procedural_mesh(cube_like_mesh());
        const AssetId b = manager.register_procedural_mesh(cube_like_mesh());
        CHECK(a != b);
        CHECK(a != builtin_cube_id());
        CHECK(manager.find(a) != nullptr);
    }
}

TEST_CASE("A scene saved with built-in and project mesh references resolves in a fresh process",
          "[assets][resolve][scene]") {
    // The scene file is the only thing carried across the simulated relaunch.
    using aurore::world::MeshRenderer;
    using aurore::world::Transform;
    const SphereProject project;
    const TempDir scene_dir("aurore_resolve_scene_");
    const auto scene_path = scene_dir.root / "scene.json";
    {
        aurore::scene_io::Scene scene;
        const auto cube = scene.registry().create();
        scene.registry().emplace<Transform>(cube, Transform{});
        scene.registry().emplace<MeshRenderer>(cube, MeshRenderer{.mesh = builtin_cube_id()});
        const auto sphere = scene.registry().create();
        scene.registry().emplace<Transform>(sphere, Transform{});
        scene.registry().emplace<MeshRenderer>(sphere, MeshRenderer{.mesh = kSphereId});
        REQUIRE(scene.save(scene_path));
    }

    aurore::scene_io::Scene loaded;
    REQUIRE(loaded.load(scene_path));
    std::vector<AssetId> referenced;
    for (auto [entity, renderer] : aurore::ecs::View<MeshRenderer>(loaded.registry())) {
        (void)entity;
        referenced.push_back(renderer.mesh);
    }
    REQUIRE(referenced.size() == 2);

    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.register_builtin_mesh(builtin_cube_id(), cube_like_mesh()); // editor startup
    manager.database.open_project(project.open());
    for (const AssetId id : referenced) {
        INFO(id.to_string());
        CHECK(manager.resolve(id).ok());
        CHECK(manager.find(id) != nullptr);
    }
}

TEST_CASE("The editor cube's built-in id is a fixed value that scenes already reference",
          "[assets][resolve]") {
    // Persistent contract (ADR-0019 section 2): scene files saved with this id must resolve in
    // every later build, so the literal must never change.
    CHECK(builtin_cube_id().to_string() == "555c2936-7c82-4d9a-87d6-af13f7122587");
    CHECK_FALSE(builtin_cube_id().is_null());
}

TEST_CASE("resolve imports every primitive and keeps the node tree beside the mesh",
          "[assets][resolve][submesh]") {
    const SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve(kSphereId).status == ResolveStatus::Loaded);

    const MeshAsset* mesh = manager.find(kSphereId);
    REQUIRE(mesh != nullptr);
    // sphere.glb holds 102 meshes; four have 5, 9, 6 and 5 primitives and the rest one, so 123
    // primitives (counts read from its JSON chunk).
    REQUIRE(mesh->sub_meshes.size() == 123);
    CHECK(mesh->attribute_buffer.valid());
    CHECK(mesh->index_count == 3121227);

    // Sub-mesh 0 is the first mesh's primitive - what the single-primitive importer used to
    // return - so first_index 0 still draws the same sphere (indices accessor 52 / POSITION 0).
    CHECK(mesh->sub_meshes[0].first_index == 0);
    CHECK(mesh->sub_meshes[0].index_count == 31800);
    REQUIRE(mesh->sub_meshes[0].bounds.valid);
    CHECK(mesh->sub_meshes[0].bounds.min.x == Catch::Approx(-0.0003498372F));
    CHECK(mesh->sub_meshes[0].bounds.max.y == Catch::Approx(0.00035F));
    std::uint32_t expected_first = 0;
    for (const auto& sub_mesh : mesh->sub_meshes) {
        CHECK(sub_mesh.first_index == expected_first);
        expected_first += sub_mesh.index_count;
    }
    CHECK(expected_first == mesh->index_count);

    const auto* nodes = manager.find_nodes(kSphereId);
    REQUIRE(nodes != nullptr);
    REQUIRE(nodes->size() == 119);
    CHECK(nodes->front().name == "Gray Spheres");
    CHECK(std::ranges::count_if(*nodes, [](const auto& n) { return n.parent < 0; }) == 3);
    CHECK(manager.find_nodes(AssetId::generate()) == nullptr);
}

TEST_CASE("a failed import leaves nothing cached, no buffer alive and is retried each resolve",
          "[assets][resolve][lifetime]") {
    SECTION("a refused file") {
        TempDir dir{"aurore_resolve_reject_"};
        write_project(dir.root, "Reject");
        const std::filesystem::path source = dir.root / "Assets" / "reject_skin.gltf";
        std::filesystem::create_directories(source.parent_path());
        std::filesystem::copy_file(
            std::filesystem::path(AURORE_GLTF_FIXTURES_DIR) / "reject_skin.gltf", source);
        const AssetId id = AssetId::generate();
        write_sidecar(source, id);

        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(aurore::assets::load_project(dir.root).value());
        for (int attempt = 0; attempt < 2; ++attempt) {
            const auto result = manager.resolve(id);
            CHECK(result.status == ResolveStatus::ImportFailed);
            CHECK_THAT(result.detail, ContainsSubstring("reject_skin.gltf"));
            CHECK(manager.find(id) == nullptr);
            CHECK(manager.find_nodes(id) == nullptr);
            CHECK(device.live_buffers() == 0);
        }
        CHECK(device.buffers_created() == 0);
    }
    SECTION("a GPU failure while uploading") {
        const SphereProject project;
        CountingDevice device;
        device.fail_creation_at(2); // the index buffer, after the vertex buffer exists
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(project.open());

        const auto failed = manager.resolve(kSphereId);
        CHECK(failed.status == ResolveStatus::ImportFailed);
        CHECK(manager.find(kSphereId) == nullptr);
        CHECK(device.live_buffers() == 0);

        // The failure was transient: the next resolve imports and keeps exactly three buffers.
        CHECK(manager.resolve(kSphereId).status == ResolveStatus::Loaded);
        CHECK(device.live_buffers() == 3);
    }
}

TEST_CASE("rescan_project picks up files added and removed outside the editor",
          "[assets][rescan]") {
    SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.database.catalog().entries().size() == 1);
    const std::uint64_t revision = manager.database.catalog().revision();

    const AssetId added = AssetId::generate();
    write_text_file(project.dir.root / "Assets" / "extra" / "tree.glb", "x");
    write_sidecar(project.dir.root / "Assets" / "extra" / "tree.glb", added);

    const auto result = manager.rescan_project();

    CHECK(result.ok);
    CHECK(result.detail.empty());
    CHECK(manager.database.catalog().revision() > revision);
    REQUIRE(manager.database.catalog().entries().size() == 2);
    REQUIRE(manager.database.catalog().find(added) != nullptr);

    SECTION("a removed source's sidecar disappears from the listing") {
        std::filesystem::remove(project.dir.root / "Assets" / "extra" / "tree.glb.meta.json");
        const std::uint64_t before = manager.database.catalog().revision();
        REQUIRE(manager.rescan_project().ok);
        CHECK(manager.database.catalog().revision() > before);
        CHECK(manager.database.catalog().find(added) == nullptr);
        CHECK(manager.database.catalog().entries().size() == 1);
    }
}

TEST_CASE("rescan_project keeps everything resident, even an asset whose sidecar vanished",
          "[assets][rescan]") {
    SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve(kSphereId).status == ResolveStatus::Loaded);
    const std::size_t live_buffers = device.live_buffers();
    const std::size_t created = device.buffers_created();
    const MeshAsset before = *manager.find(kSphereId);

    std::filesystem::remove(project.source.string() + ".meta.json");
    REQUIRE(manager.rescan_project().ok);

    CHECK(manager.database.catalog().find(kSphereId) == nullptr);
    REQUIRE(manager.find(kSphereId) != nullptr);
    CHECK(manager.find(kSphereId)->vertex_buffer == before.vertex_buffer);
    CHECK(manager.resolve(kSphereId).status == ResolveStatus::AlreadyLoaded);
    CHECK(device.live_buffers() == live_buffers);
    CHECK(device.buffers_created() == created);
}

TEST_CASE("rescan_project reports and keeps the old catalog when it cannot scan",
          "[assets][rescan]") {
    SphereProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};

    SECTION("no project is open") {
        const auto result = manager.rescan_project();
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.detail, ContainsSubstring("no project"));
    }
    SECTION("the Assets folder disappeared") {
        manager.database.open_project(project.open());
        const std::uint64_t revision = manager.database.catalog().revision();
        std::filesystem::remove_all(project.dir.root / "Assets");

        const auto result = manager.rescan_project();

        CHECK_FALSE(result.ok);
        CHECK_FALSE(result.detail.empty());
        CHECK(manager.database.catalog().revision() == revision);
        CHECK(manager.database.catalog().find(kSphereId) != nullptr);
        CHECK(manager.database.catalog().entries().size() == 1);
    }
}
