#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/materials/material_params.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"
#include "material_slots.hpp"
#include "project_test_support.hpp"
#include "record_bytes.hpp"

using aurore::assets::AssetKind;
using aurore::assets::AssetMetadata;
using aurore::assets::compute_content_hash;
using aurore::assets::load_material_file;
using aurore::assets::MaterialAsset;
using aurore::assets::ResolveStatus;
using aurore::assets::TextureRole;
using aurore::assets::TextureSlot;
using aurore::core::AssetId;
using aurore::editor::SceneAssets;
using aurore::materials::MaterialParams;
using aurore::rhi::Format;
using aurore::rhi::kInvalidBindlessIndex;
using aurore::test::count_temporary_files;
using aurore::test::CountingDevice;
using aurore::test::leave_free_slots;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

// A temporary project whose textures are copies of the small image fixtures (each copy is its
// own asset with its own id) and whose materials are written through the engine's own writer.
struct ResidentProject {
    TempDir dir{"aurore_resident_"};

    ResidentProject() {
        write_project(dir.root, "Resident");
    }
    [[nodiscard]] std::filesystem::path assets() const {
        return dir.root / "Assets";
    }
    [[nodiscard]] aurore::assets::Project open() const {
        return aurore::assets::load_project(dir.root).value();
    }
    AssetId add_texture(const std::string& relative, const char* fixture = "rgba_4x2.png") const {
        const std::filesystem::path target = assets() / relative;
        std::filesystem::create_directories(target.parent_path());
        std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / fixture,
                                   target, std::filesystem::copy_options::overwrite_existing);
        const AssetId id = AssetId::generate();
        write_sidecar(target, id, AssetKind::Texture);
        return id;
    }
    AssetId add_material(const std::string& relative, const MaterialAsset& material) const {
        const std::filesystem::path target = assets() / relative;
        std::filesystem::create_directories(target.parent_path());
        aurore::assets::write_material_file(target, material);
        const AssetId id = AssetId::generate();
        write_sidecar(target, id, AssetKind::Material);
        return id;
    }
    AssetId add_material_text(const std::string& relative, const std::string& text) const {
        const std::filesystem::path target = assets() / relative;
        write_text_file(target, text);
        const AssetId id = AssetId::generate();
        write_sidecar(target, id, AssetKind::Material);
        return id;
    }
    AssetId add_mesh(const std::string& relative) const {
        const std::filesystem::path target = assets() / relative;
        write_text_file(target, "not really a mesh");
        const AssetId id = AssetId::generate();
        write_sidecar(target, id);
        return id;
    }
};

// The record a draw of `slot` reads.
MaterialParams params_of(SceneAssets& manager, std::uint32_t slot) {
    REQUIRE(slot < manager.residency.material_table().records().size());
    return manager.residency.material_table().records()[slot];
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

MaterialAsset five_map_material(const AssetId& color, const AssetId& normal, const AssetId& orm) {
    MaterialAsset material;
    material.base_color_factor = {0.5F, 0.25F, 0.75F, 1.0F};
    material.roughness_factor = 0.6F;
    material.metallic_factor = 0.3F;
    material.normal_scale = 2.0F;
    material.occlusion_strength = 0.5F;
    material.texture(TextureSlot::BaseColor) = color;
    material.texture(TextureSlot::Normal) = normal;
    material.texture(TextureSlot::Roughness) = orm;
    material.texture(TextureSlot::Metallic) = orm;
    material.texture(TextureSlot::Occlusion) = orm;
    return material;
}

} // namespace

TEST_CASE("one GPU texture exists per (image, role) with the role's format and a full mip chain",
          "[assets][resident][texture]") {
    const ResidentProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    CHECK(manager.resolve_texture(image, TextureRole::Color).status == ResolveStatus::Loaded);
    CHECK(manager.resolve_texture(image, TextureRole::Data).status == ResolveStatus::Loaded);

    // The second role is a second texture, not a second view of the first.
    CHECK(device.textures_created() == 2);
    const aurore::rhi::Texture* color = manager.find_texture(image, TextureRole::Color);
    const aurore::rhi::Texture* data = manager.find_texture(image, TextureRole::Data);
    REQUIRE(color != nullptr);
    REQUIRE(data != nullptr);
    CHECK(color->bindless_index != data->bindless_index);
    const auto* color_desc = device.texture_desc(*color);
    const auto* data_desc = device.texture_desc(*data);
    REQUIRE(color_desc != nullptr);
    REQUIRE(data_desc != nullptr);
    CHECK(color_desc->format == Format::R8G8B8A8_SRGB);
    CHECK(data_desc->format == Format::R8G8B8A8_UNORM);
    CHECK(color_desc->generate_mips);
    CHECK(data_desc->generate_mips);
    CHECK(color_desc->width == 4);
    CHECK(color_desc->height == 2);

    // A resident (image, role) is not uploaded again.
    CHECK(manager.resolve_texture(image, TextureRole::Color).status ==
          ResolveStatus::AlreadyLoaded);
    CHECK(manager.resolve_texture(image, TextureRole::Data).status == ResolveStatus::AlreadyLoaded);
    CHECK(device.textures_created() == 2);
    CHECK(manager.find_texture(image, TextureRole::Color) == color);
}

TEST_CASE("a failed texture resolve caches nothing and is retried", "[assets][resident][texture]") {
    const ResidentProject project;
    const AssetId broken = project.add_texture("Textures/broken.png", "truncated.png");
    const AssetId missing = project.add_texture("Textures/missing.png");
    std::filesystem::remove(project.assets() / "Textures" / "missing.png");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    const auto undecodable = manager.resolve_texture(broken, TextureRole::Color);
    CHECK(undecodable.status == ResolveStatus::ImportFailed);
    CHECK_THAT(undecodable.detail, ContainsSubstring("broken.png"));
    CHECK(manager.resolve_texture(missing, TextureRole::Color).status ==
          ResolveStatus::SourceMissing);
    CHECK(manager.resolve_texture(AssetId::generate(), TextureRole::Color).status ==
          ResolveStatus::NotInCatalog);
    CHECK(device.textures_created() == 0);
    CHECK(manager.find_texture(broken, TextureRole::Color) == nullptr);

    // Fixing the file makes the very next resolve succeed: the failure was not remembered.
    std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "rgba_4x2.png",
                               project.assets() / "Textures" / "broken.png",
                               std::filesystem::copy_options::overwrite_existing);
    CHECK(manager.resolve_texture(broken, TextureRole::Color).status == ResolveStatus::Loaded);
    CHECK(device.textures_created() == 1);
}

TEST_CASE("texture capacity exhaustion fails with a diagnostic and leaks nothing",
          "[assets][resident][texture][cap]") {
    const ResidentProject project;
    const AssetId first = project.add_texture("Textures/a.png");
    const AssetId second = project.add_texture("Textures/b.png");
    CountingDevice device;
    device.set_texture_capacity(1);
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    REQUIRE(manager.resolve_texture(first, TextureRole::Color).ok());
    const auto refused = manager.resolve_texture(second, TextureRole::Color);

    CHECK(refused.status == ResolveStatus::ImportFailed);
    CHECK_THAT(refused.detail, ContainsSubstring("capacity"));
    CHECK(manager.find_texture(second, TextureRole::Color) == nullptr);
    CHECK(device.live_textures() == 1);
}

TEST_CASE("a material resolves its five maps into the resident caches",
          "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const MaterialAsset file = five_map_material(color, normal, orm);
    const AssetId id = project.add_material("Materials/rock.material.json", file);
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    REQUIRE(manager.find_material(id) == nullptr);
    CHECK(manager.resolve_material(id).status == ResolveStatus::Loaded);

    const aurore::residency::ResidentMaterial* resident = manager.find_material(id);
    REQUIRE(resident != nullptr);
    CHECK(resident->asset == file);
    CHECK_FALSE(resident->dirty);
    // The packed ORM image referenced by three slots is one resident linear texture.
    CHECK(device.textures_created() == 3);
    const auto index = [&](TextureSlot slot) {
        return resident->texture_indices[static_cast<std::size_t>(slot)];
    };
    CHECK(index(TextureSlot::Roughness) == index(TextureSlot::Metallic));
    CHECK(index(TextureSlot::Roughness) == index(TextureSlot::Occlusion));
    CHECK(index(TextureSlot::BaseColor) != index(TextureSlot::Normal));
    CHECK(index(TextureSlot::BaseColor) ==
          manager.find_texture(color, TextureRole::Color)->bindless_index);
    CHECK(index(TextureSlot::Normal) ==
          manager.find_texture(normal, TextureRole::Data)->bindless_index);
    CHECK(manager.find_texture(orm, TextureRole::Color) == nullptr);

    // The record holds the factors and the bindless index of every slot.
    REQUIRE(manager.residency.material_table().size() == 1);
    const MaterialParams params = params_of(manager, resident->instance.material_index());
    CHECK(params.albedo[0] == 0.5F);
    CHECK(params.albedo[1] == 0.25F);
    CHECK(params.albedo[2] == 0.75F);
    CHECK(params.roughness == 0.6F);
    CHECK(params.metallic == 0.3F);
    CHECK(params.normal_scale == 2.0F);
    CHECK(params.occlusion_strength == 0.5F);
    CHECK(params.base_color_texture == index(TextureSlot::BaseColor));
    CHECK(params.normal_texture == index(TextureSlot::Normal));
    CHECK(params.roughness_texture == index(TextureSlot::Roughness));
    CHECK(params.metallic_texture == index(TextureSlot::Metallic));
    CHECK(params.occlusion_texture == index(TextureSlot::Occlusion));
    CHECK(params.flags == 0);

    CHECK(manager.resolve_material(id).status == ResolveStatus::AlreadyLoaded);
    CHECK(manager.residency.material_table().size() == 1);
}

TEST_CASE("an unusable texture empties its slot and leaves the rest of the material intact",
          "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId a_mesh = project.add_mesh("Models/m.glb");
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    file.texture(TextureSlot::Normal) = AssetId::generate(); // not in the catalog
    file.texture(TextureSlot::Roughness) = a_mesh;           // a mesh is not a texture
    const AssetId id = project.add_material("Materials/m.material.json", file);
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    CHECK(manager.resolve_material(id).ok());

    const aurore::residency::ResidentMaterial* resident = manager.find_material(id);
    REQUIRE(resident != nullptr);
    CHECK(resident->asset == file); // the references are kept, so a save would not lose them
    CHECK(resident->texture_indices[0] != kInvalidBindlessIndex);
    CHECK(resident->texture_indices[1] == kInvalidBindlessIndex);
    CHECK(resident->texture_indices[2] == kInvalidBindlessIndex);
    CHECK(device.textures_created() == 1);
}

TEST_CASE("update_material restores the file's own unresolvable reference but refuses a new one",
          "[assets][resident][material]") {
    // An undo of an edit that replaced an unresolvable slot hands the file's reference back; the
    // slot stays empty and the edit must not be refused (a refusal would clear the whole history).
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId broken = AssetId::generate(); // not in the catalog
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    file.texture(TextureSlot::Normal) = broken;
    const AssetId id = project.add_material("Materials/m.material.json", file);
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve_material(id).ok());

    MaterialAsset cleared = file;
    cleared.texture(TextureSlot::Normal) = AssetId::null();
    REQUIRE(manager.residency.update_material(id, cleared).ok());

    CHECK(manager.residency.update_material(id, file).status == ResolveStatus::Loaded); // the undo
    const aurore::residency::ResidentMaterial* resident = manager.find_material(id);
    REQUIRE(resident != nullptr);
    CHECK(resident->asset == file);
    CHECK(resident->texture_indices[static_cast<std::size_t>(TextureSlot::Normal)] ==
          kInvalidBindlessIndex);
    CHECK(resident->texture_indices[0] != kInvalidBindlessIndex);

    // Another unresolvable id the file never referenced is still refused and changes nothing.
    MaterialAsset other = file;
    other.texture(TextureSlot::Normal) = AssetId::generate();
    CHECK(manager.residency.update_material(id, other).status == ResolveStatus::NotInCatalog);
    CHECK(manager.find_material(id)->asset == file);
}

TEST_CASE("an invalid material file is unresolvable and caches nothing",
          "[assets][resident][material][invalid]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const std::string textures = R"("textures": {"base_color": ")" + color.to_string() + R"("})";
    const AssetId out_of_range = project.add_material_text(
        "Materials/range.material.json",
        R"({"format_version": 1, "roughness_factor": 3, )" + textures + "}");
    const AssetId future = project.add_material_text("Materials/future.material.json",
                                                     R"({"format_version": 2, )" + textures + "}");
    const AssetId garbage = project.add_material_text("Materials/garbage.material.json", "{ nope");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    const auto range = manager.resolve_material(out_of_range);
    CHECK(range.status == ResolveStatus::ImportFailed);
    CHECK_THAT(range.detail, ContainsSubstring("roughness_factor"));
    const auto version = manager.resolve_material(future);
    CHECK(version.status == ResolveStatus::ImportFailed);
    CHECK_THAT(version.detail, ContainsSubstring("format_version 2"));
    CHECK(manager.resolve_material(garbage).status == ResolveStatus::ImportFailed);

    // Never half-loaded: no slot, no texture, no entry.
    CHECK(manager.residency.material_table().records().empty());
    CHECK(device.textures_created() == 0);
    CHECK(manager.find_material(out_of_range) == nullptr);
}

TEST_CASE("material capacity exhaustion fails the resolve before anything is cached",
          "[assets][resident][material][cap]") {
    const ResidentProject project;
    MaterialAsset plain;
    const AssetId first = project.add_material("Materials/a.material.json", plain);
    MaterialAsset textured;
    textured.texture(TextureSlot::BaseColor) = project.add_texture("Textures/color.png");
    const AssetId second = project.add_material("Materials/b.material.json", textured);
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    const auto held = leave_free_slots(manager.residency.material_table(), 1);

    REQUIRE(manager.resolve_material(first).ok());
    const auto refused = manager.resolve_material(second);

    CHECK(refused.status == ResolveStatus::ImportFailed);
    CHECK_THAT(refused.detail, ContainsSubstring("capacity"));
    CHECK(manager.find_material(second) == nullptr);
    CHECK(manager.residency.material_table().free_count() == 0);
    // The refusal came before any texture was resolved.
    CHECK(device.textures_created() == 0);
}

TEST_CASE("update_material reuses the table slot, marks the material dirty and is atomic",
          "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId other = project.add_texture("Textures/other.png");
    const AssetId a_mesh = project.add_mesh("Models/m.glb");
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    const AssetId id = project.add_material("Materials/m.material.json", file);
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve_material(id).ok());
    const std::uint32_t slot = manager.find_material(id)->instance.material_index();

    SECTION("an edit rewrites the same slot and marks the material dirty") {
        MaterialAsset edited = file;
        edited.roughness_factor = 0.2F;
        edited.metallic_factor = 0.9F;
        edited.texture(TextureSlot::Normal) = other;

        CHECK(manager.residency.update_material(id, edited).status == ResolveStatus::Loaded);

        const aurore::residency::ResidentMaterial* resident = manager.find_material(id);
        CHECK(resident->asset == edited);
        CHECK(resident->instance.material_index() == slot);
        CHECK(manager.residency.material_table().size() == 1);
        const MaterialParams params = params_of(manager, slot);
        CHECK(params.roughness == 0.2F);
        CHECK(params.metallic == 0.9F);
        CHECK(resident->texture_indices[static_cast<std::size_t>(TextureSlot::Normal)] ==
              manager.find_texture(other, TextureRole::Data)->bindless_index);
        CHECK(manager.material_dirty(id));
        CHECK(manager.dirty_materials() == std::vector<AssetId>{id});

        SECTION("the values of the file again leave nothing to save") {
            CHECK(manager.residency.update_material(id, file).status == ResolveStatus::Loaded);
            CHECK_FALSE(manager.material_dirty(id));
            CHECK(manager.residency.update_material(id, edited).status == ResolveStatus::Loaded);
            REQUIRE(manager.save_material(id).saved);
            CHECK_FALSE(manager.material_dirty(id));
            CHECK(manager.residency.update_material(id, file).status == ResolveStatus::Loaded);
            CHECK(manager.material_dirty(id)); // the file holds the edit now
        }
        // The previous base colour texture stays resident (no unload, KI-0010).
        CHECK(manager.find_texture(color, TextureRole::Color) != nullptr);

        SECTION("clearing a slot empties it") {
            edited.texture(TextureSlot::BaseColor) = AssetId::null();
            CHECK(manager.residency.update_material(id, edited).ok());
            CHECK(manager.find_material(id)->texture_indices[0] == kInvalidBindlessIndex);
            CHECK(params_of(manager, slot).base_color_texture == kInvalidBindlessIndex);
        }
    }

    SECTION("an unchanged material is not an edit") {
        const MaterialParams before = params_of(manager, slot);
        CHECK(manager.residency.update_material(id, file).status == ResolveStatus::AlreadyLoaded);
        CHECK_FALSE(manager.material_dirty(id));
        CHECK(aurore::test::same_bytes(params_of(manager, slot), before));
    }

    SECTION("a refused edit changes nothing") {
        const MaterialParams before = params_of(manager, slot);
        const std::size_t textures = device.textures_created();
        const auto unchanged = [&] {
            CHECK(manager.find_material(id)->asset == file);
            CHECK_FALSE(manager.material_dirty(id));
            CHECK(aurore::test::same_bytes(params_of(manager, slot), before));
            CHECK(device.textures_created() == textures);
        };

        MaterialAsset edited = file;
        edited.roughness_factor = 2.0F;
        const auto invalid = manager.residency.update_material(id, edited);
        CHECK(invalid.status == ResolveStatus::ImportFailed);
        CHECK_THAT(invalid.detail, ContainsSubstring("roughness_factor"));
        unchanged();

        edited = file;
        edited.texture(TextureSlot::Normal) = AssetId::generate();
        CHECK(manager.residency.update_material(id, edited).status == ResolveStatus::NotInCatalog);
        unchanged();

        edited.texture(TextureSlot::Normal) = a_mesh;
        CHECK(manager.residency.update_material(id, edited).status == ResolveStatus::WrongKind);
        unchanged();

        // A valid edit whose second texture cannot be created leaves the first one unapplied.
        device.set_texture_capacity(1);
        edited = file;
        edited.metallic_factor = 0.5F;
        edited.texture(TextureSlot::Normal) = other;
        const auto full = manager.residency.update_material(id, edited);
        CHECK(full.status == ResolveStatus::ImportFailed);
        CHECK_THAT(full.detail, ContainsSubstring("was not changed"));
        unchanged();

        CHECK(manager.residency.update_material(AssetId::generate(), file).status ==
              ResolveStatus::NotInCatalog);
    }
}

TEST_CASE("save_material writes the file atomically and survives a relaunch",
          "[assets][resident][material][save]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    const AssetId id = project.add_material("Materials/m.material.json", file);
    const std::filesystem::path path = project.assets() / "Materials" / "m.material.json";
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve_material(id).ok());

    SECTION("a clean material is a successful no-op") {
        const std::string before = read_text(path);
        CHECK(manager.save_material(id).saved);
        CHECK(read_text(path) == before);
        CHECK_FALSE(manager.save_material(AssetId::generate()).saved);
    }

    SECTION("a dirty material is written, its sidecar hash refreshed and identity kept") {
        MaterialAsset edited = file;
        edited.roughness_factor = 0.35F;
        edited.normal_scale = 1.5F;
        REQUIRE(manager.residency.update_material(id, edited).ok());
        const std::string old_hash =
            nlohmann::json::parse(read_text(path.string() + ".meta.json"))["content_hash"];

        const auto saved = manager.save_material(id);

        CHECK(saved.saved);
        CHECK_FALSE(manager.material_dirty(id));
        CHECK(manager.dirty_materials().empty());
        CHECK(load_material_file(path) == edited);
        CHECK(count_temporary_files(project.dir.root) == 0);
        const AssetMetadata sidecar =
            nlohmann::json::parse(read_text(path.string() + ".meta.json")).get<AssetMetadata>();
        CHECK(sidecar.id == id);
        CHECK(sidecar.kind == AssetKind::Material);
        CHECK(sidecar.content_hash == compute_content_hash(path).value());
        CHECK(sidecar.content_hash != old_hash);

        // A fresh manager (a relaunch) reads the edit back and nothing is dirty.
        CountingDevice other_device;
        aurore::assets::AssetDatabase relaunched_db;
        aurore::residency::ResidencyManager relaunched_gpu{other_device, relaunched_db,
                                                           aurore::core::jobs::engine_pool()};
        SceneAssets relaunched{relaunched_db, relaunched_gpu};
        relaunched.database.open_project(project.open());
        REQUIRE(relaunched.resolve_material(id).ok());
        CHECK(relaunched.find_material(id)->asset == edited);
        CHECK_FALSE(relaunched.material_dirty(id));
    }

    SECTION("a failed write keeps the material dirty") {
        MaterialAsset edited = file;
        edited.roughness_factor = 0.35F;
        REQUIRE(manager.residency.update_material(id, edited).ok());
        // The destination is a folder now: the rename cannot succeed.
        std::filesystem::remove(path);
        std::filesystem::create_directory(path);

        const auto failed = manager.save_material(id);

        CHECK_FALSE(failed.saved);
        CHECK_FALSE(failed.detail.empty());
        CHECK(manager.material_dirty(id));
        CHECK(count_temporary_files(project.dir.root) == 0);
    }
}

TEST_CASE("dirty materials are listed in catalog path order", "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId b = project.add_material("Materials/b.material.json", MaterialAsset{});
    const AssetId a = project.add_material("Materials/a.material.json", MaterialAsset{});
    const AssetId c = project.add_material("Materials/c.material.json", MaterialAsset{});
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    for (const AssetId& id : {c, a, b}) {
        REQUIRE(manager.resolve_material(id).ok());
        MaterialAsset edited = manager.find_material(id)->asset;
        edited.roughness_factor = 0.1F;
        REQUIRE(manager.residency.update_material(id, edited).ok());
    }

    CHECK(manager.dirty_materials() == std::vector<AssetId>{a, b, c});
}

TEST_CASE("create_material_asset writes the file, mints the sidecar and survives a project move",
          "[assets][resident][material][create]") {
    ResidentProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    const AssetId texture = project.add_texture("Textures/color.png");
    manager.database.open_project(project.open());
    MaterialAsset material;
    material.roughness_factor = 0.5F;
    material.metallic_factor = 0.0F;
    material.texture(TextureSlot::BaseColor) = texture;

    const AssetId id =
        manager.database.create_material_asset("Materials/new.material.json", material);

    const std::filesystem::path file = project.assets() / "Materials" / "new.material.json";
    CHECK(load_material_file(file) == material);
    const AssetMetadata sidecar =
        nlohmann::json::parse(read_text(file.string() + ".meta.json")).get<AssetMetadata>();
    CHECK(sidecar.id == id);
    CHECK(sidecar.kind == AssetKind::Material);
    CHECK(sidecar.importer_name == "material_json");
    CHECK(sidecar.content_hash == compute_content_hash(file).value());
    REQUIRE(manager.database.catalog().find(id) != nullptr);
    CHECK(manager.database.catalog().find(id)->kind == AssetKind::Material);
    CHECK(manager.database.catalog().entries_of_kind(AssetKind::Material).size() == 1);
    CHECK(manager.find_material(id) == nullptr); // creating is not resolving
    CHECK(manager.resolve_material(id).ok());

    SECTION("a rescan and a project move keep the identity") {
        const TempDir moved("aurore_resident_moved_");
        std::filesystem::copy(project.dir.root, moved.root / "Relocated",
                              std::filesystem::copy_options::recursive);
        CountingDevice moved_device;
        aurore::assets::AssetDatabase relocated_db;
        aurore::residency::ResidencyManager relocated_gpu{moved_device, relocated_db,
                                                          aurore::core::jobs::engine_pool()};
        SceneAssets relocated{relocated_db, relocated_gpu};
        relocated.database.open_project(
            aurore::assets::load_project(moved.root / "Relocated").value());

        CHECK(relocated.resolve_material(id).ok());
        CHECK(relocated.find_material(id)->asset == material);
        CHECK(relocated.resolve_texture(texture, TextureRole::Color).ok());
    }

    SECTION("the file holds ids and values only: no slot, index, pointer or path") {
        const nlohmann::json document = nlohmann::json::parse(read_text(file));
        std::set<std::string> keys;
        for (const auto& [key, value] : document.items()) {
            keys.insert(key);
        }
        CHECK(keys == std::set<std::string>{"base_color_factor", "format_version",
                                            "metallic_factor", "normal_scale", "occlusion_strength",
                                            "roughness_factor", "textures"});
        REQUIRE(document["textures"].size() == 1);
        CHECK(document["textures"]["base_color"] == texture.to_string());
    }

    SECTION("an unusable request throws and leaves no file behind") {
        const std::size_t catalog_size = manager.database.catalog().size();
        CHECK_THROWS_WITH(
            manager.database.create_material_asset("Materials/new.material.json", material),
            ContainsSubstring("already exists"));
        CHECK_THROWS_WITH(
            manager.database.create_material_asset("../Escape.material.json", material),
            ContainsSubstring("inside Assets"));
        CHECK_THROWS_WITH(manager.database.create_material_asset(file, material),
                          ContainsSubstring("inside Assets"));
        CHECK_THROWS_WITH(manager.database.create_material_asset("Materials/plain.json", material),
                          ContainsSubstring(".material.json"));
        CHECK_THROWS_WITH(manager.database.create_material_asset(".material.json", material),
                          ContainsSubstring(".material.json"));
        MaterialAsset invalid;
        invalid.metallic_factor = 5.0F;
        CHECK_THROWS_WITH(
            manager.database.create_material_asset("Materials/bad.material.json", invalid),
            ContainsSubstring("metallic_factor"));
        CHECK_FALSE(std::filesystem::exists(project.assets() / "Materials" / "bad.material.json"));
        CHECK_FALSE(std::filesystem::exists(project.assets() / "Materials" /
                                            "bad.material.json.meta.json"));
        CHECK(manager.database.catalog().size() == catalog_size);
    }
}

TEST_CASE("create_material_asset needs an open project", "[assets][resident][material][create]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    CHECK_THROWS_WITH(manager.database.create_material_asset("a.material.json", MaterialAsset{}),
                      ContainsSubstring("no project is open"));
}

TEST_CASE("destroying the manager frees every resident texture", "[assets][resident][lifetime]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const AssetId first =
        project.add_material("Materials/a.material.json", five_map_material(color, normal, orm));
    const AssetId second =
        project.add_material("Materials/b.material.json", five_map_material(normal, orm, color));
    CountingDevice device;
    {
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(project.open());
        REQUIRE(manager.resolve_material(first).ok());
        REQUIRE(manager.resolve_material(second).ok());
        // First material: color (sRGB), normal (linear), orm (linear). Second: normal (sRGB),
        // orm (linear, already resident), color (linear). Five distinct (image, role) textures.
        CHECK(device.live_textures() == 5);
        CHECK(manager.residency.material_table().size() == 2);
    }
    CHECK(device.live_textures() == 0);
    CHECK(device.textures_destroyed() == device.textures_created());
}

TEST_CASE("an edit that changes two textures is all-or-nothing", "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId first_new = project.add_texture("Textures/n1.png");
    const AssetId second_new = project.add_texture("Textures/n2.png");
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    const AssetId id = project.add_material("Materials/m.material.json", file);
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve_material(id).ok());
    device.set_texture_capacity(2); // room for exactly one more texture

    MaterialAsset edited = file;
    edited.texture(TextureSlot::Normal) = first_new;
    edited.texture(TextureSlot::Occlusion) = second_new;
    const auto refused = manager.residency.update_material(id, edited);

    CHECK(refused.status == ResolveStatus::ImportFailed);
    CHECK_THAT(refused.detail, ContainsSubstring("was not changed"));
    const aurore::residency::ResidentMaterial* resident = manager.find_material(id);
    CHECK(resident->asset == file);
    CHECK_FALSE(resident->dirty);
    CHECK(resident->texture_indices[static_cast<std::size_t>(TextureSlot::Normal)] ==
          kInvalidBindlessIndex);
    // The texture that did resolve stays resident (no unload, KI-0010) but is attached to nothing.
    CHECK(manager.find_texture(first_new, TextureRole::Data) != nullptr);
    CHECK(manager.find_texture(second_new, TextureRole::Data) == nullptr);
}

TEST_CASE("an undecodable or unaffordable texture only empties its own slot",
          "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId broken = project.add_texture("Textures/broken.png", "truncated.png");
    const AssetId extra = project.add_texture("Textures/extra.png");
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    file.texture(TextureSlot::Normal) = broken;
    file.texture(TextureSlot::Roughness) = extra;
    const AssetId id = project.add_material("Materials/m.material.json", file);
    CountingDevice device;
    device.set_texture_capacity(1); // the colour map takes the only slot
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    CHECK(manager.resolve_material(id).ok());

    const aurore::residency::ResidentMaterial* resident = manager.find_material(id);
    REQUIRE(resident != nullptr);
    CHECK(resident->asset == file);
    CHECK(resident->texture_indices[0] != kInvalidBindlessIndex);
    CHECK(resident->texture_indices[1] == kInvalidBindlessIndex);
    CHECK(resident->texture_indices[2] == kInvalidBindlessIndex);
    CHECK(device.live_textures() == 1);
}

TEST_CASE("create_material_asset leaves nothing behind when the file cannot be written",
          "[assets][resident][material][create]") {
    const ResidentProject project;
    const AssetId texture = project.add_texture("Textures/a.png");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    const std::size_t catalog_size = manager.database.catalog().size();

    // "a.png" is a file, so nothing can be created under it.
    CHECK_THROWS_AS(
        manager.database.create_material_asset("Textures/a.png/new.material.json", MaterialAsset{}),
        std::runtime_error);

    CHECK(manager.database.catalog().size() == catalog_size);
    CHECK(std::filesystem::is_regular_file(project.assets() / "Textures" / "a.png"));
    CHECK(std::filesystem::exists(project.assets() / "Textures" / "a.png.meta.json"));
    CHECK(count_temporary_files(project.dir.root) == 0);
    CHECK(manager.database.catalog().find(texture)->kind == AssetKind::Texture);
}

namespace {

// Copies an image fixture into the project WITHOUT a sidecar, like a file the user dropped in.
std::filesystem::path drop_image(const ResidentProject& project, const std::string& relative,
                                 const char* fixture = "rgba_4x2.png") {
    const std::filesystem::path target = project.assets() / relative;
    std::filesystem::create_directories(target.parent_path());
    std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / fixture, target,
                               std::filesystem::copy_options::overwrite_existing);
    return target;
}

} // namespace

TEST_CASE("import_project_texture mints a texture sidecar, catalogs the file and keeps its id",
          "[assets][texture][import]") {
    const ResidentProject project;
    const std::filesystem::path file = drop_image(project, "Textures/dropped.png");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.database.catalog().entries_of_kind(AssetKind::Texture).empty());

    const AssetId id = manager.database.import_project_texture(file);

    REQUIRE_FALSE(id.is_null());
    const aurore::assets::CatalogEntry* entry = manager.database.catalog().find(id);
    REQUIRE(entry != nullptr);
    CHECK(entry->kind == AssetKind::Texture);
    CHECK(entry->relative_path.generic_string() == "Textures/dropped.png");
    const AssetMetadata sidecar =
        nlohmann::json::parse(read_text(file.string() + ".meta.json")).get<AssetMetadata>();
    CHECK(sidecar.id == id);
    CHECK(sidecar.kind == AssetKind::Texture);
    CHECK(sidecar.importer_name == "texture_image");

    // The same file again (and a rescan) keeps the identity; it is usable as a colour or data map.
    CHECK(manager.database.import_project_texture(file) == id);
    CHECK(manager.database.catalog().entries_of_kind(AssetKind::Texture).size() == 1);
    CHECK(manager.resolve_texture(id, TextureRole::Color).ok());
    CHECK(manager.resolve_texture(id, TextureRole::Data).ok());
}

TEST_CASE("import_project_texture refuses what is not a usable project image and leaves nothing "
          "behind",
          "[assets][texture][import]") {
    const ResidentProject project;
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());

    SECTION("a file outside Assets/") {
        const TempDir elsewhere("aurore_elsewhere_");
        const std::filesystem::path outside = elsewhere.root / "x.png";
        std::filesystem::copy_file(
            std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "rgba_4x2.png", outside);
        CHECK_THROWS_WITH(manager.database.import_project_texture(outside),
                          ContainsSubstring("not inside the project's Assets folder"));
        CHECK_FALSE(std::filesystem::exists(outside.string() + ".meta.json"));
    }
    SECTION("a missing file and a folder") {
        CHECK_THROWS_WITH(manager.database.import_project_texture(project.assets() / "nope.png"),
                          ContainsSubstring("is not a file"));
        CHECK_THROWS_WITH(manager.database.import_project_texture(project.assets()),
                          ContainsSubstring("is not a file"));
    }
    SECTION("undecodable files get no sidecar") {
        const std::filesystem::path truncated = drop_image(project, "bad.png", "truncated.png");
        CHECK_THROWS_WITH(manager.database.import_project_texture(truncated),
                          ContainsSubstring("not a usable PNG or JPEG"));
        write_text_file(project.assets() / "notes.txt", "not an image");
        CHECK_THROWS_WITH(manager.database.import_project_texture(project.assets() / "notes.txt"),
                          ContainsSubstring("not a usable PNG or JPEG"));
        CHECK_FALSE(std::filesystem::exists(truncated.string() + ".meta.json"));
        CHECK_FALSE(std::filesystem::exists(project.assets() / "notes.txt.meta.json"));
    }
    SECTION("an image whose sidecar says it is another kind") {
        const std::filesystem::path file = drop_image(project, "mesh_like.png");
        write_sidecar(file, AssetId::generate(), AssetKind::Mesh);
        CHECK_THROWS_WITH(manager.database.import_project_texture(file),
                          ContainsSubstring("not a texture"));
        CHECK(manager.database.catalog().find_path("mesh_like.png") == nullptr);
    }
    SECTION("an id already used by another file") {
        const AssetId first = project.add_texture("Textures/a.png");
        manager.database.open_project(project.open());
        const std::filesystem::path copy = drop_image(project, "Textures/b.png");
        write_sidecar(copy, first, AssetKind::Texture); // a copied sidecar: the same id
        CHECK_THROWS_WITH(manager.database.import_project_texture(copy),
                          ContainsSubstring("already used by Textures/a.png"));
        CHECK(manager.database.catalog().find(first)->relative_path.generic_string() ==
              "Textures/a.png");
    }
}

TEST_CASE("update_material reports each changed material once and nothing for a refused edit",
          "[assets][resident][material]") {
    const ResidentProject project;
    const AssetId first = project.add_material("Materials/a.material.json", MaterialAsset{});
    const AssetId second = project.add_material("Materials/b.material.json", MaterialAsset{});
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(project.open());
    REQUIRE(manager.resolve_material(first).ok());
    REQUIRE(manager.resolve_material(second).ok());
    CHECK(manager.residency.take_updated_materials().empty());

    MaterialAsset edited = manager.find_material(first)->asset;
    edited.roughness_factor = 0.25F;
    REQUIRE(manager.residency.update_material(first, edited).status == ResolveStatus::Loaded);
    edited.roughness_factor = 0.75F;
    REQUIRE(manager.residency.update_material(first, edited).status == ResolveStatus::Loaded);
    // The same values again, an invalid value and a material that is not resident change nothing.
    CHECK(manager.residency.update_material(first, edited).status == ResolveStatus::AlreadyLoaded);
    MaterialAsset invalid = edited;
    invalid.roughness_factor = -1.0F;
    CHECK_FALSE(manager.residency.update_material(first, invalid).ok());
    CHECK_FALSE(manager.residency.update_material(AssetId::generate(), edited).ok());

    CHECK(manager.residency.take_updated_materials() == std::vector<AssetId>{first});
    CHECK(manager.residency.take_updated_materials().empty());

    edited.roughness_factor = 0.5F;
    REQUIRE(manager.residency.update_material(second, edited).ok());
    REQUIRE(manager.residency.update_material(first, edited).ok());
    CHECK(manager.residency.take_updated_materials() == std::vector<AssetId>{second, first});
}

TEST_CASE("a colour slot samples sRGB and a data slot samples linear", "[assets][texture][role]") {
    CHECK(aurore::residency::format_of(aurore::assets::TextureRole::Color) ==
          aurore::rhi::Format::R8G8B8A8_SRGB);
    CHECK(aurore::residency::format_of(aurore::assets::TextureRole::Data) ==
          aurore::rhi::Format::R8G8B8A8_UNORM);
}
