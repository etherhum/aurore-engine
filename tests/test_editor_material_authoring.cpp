#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/materials/material_params.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>

#include "../editor/edit_history.hpp"
#include "../editor/material_authoring.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "material_slots.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetKind;
using aurore::assets::MaterialAsset;
using aurore::assets::TextureSlot;
using aurore::core::AssetId;
using aurore::ecs::Entity;
using aurore::editor::AssetMaterialApplier;
using aurore::editor::assign_material;
using aurore::editor::create_and_assign_material;
using aurore::editor::EditHistory;
using aurore::editor::material_file_stem;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using Catch::Matchers::ContainsSubstring;

namespace {

// A temporary project with a scene, an editor history wired to the resident materials and
// helpers to add the files a user would have.
struct Session {
    TempDir dir{"aurore_material_authoring_"};
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    aurore::scene_io::Scene scene;
    SelectionState selection;
    EditHistory history;
    AssetMaterialApplier applier{manager};
    Entity entity;

    Session() {
        aurore::test::write_project(dir.root, "Authoring");
        history.set_material_applier(&applier);
        entity = scene.registry().create();
        scene.registry().emplace<MeshRenderer>(entity, MeshRenderer{});
        manager.database.open_project(aurore::assets::load_project(dir.root).value());
    }
    [[nodiscard]] std::filesystem::path assets() const {
        return dir.root / "Assets";
    }
    aurore::ecs::Registry& registry() {
        return scene.registry();
    }
    AssetId add_texture(const std::string& relative, const char* fixture = "rgba_4x2.png") {
        const std::filesystem::path target = assets() / relative;
        std::filesystem::create_directories(target.parent_path());
        std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / fixture,
                                   target, std::filesystem::copy_options::overwrite_existing);
        const AssetId id = AssetId::generate();
        aurore::test::write_sidecar(target, id, AssetKind::Texture);
        reopen();
        return id;
    }
    AssetId add_material(const std::string& relative, const MaterialAsset& material) {
        const std::filesystem::path target = assets() / relative;
        std::filesystem::create_directories(target.parent_path());
        aurore::assets::write_material_file(target, material);
        const AssetId id = AssetId::generate();
        aurore::test::write_sidecar(target, id, AssetKind::Material);
        reopen();
        return id;
    }
    void reopen() {
        manager.database.open_project(aurore::assets::load_project(dir.root).value());
    }
    [[nodiscard]] AssetId assigned() {
        return registry().has<MaterialRef>(entity) ? registry().get<MaterialRef>(entity).material
                                                   : AssetId::null();
    }
    [[nodiscard]] aurore::materials::MaterialParams record_of(const AssetId& material) const {
        return manager.find_material(material)->instance.params();
    }
};

} // namespace

TEST_CASE("material_file_stem accepts plain names and refuses what cannot be a project file",
          "[editor][material][authoring]") {
    CHECK(material_file_stem("Rock").value() == "Rock");
    CHECK(material_file_stem("  Painted Steel (2)  ").value() == "Painted Steel (2)");
    CHECK(material_file_stem("a_b-c.d").value() == "a_b-c.d");
    CHECK(material_file_stem(std::string(64, 'x')).has_value());

    for (const std::string& bad : {std::string(),
                                   std::string("   "),
                                   std::string(65, 'x'),
                                   std::string(".hidden"),
                                   std::string("trailing."),
                                   std::string("a/b"),
                                   std::string("a\\b"),
                                   std::string("a:b"),
                                   std::string("a*b"),
                                   std::string("a?b"),
                                   std::string("a\"b"),
                                   std::string("a<b"),
                                   std::string("a|b"),
                                   std::string("tab\tname"),
                                   std::string("..\\x"),
                                   std::string("na\xC3\xAFve"),
                                   std::string("con"),
                                   std::string("NUL"),
                                   std::string("Com1"),
                                   std::string("lpt9.txt"),
                                   std::string("aux ")}) {
        INFO(bad);
        CHECK_FALSE(material_file_stem(bad).has_value());
    }
    CHECK(material_file_stem("com10").has_value()); // not a reserved device name
}

TEST_CASE("assign_material makes the material resident, sets the reference and is one undo step",
          "[editor][material][authoring]") {
    Session session;
    const AssetId rock = session.add_material("Materials/rock.material.json", MaterialAsset{});

    const auto result =
        assign_material(session.manager, session.registry(), session.history, session.entity, rock);

    REQUIRE(result.ok);
    CHECK(session.assigned() == rock);
    CHECK(session.manager.find_material(rock) != nullptr);
    REQUIRE(session.history.undo_count() == 1);

    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK_FALSE(session.registry().has<MaterialRef>(session.entity));
    REQUIRE(session.history.redo(session.scene, session.selection));
    CHECK(session.assigned() == rock);
    // Replaying an assignment never re-resolves and never leaks a slot.
    CHECK(session.manager.residency.material_table().size() == 1);
}

TEST_CASE("assign_material replaces and clears a reference, and assigning the same changes nothing",
          "[editor][material][authoring]") {
    Session session;
    const AssetId rock = session.add_material("Materials/rock.material.json", MaterialAsset{});
    const AssetId wood = session.add_material("Materials/wood.material.json", MaterialAsset{});
    REQUIRE(
        assign_material(session.manager, session.registry(), session.history, session.entity, rock)
            .ok);

    CHECK(
        assign_material(session.manager, session.registry(), session.history, session.entity, rock)
            .ok);
    CHECK(session.history.undo_count() == 1); // the repeat recorded nothing

    REQUIRE(
        assign_material(session.manager, session.registry(), session.history, session.entity, wood)
            .ok);
    CHECK(session.assigned() == wood);
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            AssetId::null())
                .ok);
    CHECK_FALSE(session.registry().has<MaterialRef>(session.entity));
    REQUIRE(session.history.undo_count() == 3);

    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.assigned() == wood);
    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.assigned() == rock);
}

TEST_CASE("assign_material that cannot succeed changes nothing and records nothing",
          "[editor][material][authoring]") {
    Session session;
    const AssetId rock = session.add_material("Materials/rock.material.json", MaterialAsset{});
    REQUIRE(
        assign_material(session.manager, session.registry(), session.history, session.entity, rock)
            .ok);
    const std::size_t undo_before = session.history.undo_count();

    SECTION("an id the catalog does not know") {
        const auto result = assign_material(session.manager, session.registry(), session.history,
                                            session.entity, AssetId::generate());
        CHECK_FALSE(result.ok);
        CHECK_FALSE(result.message.empty());
    }
    SECTION("a material file that is invalid") {
        const std::filesystem::path file = session.assets() / "Materials" / "bad.material.json";
        aurore::test::write_text_file(file, "{ not json");
        const AssetId bad = AssetId::generate();
        aurore::test::write_sidecar(file, bad, AssetKind::Material);
        session.reopen();
        CHECK_FALSE(assign_material(session.manager, session.registry(), session.history,
                                    session.entity, bad)
                        .ok);
        CHECK(session.manager.find_material(bad) == nullptr);
    }
    SECTION("an asset that is not a material") {
        const AssetId texture = session.add_texture("Textures/t.png");
        CHECK_FALSE(assign_material(session.manager, session.registry(), session.history,
                                    session.entity, texture)
                        .ok);
    }
    SECTION("a full material table") {
        const AssetId wood = session.add_material("Materials/wood.material.json", MaterialAsset{});
        const auto held =
            aurore::test::leave_free_slots(session.manager.residency.material_table(), 0);
        const auto result = assign_material(session.manager, session.registry(), session.history,
                                            session.entity, wood);
        CHECK_FALSE(result.ok);
        CHECK(session.manager.find_material(wood) == nullptr);
    }
    SECTION("an entity without a mesh") {
        const Entity bare = session.registry().create();
        CHECK_FALSE(
            assign_material(session.manager, session.registry(), session.history, bare, rock).ok);
        CHECK_FALSE(session.registry().has<MaterialRef>(bare));
        CHECK_FALSE(assign_material(session.manager, session.registry(), session.history,
                                    aurore::ecs::kNullEntity, rock)
                        .ok);
    }

    CHECK(session.assigned() == rock);
    CHECK(session.history.undo_count() == undo_before);
}

TEST_CASE("create_and_assign_material writes the file, mints the sidecar and assigns as one step",
          "[editor][material][authoring]") {
    Session session;

    const auto result = create_and_assign_material(
        session.manager, session.registry(), session.history, session.entity, "Brushed Steel");

    REQUIRE(result.ok);
    const std::filesystem::path file =
        session.assets() / "Materials" / "Brushed Steel.material.json";
    REQUIRE(std::filesystem::is_regular_file(file));
    const MaterialAsset written = aurore::assets::load_material_file(file);
    CHECK(written == aurore::editor::new_material_defaults());
    const AssetId id = session.assigned();
    REQUIRE_FALSE(id.is_null());
    CHECK(session.manager.database.catalog().find(id)->kind == AssetKind::Material);
    CHECK(session.manager.find_material(id) != nullptr);
    CHECK_FALSE(session.manager.material_dirty(id));
    REQUIRE(session.history.undo_count() == 1);

    // Undo removes the assignment only: the file is a project asset like an imported mesh.
    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK_FALSE(session.registry().has<MaterialRef>(session.entity));
    CHECK(std::filesystem::is_regular_file(file));
    REQUIRE(session.history.redo(session.scene, session.selection));
    CHECK(session.assigned() == id);
}

TEST_CASE("create_and_assign_material refuses a bad or taken name and creates nothing",
          "[editor][material][authoring]") {
    Session session;
    REQUIRE(create_and_assign_material(session.manager, session.registry(), session.history,
                                       session.entity, "Taken")
                .ok);
    const AssetId before = session.assigned();
    const std::size_t undo_before = session.history.undo_count();
    const std::size_t entries_before =
        session.manager.database.catalog().entries_of_kind(AssetKind::Material).size();

    for (const std::string& name :
         {std::string("Taken"), std::string(""), std::string("a/b"), std::string("..")}) {
        INFO(name);
        CHECK_FALSE(create_and_assign_material(session.manager, session.registry(), session.history,
                                               session.entity, name)
                        .ok);
    }
    const Entity bare = session.registry().create();
    CHECK_FALSE(create_and_assign_material(session.manager, session.registry(), session.history,
                                           bare, "NoMesh")
                    .ok);

    CHECK(session.assigned() == before);
    CHECK(session.history.undo_count() == undo_before);
    CHECK(session.manager.database.catalog().entries_of_kind(AssetKind::Material).size() ==
          entries_before);
    CHECK_FALSE(std::filesystem::exists(session.assets() / "Materials" / "NoMesh.material.json"));
    CHECK(aurore::test::count_temporary_files(session.dir.root) == 0);
}

TEST_CASE("A texture slot change is one step that undoes through the resident material",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    const AssetId texture = session.add_texture("Textures/color.png");
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const std::size_t undo_before = session.history.undo_count();
    CHECK(session.record_of(material).base_color_texture == aurore::rhi::kInvalidBindlessIndex);

    const auto result = aurore::editor::set_material_texture(
        session.manager, session.history, material, TextureSlot::BaseColor, texture);

    REQUIRE(result.ok);
    CHECK(session.history.undo_count() == undo_before + 1);
    CHECK(session.manager.find_material(material)->asset.texture(TextureSlot::BaseColor) ==
          texture);
    CHECK(session.manager.material_dirty(material));
    CHECK(session.record_of(material).base_color_texture != aurore::rhi::kInvalidBindlessIndex);

    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.manager.find_material(material)->asset.texture(TextureSlot::BaseColor).is_null());
    CHECK(session.record_of(material).base_color_texture == aurore::rhi::kInvalidBindlessIndex);
    REQUIRE(session.history.redo(session.scene, session.selection));
    CHECK(session.record_of(material).base_color_texture != aurore::rhi::kInvalidBindlessIndex);

    // Clearing the slot is a step too; setting what is already there is none.
    const std::size_t undo_now = session.history.undo_count();
    CHECK(aurore::editor::set_material_texture(session.manager, session.history, material,
                                               TextureSlot::BaseColor, texture)
              .ok);
    CHECK(session.history.undo_count() == undo_now);
    REQUIRE(aurore::editor::set_material_texture(session.manager, session.history, material,
                                                 TextureSlot::BaseColor, AssetId::null())
                .ok);
    CHECK(session.history.undo_count() == undo_now + 1);
}

TEST_CASE("Undoing the clear of an unresolvable slot keeps the history",
          "[editor][material][authoring]") {
    // The file references a texture that is not in the catalog (its slot stays empty). Clearing the
    // slot and undoing hands the file's reference back; that must not be refused as a failed
    // apply, which would clear the whole undo/redo history.
    Session session;
    MaterialAsset file;
    file.texture(TextureSlot::Normal) = AssetId::generate();
    const AssetId material = session.add_material("Materials/m.material.json", file);
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    REQUIRE(aurore::editor::set_material_texture(session.manager, session.history, material,
                                                 TextureSlot::Normal, AssetId::null())
                .ok);
    const std::size_t undo_count = session.history.undo_count();
    REQUIRE(undo_count >= 2);

    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.manager.find_material(material)->asset == file);
    CHECK(session.history.undo_count() == undo_count - 1); // the earlier assignment is still there
    CHECK(session.history.redo_count() == 1);
    REQUIRE(session.history.redo(session.scene, session.selection));
    CHECK(session.manager.find_material(material)->asset.texture(TextureSlot::Normal).is_null());
    CHECK(session.history.undo_count() == undo_count);
}

TEST_CASE("A texture that cannot be used leaves the material unchanged and records nothing",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    const AssetId texture = session.add_texture("Textures/color.png");
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const MaterialAsset before = session.manager.find_material(material)->asset;
    const std::size_t undo_before = session.history.undo_count();

    SECTION("an id the catalog does not know") {
        CHECK_FALSE(aurore::editor::set_material_texture(session.manager, session.history, material,
                                                         TextureSlot::Normal, AssetId::generate())
                        .ok);
    }
    SECTION("a material asset used as a texture") {
        CHECK_FALSE(aurore::editor::set_material_texture(session.manager, session.history, material,
                                                         TextureSlot::Normal, material)
                        .ok);
    }
    SECTION("an image that cannot be decoded") {
        const AssetId bad = session.add_texture("Textures/bad.png", "truncated.png");
        CHECK_FALSE(aurore::editor::set_material_texture(session.manager, session.history, material,
                                                         TextureSlot::Normal, bad)
                        .ok);
    }
    SECTION("a full device texture table") {
        session.device.set_texture_capacity(0);
        const auto result = aurore::editor::set_material_texture(
            session.manager, session.history, material, TextureSlot::Roughness, texture);
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("not changed"));
    }
    SECTION("a material that is not resident") {
        CHECK_FALSE(aurore::editor::set_material_texture(session.manager, session.history,
                                                         AssetId::generate(), TextureSlot::Normal,
                                                         texture)
                        .ok);
    }

    CHECK(session.manager.find_material(material)->asset == before);
    CHECK_FALSE(session.manager.material_dirty(material));
    CHECK(session.history.undo_count() == undo_before);
}

TEST_CASE("A texture file outside the project is copied to Assets/Textures with its sidecar",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const TempDir elsewhere("aurore_picked_");
    const std::filesystem::path picked = elsewhere.root / "wall.png";
    std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "rgba_4x2.png",
                               picked);
    const std::size_t undo_before = session.history.undo_count();

    const auto result = aurore::editor::set_material_texture_from_file(
        session.manager, session.history, material, TextureSlot::Normal, picked);

    REQUIRE(result.ok);
    const std::filesystem::path copy = session.assets() / "Textures" / "wall.png";
    CHECK(std::filesystem::is_regular_file(copy));
    CHECK(std::filesystem::is_regular_file(copy.string() + ".meta.json"));
    CHECK(std::filesystem::is_regular_file(picked)); // the original is left alone
    const AssetId texture =
        session.manager.find_material(material)->asset.texture(TextureSlot::Normal);
    REQUIRE_FALSE(texture.is_null());
    CHECK(session.manager.database.catalog().find(texture)->relative_path.generic_string() ==
          "Textures/wall.png");
    CHECK(session.history.undo_count() == undo_before + 1);

    // Undo restores the slot; the copied file stays a valid project asset.
    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.manager.find_material(material)->asset.texture(TextureSlot::Normal).is_null());
    CHECK(std::filesystem::is_regular_file(copy));

    // The same outside file again is refused rather than overwriting the copy.
    const auto again = aurore::editor::set_material_texture_from_file(
        session.manager, session.history, material, TextureSlot::Normal, picked);
    CHECK_FALSE(again.ok);
    CHECK_THAT(again.message, ContainsSubstring("already exists"));
}

TEST_CASE("A texture file already in the project is used in place",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const std::filesystem::path inside = session.assets() / "Stuff" / "inplace.jpg";
    std::filesystem::create_directories(inside.parent_path());
    std::filesystem::copy_file(
        std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "red_blue_16x16.jpg", inside);

    REQUIRE(aurore::editor::set_material_texture_from_file(session.manager, session.history,
                                                           material, TextureSlot::BaseColor, inside)
                .ok);

    CHECK_FALSE(std::filesystem::exists(session.assets() / "Textures"));
    CHECK(std::filesystem::is_regular_file(inside.string() + ".meta.json"));
    // Choosing it again reuses the sidecar and yields the same asset.
    const AssetId first =
        session.manager.find_material(material)->asset.texture(TextureSlot::BaseColor);
    const auto texture = aurore::editor::import_texture_file(session.manager, inside);
    CHECK(texture.error.empty());
    CHECK(texture.id == first);
}

TEST_CASE("A texture file that is not an image changes nothing and leaves no copy",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const TempDir elsewhere("aurore_picked_bad_");
    const std::filesystem::path picked = elsewhere.root / "broken.png";
    std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "truncated.png",
                               picked);
    const std::size_t undo_before = session.history.undo_count();

    const auto result = aurore::editor::set_material_texture_from_file(
        session.manager, session.history, material, TextureSlot::Normal, picked);

    CHECK_FALSE(result.ok);
    CHECK(session.history.undo_count() == undo_before);
    // The project is exactly as before: the copy and the Textures folder this call created are
    // gone.
    CHECK_FALSE(std::filesystem::exists(session.assets() / "Textures"));
    CHECK(session.manager.database.catalog().entries_of_kind(AssetKind::Texture).empty());
}

TEST_CASE("A live value drag is one history step and undoes through the resident material",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const std::size_t undo_before = session.history.undo_count();
    const MaterialAsset original = session.manager.find_material(material)->asset;

    session.history.begin_edit<aurore::assets::MaterialAsset>(session.registry(), material);
    MaterialAsset values = original;
    for (int i = 1; i <= 30; ++i) {
        values.roughness_factor = static_cast<float>(i) / 60.0F; // ends at 0.5, not the original 1
        REQUIRE(aurore::editor::apply_material_values(session.manager, material, values).ok);
    }
    session.history.end_edit<aurore::assets::MaterialAsset>(session.registry());

    CHECK(session.history.undo_count() == undo_before + 1);
    CHECK(session.manager.find_material(material)->asset.roughness_factor == 0.5F);
    CHECK(session.record_of(material).roughness == 0.5F);

    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.manager.find_material(material)->asset == original);
    CHECK(session.record_of(material).roughness == original.roughness_factor);
    REQUIRE(session.history.redo(session.scene, session.selection));
    CHECK(session.record_of(material).roughness == 0.5F);
}

TEST_CASE("apply_material_values refuses an invalid value and leaves the material unchanged",
          "[editor][material][authoring]") {
    Session session;
    const AssetId material = session.add_material("Materials/m.material.json", MaterialAsset{});
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    const MaterialAsset original = session.manager.find_material(material)->asset;

    MaterialAsset invalid = original;
    invalid.roughness_factor = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(aurore::editor::apply_material_values(session.manager, material, invalid).ok);
    invalid = original;
    invalid.occlusion_strength = 2.0F;
    CHECK_FALSE(aurore::editor::apply_material_values(session.manager, material, invalid).ok);
    CHECK_FALSE(
        aurore::editor::apply_material_values(session.manager, AssetId::generate(), original).ok);

    CHECK(session.manager.find_material(material)->asset == original);
    CHECK_FALSE(session.manager.material_dirty(material));
}

TEST_CASE("save_dirty_materials writes every dirty material and keeps the flag on a failure",
          "[editor][material][authoring]") {
    Session session;
    const AssetId first = session.add_material("Materials/a.material.json", MaterialAsset{});
    const AssetId second = session.add_material("Materials/b.material.json", MaterialAsset{});
    const AssetId clean = session.add_material("Materials/c.material.json", MaterialAsset{});
    REQUIRE(
        assign_material(session.manager, session.registry(), session.history, session.entity, clean)
            .ok);
    for (const AssetId& id : {first, second}) {
        REQUIRE(session.manager.resolve_material(id).ok());
        MaterialAsset edited = session.manager.find_material(id)->asset;
        edited.roughness_factor = 0.125F;
        REQUIRE(aurore::editor::apply_material_values(session.manager, id, edited).ok);
    }
    CHECK(aurore::editor::dirty_material_labels(session.manager).size() == 2);
    CHECK(aurore::editor::dirty_material_labels(session.manager).front() ==
          "Materials/a.material.json");

    SECTION("every dirty material is written and clean ones are not touched") {
        const auto summary = aurore::editor::save_dirty_materials(session.manager);

        CHECK(summary.saved == 2);
        CHECK(summary.failures.empty());
        CHECK(session.manager.dirty_materials().empty());
        CHECK(aurore::assets::load_material_file(session.assets() / "Materials" / "a.material.json")
                  .roughness_factor == 0.125F);
        CHECK(aurore::assets::load_material_file(session.assets() / "Materials" / "c.material.json")
                  .roughness_factor == 1.0F);
        CHECK(aurore::test::count_temporary_files(session.dir.root) == 0);
        // A second save has nothing to do.
        CHECK(aurore::editor::save_dirty_materials(session.manager).saved == 0);
    }
    SECTION("a write failure keeps that material dirty and still writes the others") {
        const std::filesystem::path blocked = session.assets() / "Materials" / "a.material.json";
        std::filesystem::remove(blocked);
        std::filesystem::create_directory(blocked); // a folder where the file must go

        const auto summary = aurore::editor::save_dirty_materials(session.manager);

        CHECK(summary.saved == 1);
        REQUIRE(summary.failures.size() == 1);
        CHECK_THAT(summary.failures[0], ContainsSubstring("a.material.json"));
        CHECK(session.manager.material_dirty(first));
        CHECK_FALSE(session.manager.material_dirty(second));

        std::filesystem::remove(blocked);
        CHECK(aurore::editor::save_dirty_materials(session.manager).saved == 1);
        CHECK(session.manager.dirty_materials().empty());
    }
}

TEST_CASE("A refused copy leaves an existing Assets/Textures folder and its files alone",
          "[editor][material][authoring]") {
    Session session;
    const AssetId kept = session.add_texture("Textures/kept.png");
    const TempDir elsewhere("aurore_picked_rollback_");
    const std::filesystem::path picked = elsewhere.root / "broken.png";
    std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "truncated.png",
                               picked);

    const auto result = aurore::editor::import_texture_file(session.manager, picked);

    CHECK_FALSE(result.error.empty());
    CHECK(result.id.is_null());
    CHECK_FALSE(std::filesystem::exists(session.assets() / "Textures" / "broken.png"));
    CHECK(std::filesystem::is_regular_file(session.assets() / "Textures" / "kept.png"));
    CHECK(session.manager.database.catalog().find(kept) != nullptr);
}

TEST_CASE("The foliage values reach the device record and undo as one step",
          "[editor][material][authoring][foliage]") {
    // 0038:T001 (ADR-0037 section 2): the material's alpha mask, cutoff, double-sidedness and
    // translucency become the MaterialParams flags and its last two words.
    Session session;
    const AssetId material = session.add_material("Materials/leaf.material.json", MaterialAsset{});
    REQUIRE(assign_material(session.manager, session.registry(), session.history, session.entity,
                            material)
                .ok);
    CHECK(session.record_of(material).flags == 0U);
    const std::size_t undo_before = session.history.undo_count();

    session.history.begin_edit<aurore::assets::MaterialAsset>(session.registry(), material);
    MaterialAsset values = session.manager.find_material(material)->asset;
    values.alpha_mode = aurore::assets::AlphaMode::Mask;
    values.alpha_cutoff = 0.3F;
    values.double_sided = true;
    values.translucency = 0.5F;
    REQUIRE(aurore::editor::apply_material_values(session.manager, material, values).ok);
    session.history.end_edit<aurore::assets::MaterialAsset>(session.registry());

    CHECK(session.history.undo_count() == undo_before + 1);
    const aurore::materials::MaterialParams record = session.record_of(material);
    CHECK(record.flags ==
          (aurore::materials::kMaterialFlagAlphaMask | aurore::materials::kMaterialFlagDoubleSided |
           aurore::materials::kMaterialFlagTranslucency));
    CHECK(record.alpha_cutoff == 0.3F);
    CHECK(record.translucency == 0.5F);

    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.record_of(material).flags == 0U);
    CHECK(session.manager.find_material(material)->asset == MaterialAsset{});
    REQUIRE(session.history.redo(session.scene, session.selection));
    CHECK(session.record_of(material).flags == record.flags);

    // A refused value changes nothing.
    MaterialAsset invalid = values;
    invalid.alpha_cutoff = 2.0F;
    CHECK_FALSE(aurore::editor::apply_material_values(session.manager, material, invalid).ok);
    CHECK(session.record_of(material).alpha_cutoff == 0.3F);
}
