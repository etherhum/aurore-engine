#include <aurore/assets/asset_manager.hpp>
#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/materials/material_params.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <spdlog/sinks/ostream_sink.h>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetId;
using aurore::assets::AssetKind;
using aurore::assets::AssetManager;
using aurore::assets::MaterialAsset;
using aurore::assets::PreviewScope;
using aurore::assets::PreviewStatus;
using aurore::assets::TextureRole;
using aurore::assets::TextureSlot;
using aurore::materials::MaterialParams;
using aurore::rhi::kInvalidBindlessIndex;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

// The committed sphere.glb's identity (see test_asset_catalog.cpp).
const AssetId kSphereId = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");

// A temporary project of texture copies (each its own asset), materials written through the
// engine's writer, and a copy of the committed sphere.glb with its sidecar.
struct PreviewProject {
    TempDir dir{"aurore_preview_"};

    PreviewProject() {
        write_project(dir.root, "Preview");
    }
    [[nodiscard]] std::filesystem::path assets() const {
        return dir.root / "Assets";
    }
    [[nodiscard]] aurore::assets::Project open() const {
        return aurore::assets::load_project(dir.root);
    }
    AssetId add_texture(const std::string& relative) const {
        const std::filesystem::path target = assets() / relative;
        std::filesystem::create_directories(target.parent_path());
        std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) /
                                       "rgba_4x2.png",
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
    // The committed sphere.glb under its committed id.
    AssetId add_sphere() const {
        const std::filesystem::path sandbox =
            std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets";
        const std::filesystem::path target = assets() / "models" / "sphere.glb";
        std::filesystem::create_directories(target.parent_path());
        std::filesystem::copy_file(sandbox / "sphere.glb", target);
        std::filesystem::copy_file(sandbox / "sphere.glb.meta.json",
                                   target.string() + ".meta.json");
        return kSphereId;
    }
    AssetId add_broken_mesh(const std::string& relative) const {
        const std::filesystem::path target = assets() / relative;
        write_text_file(target, "not a glb");
        const AssetId id = AssetId::generate();
        write_sidecar(target, id);
        return id;
    }
};

// Captures what the "Assets" logger writes while it lives.
class AssetsLogCapture {
public:
    AssetsLogCapture()
        : logger_(aurore::core::Log::category("Assets")),
          sink_(std::make_shared<spdlog::sinks::ostream_sink_mt>(stream_, true)) {
        logger_->sinks().push_back(sink_);
    }
    ~AssetsLogCapture() {
        std::erase(logger_->sinks(), sink_);
    }
    AssetsLogCapture(const AssetsLogCapture&) = delete;
    AssetsLogCapture& operator=(const AssetsLogCapture&) = delete;
    AssetsLogCapture(AssetsLogCapture&&) = delete;
    AssetsLogCapture& operator=(AssetsLogCapture&&) = delete;

    [[nodiscard]] std::size_t count(const std::string& needle) const {
        const std::string text = stream_.str();
        std::size_t found = 0;
        for (std::size_t at = text.find(needle); at != std::string::npos;
             at = text.find(needle, at + needle.size())) {
            ++found;
        }
        return found;
    }

private:
    std::ostringstream stream_;
    std::shared_ptr<spdlog::logger> logger_;
    std::shared_ptr<spdlog::sinks::ostream_sink_mt> sink_;
};

MaterialAsset five_map_material(const AssetId& color, const AssetId& normal, const AssetId& orm) {
    MaterialAsset material;
    material.base_color_factor = {0.5F, 0.25F, 0.75F, 1.0F};
    material.texture(TextureSlot::BaseColor) = color;
    material.texture(TextureSlot::Normal) = normal;
    material.texture(TextureSlot::Roughness) = orm;
    material.texture(TextureSlot::Metallic) = orm;
    material.texture(TextureSlot::Occlusion) = orm;
    return material;
}

MaterialParams params_of(const CountingDevice& device, std::uint32_t slot) {
    const std::vector<std::uint8_t>& bytes = device.material_bytes(slot);
    REQUIRE(bytes.size() == sizeof(MaterialParams));
    MaterialParams params;
    std::memcpy(&params, bytes.data(), sizeof(params));
    return params;
}

} // namespace

TEST_CASE("a transient material preview never enters the resident caches and releases everything",
          "[assets][preview][material]") {
    const PreviewProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const AssetId material =
        project.add_material("Materials/rock.material.json", five_map_material(color, normal, orm));
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());

    {
        PreviewScope scope = manager.begin_preview();
        const aurore::assets::PreviewMaterial preview = scope.material(material);

        REQUIRE(preview.status == PreviewStatus::Ready);
        // Three distinct images (the packed ORM one is shared by three slots) and one slot, all
        // of them transient.
        CHECK(device.live_textures() == 3);
        CHECK(device.live_materials() == 1);
        CHECK(manager.find_material(material) == nullptr);
        CHECK(manager.find_texture(color, TextureRole::Color) == nullptr);
        CHECK(manager.find_texture(normal, TextureRole::Data) == nullptr);
        CHECK(manager.find_texture(orm, TextureRole::Data) == nullptr);

        const MaterialParams params = params_of(device, preview.material_index);
        CHECK(params.albedo[0] == 0.5F);
        CHECK(params.base_color_texture != kInvalidBindlessIndex);
        CHECK(params.normal_texture != kInvalidBindlessIndex);
        CHECK(params.base_color_texture != params.normal_texture);
        CHECK(params.roughness_texture == params.metallic_texture);
        CHECK(params.roughness_texture == params.occlusion_texture);

        // Asking again inside the scope is the same slot, not another load.
        CHECK(scope.material(material).material_index == preview.material_index);
        CHECK(device.materials_created() == 1);
    }

    CHECK(device.live_textures() == 0);
    CHECK(device.live_materials() == 0);
    CHECK(device.textures_created() == device.textures_destroyed());
    CHECK(device.materials_created() == device.materials_destroyed());
    CHECK(device.invalid_destroys() == 0);
    CHECK(manager.find_material(material) == nullptr);
}

TEST_CASE("a preview reuses a resident asset and loads nothing for it",
          "[assets][preview][resident]") {
    const PreviewProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const AssetId resident_material =
        project.add_material("Materials/a.material.json", five_map_material(color, normal, orm));
    const AssetId other_material =
        project.add_material("Materials/b.material.json", five_map_material(color, normal, orm));
    const AssetId sphere = project.add_sphere();
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    REQUIRE(manager.resolve_material(resident_material).ok());
    REQUIRE(manager.resolve(sphere).ok());
    const std::size_t textures = device.textures_created();
    const std::size_t buffers = device.buffers_created();
    const std::size_t materials = device.materials_created();

    PreviewScope scope = manager.begin_preview();
    // The budget is spent by nothing: reuse is not a load.
    for (int i = 0; i < 3; ++i) {
        const auto material = scope.material(resident_material);
        REQUIRE(material.status == PreviewStatus::Ready);
        CHECK(material.material_index ==
              manager.find_material(resident_material)->instance.material_index());
    }
    const auto mesh = scope.mesh(sphere);
    REQUIRE(mesh.status == PreviewStatus::Ready);
    CHECK(mesh.mesh == manager.find(sphere));
    CHECK(mesh.nodes == manager.find_nodes(sphere));
    const auto texture = scope.texture(color);
    REQUIRE(texture.status == PreviewStatus::Ready);
    CHECK(texture.texture.bindless_index ==
          manager.find_texture(color, TextureRole::Color)->bindless_index);
    CHECK(device.textures_created() == textures);
    CHECK(device.buffers_created() == buffers);
    CHECK(device.materials_created() == materials);

    // A different material still loads transiently, but shares the resident textures: the colour
    // map, the normal map and the packed map are all resident, so no texture is created.
    const auto other = scope.material(other_material);
    REQUIRE(other.status == PreviewStatus::Ready);
    CHECK(other.material_index !=
          manager.find_material(resident_material)->instance.material_index());
    CHECK(device.textures_created() == textures);
    CHECK(device.materials_created() == materials + 1);
    CHECK(manager.find_material(other_material) == nullptr);
}

TEST_CASE("a resident texture of the other colour-space role is not reused for a preview",
          "[assets][preview][texture]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    REQUIRE(manager.resolve_texture(image, TextureRole::Data).ok());

    {
        PreviewScope scope = manager.begin_preview();
        const auto preview = scope.texture(image);

        REQUIRE(preview.status == PreviewStatus::Ready);
        CHECK(preview.texture.bindless_index !=
              manager.find_texture(image, TextureRole::Data)->bindless_index);
        CHECK(manager.find_texture(image, TextureRole::Color) == nullptr);
        CHECK(device.live_textures() == 2);
    }
    CHECK(device.live_textures() == 1);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("at most one transient asset load starts per frame", "[assets][preview][budget]") {
    const PreviewProject project;
    const AssetId first = project.add_texture("Textures/a.png");
    const AssetId second = project.add_texture("Textures/b.png");
    const AssetId third = project.add_texture("Textures/c.png");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    PreviewScope scope = manager.begin_preview();
    manager.begin_preview_frame();

    CHECK(scope.texture(first).status == PreviewStatus::Ready);
    const auto refused = scope.texture(second);
    CHECK(refused.status == PreviewStatus::Deferred);
    CHECK_FALSE(refused.texture.valid());
    CHECK(device.textures_created() == 1); // a deferred request attempts nothing
    // What the scope already holds is not a new load.
    CHECK(scope.texture(first).status == PreviewStatus::Ready);

    manager.begin_preview_frame();
    CHECK(scope.texture(second).status == PreviewStatus::Ready);
    CHECK(scope.texture(third).status == PreviewStatus::Deferred);
    CHECK(device.textures_created() == 2);
}

TEST_CASE("a material with several new textures is still one load", "[assets][preview][budget]") {
    const PreviewProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const AssetId material =
        project.add_material("Materials/rock.material.json", five_map_material(color, normal, orm));
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    PreviewScope scope = manager.begin_preview();
    manager.begin_preview_frame();

    CHECK(scope.material(material).status == PreviewStatus::Ready);
    CHECK(device.textures_created() == 3);
    // The base-colour map the material loaded is the scope's own (asset, role) texture.
    CHECK(scope.texture(color).status == PreviewStatus::Ready);
    CHECK(device.textures_created() == 3);
}

TEST_CASE("a failed or unaffordable preview changes nothing and is reported once per asset",
          "[assets][preview][failure]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    const AssetId other_image = project.add_texture("Textures/b.png");
    const AssetId material = project.add_material("Materials/m.material.json", MaterialAsset{});
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    const AssetsLogCapture log;

    SECTION("the texture capacity is exhausted") {
        device.set_texture_capacity(0);
        PreviewScope scope = manager.begin_preview();
        for (int attempt = 0; attempt < 3; ++attempt) {
            manager.begin_preview_frame();
            const auto preview = scope.texture(image);
            CHECK(preview.status == PreviewStatus::Failed);
            CHECK_THAT(preview.detail, ContainsSubstring("capacity"));
        }
        manager.begin_preview_frame();
        CHECK(scope.texture(other_image).status == PreviewStatus::Failed);

        CHECK(device.live_textures() == 0);
        CHECK(manager.find_texture(image, TextureRole::Color) == nullptr);
        CHECK(log.count("Cannot preview asset " + image.to_string()) == 1);
        CHECK(log.count("Cannot preview asset " + other_image.to_string()) == 1);
    }

    SECTION("the material capacity is exhausted") {
        const AssetId with_texture = project.add_material(
            "Materials/t.material.json", five_map_material(image, other_image, image));
        device.set_material_capacity(0);
        manager.open_project(project.open()); // rescan: the new file is cataloged
        PreviewScope scope = manager.begin_preview();
        for (int attempt = 0; attempt < 2; ++attempt) {
            manager.begin_preview_frame();
            const auto preview = scope.material(with_texture);
            CHECK(preview.status == PreviewStatus::Failed);
            CHECK(preview.material_index == kInvalidBindlessIndex);
            CHECK_THAT(preview.detail, ContainsSubstring("capacity"));
        }
        // The slot is taken before any texture, so a full table creates no texture.
        CHECK(device.textures_created() == 0);
        CHECK(manager.find_material(with_texture) == nullptr);
        CHECK(log.count("Cannot preview asset " + with_texture.to_string()) == 1);
    }

    SECTION("a material file that is not valid") {
        const AssetId broken = project.add_material_text("Materials/broken.material.json", "{");
        manager.open_project(project.open());
        PreviewScope scope = manager.begin_preview();
        manager.begin_preview_frame();
        const auto preview = scope.material(broken);

        CHECK(preview.status == PreviewStatus::Failed);
        CHECK_THAT(preview.detail, ContainsSubstring(broken.to_string()));
        CHECK(device.live_materials() == 0);
        CHECK(log.count("Cannot preview asset " + broken.to_string()) == 1);
    }

    SECTION("the wrong kind and an unknown id") {
        PreviewScope scope = manager.begin_preview();
        manager.begin_preview_frame();
        const auto wrong = scope.texture(material);
        CHECK(wrong.status == PreviewStatus::Failed);
        CHECK_THAT(wrong.detail, ContainsSubstring("not a texture"));
        manager.begin_preview_frame();
        CHECK(scope.mesh(AssetId::generate()).status == PreviewStatus::Failed);
        manager.begin_preview_frame();
        CHECK(scope.material(image).status == PreviewStatus::Failed);
        CHECK(device.live_textures() == 0);
        CHECK(device.live_materials() == 0);
        CHECK(device.live_buffers() == 0);
    }

    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a failure is reported again after the asset previews successfully",
          "[assets][preview][failure]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    const AssetsLogCapture log;

    device.set_texture_capacity(0);
    {
        PreviewScope scope = manager.begin_preview();
        CHECK(scope.texture(image).status == PreviewStatus::Failed);
    }
    device.set_texture_capacity(AssetManager::kPreviewTextureReserve + 1);
    {
        manager.begin_preview_frame();
        PreviewScope scope = manager.begin_preview();
        CHECK(scope.texture(image).status == PreviewStatus::Ready);
    }
    // The scene now keeps the only texture slot (a resident Data-role texture), so the same
    // asset fails again and is reported again.
    {
        manager.begin_preview_frame();
        PreviewScope scope = manager.begin_preview();
        REQUIRE(manager.resolve_texture(image, TextureRole::Data).ok());
        CHECK(scope.texture(image).status == PreviewStatus::Failed);
    }
    CHECK(log.count("Cannot preview asset " + image.to_string()) == 2);
}

TEST_CASE("an unusable texture empties its own slot of a transient material",
          "[assets][preview][material]") {
    const PreviewProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId gone = project.add_texture("Textures/gone.png");
    MaterialAsset file;
    file.texture(TextureSlot::BaseColor) = color;
    file.texture(TextureSlot::Normal) = gone;
    const AssetId material = project.add_material("Materials/m.material.json", file);
    std::filesystem::remove(project.assets() / "Textures" / "gone.png");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    const AssetsLogCapture log;

    {
        PreviewScope scope = manager.begin_preview();
        const auto preview = scope.material(material);

        REQUIRE(preview.status == PreviewStatus::Ready);
        const MaterialParams params = params_of(device, preview.material_index);
        CHECK(params.base_color_texture != kInvalidBindlessIndex);
        CHECK(params.normal_texture == kInvalidBindlessIndex);
        CHECK(log.count("the normal texture " + gone.to_string()) == 1);
    }
    CHECK(device.live_textures() == 0);
    CHECK(device.live_materials() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a transient mesh preview holds the model until the scope ends",
          "[assets][preview][mesh]") {
    const PreviewProject project;
    const AssetId sphere = project.add_sphere();
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());

    {
        PreviewScope scope = manager.begin_preview();
        const auto preview = scope.mesh(sphere);

        REQUIRE(preview.status == PreviewStatus::Ready);
        REQUIRE(preview.mesh != nullptr);
        REQUIRE(preview.nodes != nullptr);
        CHECK(preview.mesh->vertex_buffer.valid());
        CHECK(preview.mesh->index_buffer.valid());
        CHECK(preview.mesh->attribute_buffer.valid());
        CHECK_FALSE(preview.nodes->empty());
        CHECK(manager.find(sphere) == nullptr);
        CHECK(manager.find_nodes(sphere) == nullptr);
        CHECK(device.live_buffers() == 3);
        // The same scope answers again from what it holds, even with the budget spent.
        CHECK(scope.mesh(sphere).mesh == preview.mesh);
        CHECK(device.buffers_created() == 3);
    }

    CHECK(device.live_buffers() == 0);
    CHECK(device.invalid_destroys() == 0);
    // Nothing is cached across scopes: the next preview loads again.
    manager.begin_preview_frame();
    {
        PreviewScope scope = manager.begin_preview();
        CHECK(scope.mesh(sphere).status == PreviewStatus::Ready);
        CHECK(device.buffers_created() == 6);
    }
    CHECK(device.live_buffers() == 0);
}

TEST_CASE("a mesh whose import throws leaves no buffer and no cache entry",
          "[assets][preview][mesh][failure]") {
    const PreviewProject project;
    const AssetId sphere = project.add_sphere();
    const AssetId broken = project.add_broken_mesh("models/broken.glb");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    const AssetsLogCapture log;

    {
        PreviewScope scope = manager.begin_preview();
        const auto refused = scope.mesh(broken);
        CHECK(refused.status == PreviewStatus::Failed);
        CHECK(refused.mesh == nullptr);
        CHECK_THAT(refused.detail, ContainsSubstring("broken.glb"));
        CHECK(log.count("Cannot preview asset " + broken.to_string()) == 1);
        CHECK(device.buffers_created() == 0);

        // The upload of a valid model fails midway: the importer destroys what it created.
        device.fail_upload_at(2);
        manager.begin_preview_frame();
        const auto failed = scope.mesh(sphere);
        CHECK(failed.status == PreviewStatus::Failed);
        CHECK(failed.mesh == nullptr);
        CHECK(manager.find(sphere) == nullptr);
        CHECK(device.live_buffers() == 0);
    }
    CHECK(device.live_buffers() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a moved scope releases once and the moved-from scope releases nothing",
          "[assets][preview][lifetime]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());

    {
        PreviewScope first = manager.begin_preview();
        REQUIRE(first.texture(image).status == PreviewStatus::Ready);
        {
            PreviewScope second = std::move(first);
            CHECK(second.texture(image).status == PreviewStatus::Ready);
            CHECK(device.live_textures() == 1);
        }
        CHECK(device.live_textures() == 0);
    } // `first` (moved from) ends here
    CHECK(device.textures_destroyed() == 1);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("previews leave a later resident resolve of the same asset unaffected",
          "[assets][preview][resident]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());

    {
        PreviewScope scope = manager.begin_preview();
        REQUIRE(scope.texture(image).status == PreviewStatus::Ready);
        // While the preview is alive a scene use makes the asset resident for real.
        CHECK(manager.resolve_texture(image, TextureRole::Color).status ==
              aurore::assets::ResolveStatus::Loaded);
        CHECK(device.live_textures() == 2);
    }
    // Only the transient copy was released.
    CHECK(device.live_textures() == 1);
    REQUIRE(manager.find_texture(image, TextureRole::Color) != nullptr);
    CHECK(manager.find_texture(image, TextureRole::Color)->valid());
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("material and mesh loads are budgeted like texture loads", "[assets][preview][budget]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    const AssetId material = project.add_material("Materials/m.material.json", MaterialAsset{});
    const AssetId sphere = project.add_sphere();
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    PreviewScope scope = manager.begin_preview();
    manager.begin_preview_frame();

    REQUIRE(scope.texture(image).status == PreviewStatus::Ready);
    const auto refused_material = scope.material(material);
    CHECK(refused_material.status == PreviewStatus::Deferred);
    CHECK(refused_material.material_index == kInvalidBindlessIndex);
    const auto refused_mesh = scope.mesh(sphere);
    CHECK(refused_mesh.status == PreviewStatus::Deferred);
    CHECK(refused_mesh.mesh == nullptr);
    CHECK(device.materials_created() == 0);
    CHECK(device.buffers_created() == 0);

    manager.begin_preview_frame();
    CHECK(scope.material(material).status == PreviewStatus::Ready);
    CHECK(scope.mesh(sphere).status == PreviewStatus::Deferred);
}

TEST_CASE("a failed load still spends the frame's budget", "[assets][preview][budget]") {
    const PreviewProject project;
    const AssetId first = project.add_texture("Textures/a.png");
    const AssetId second = project.add_texture("Textures/b.png");
    // A file that does not decode fails after the load started, so it spends the budget.
    write_text_file(project.assets() / "Textures/a.png", "not an image");
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    PreviewScope scope = manager.begin_preview();
    manager.begin_preview_frame();

    CHECK(scope.texture(first).status == PreviewStatus::Failed);
    CHECK(scope.texture(second).status == PreviewStatus::Deferred);
    manager.begin_preview_frame();
    CHECK(scope.texture(second).status == PreviewStatus::Ready);
}

TEST_CASE("a material preview that would not leave the texture reserve fails as a whole",
          "[assets][preview][material][cap]") {
    const PreviewProject project;
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const AssetId material =
        project.add_material("Materials/rock.material.json", five_map_material(color, normal, orm));
    CountingDevice device;
    device.set_texture_capacity(2);
    AssetManager manager(device);
    manager.open_project(project.open());
    const AssetsLogCapture log;

    {
        PreviewScope scope = manager.begin_preview();
        const auto preview = scope.material(material);

        CHECK(preview.status == PreviewStatus::Failed);
        CHECK(preview.material_index == kInvalidBindlessIndex);
        CHECK_THAT(preview.detail, ContainsSubstring("kept for the scene"));
        CHECK(device.materials_created() == 0);
        CHECK(device.textures_created() == 0);
        CHECK(log.count("Cannot preview asset " + material.to_string()) == 1);
    }
    CHECK(device.live_textures() == 0);
    CHECK(device.live_materials() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("the device reports the slots still free", "[assets][preview][reserve]") {
    CountingDevice device;
    device.set_texture_capacity(3);
    device.set_material_capacity(2);
    CHECK(device.free_texture_slots() == 3);
    CHECK(device.free_material_slots() == 2);

    const aurore::rhi::TextureDesc desc{.width = 1, .height = 1};
    const std::byte pixel[4] = {};
    const aurore::rhi::Texture first = device.create_texture(desc, pixel);
    const aurore::rhi::Texture second = device.create_texture(desc, pixel);
    const MaterialParams params{};
    const std::uint32_t material = device.create_material(&params, sizeof(params));
    CHECK(device.free_texture_slots() == 1);
    CHECK(device.free_material_slots() == 1);

    device.destroy_texture(first);
    device.destroy_material(material);
    CHECK(device.free_texture_slots() == 2);
    CHECK(device.free_material_slots() == 2);
    device.destroy_texture(second);
    CHECK(device.free_texture_slots() == 3);
}

TEST_CASE("a transient load never takes the slots reserved for the scene",
          "[assets][preview][reserve]") {
    const PreviewProject project;
    const AssetId image = project.add_texture("Textures/a.png");
    const AssetId other_image = project.add_texture("Textures/b.png");
    const AssetId color = project.add_texture("Textures/color.png");
    const AssetId normal = project.add_texture("Textures/normal.png");
    const AssetId orm = project.add_texture("Textures/orm.png");
    const AssetId material =
        project.add_material("Materials/rock.material.json", five_map_material(color, normal, orm));
    const AssetId other_material =
        project.add_material("Materials/flat.material.json", MaterialAsset{});
    const AssetId sphere = project.add_sphere();
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(project.open());
    const AssetsLogCapture log;
    constexpr std::uint32_t kTextureReserve = AssetManager::kPreviewTextureReserve;
    constexpr std::uint32_t kMaterialReserve = AssetManager::kPreviewMaterialReserve;

    SECTION("a texture preview stops at the reserve and the scene may still use it") {
        device.set_texture_capacity(kTextureReserve + 1);
        PreviewScope scope = manager.begin_preview();
        manager.begin_preview_frame();
        CHECK(scope.texture(image).status == PreviewStatus::Ready);
        CHECK(device.free_texture_slots() == kTextureReserve);

        manager.begin_preview_frame();
        const auto refused = scope.texture(other_image);
        CHECK(refused.status == PreviewStatus::Failed);
        CHECK_THAT(refused.detail, ContainsSubstring("kept for the scene"));
        CHECK(device.textures_created() == 1);
        CHECK(log.count("Cannot preview asset " + other_image.to_string()) == 1);

        // The resident path (the scene) is not held back by the reserve.
        CHECK(manager.resolve_texture(other_image, TextureRole::Color).ok());
        CHECK(device.free_texture_slots() == kTextureReserve - 1);
    }

    SECTION("a material preview needs the material reserve and the scene may use the last slot") {
        device.set_material_capacity(kMaterialReserve);
        {
            PreviewScope scope = manager.begin_preview();
            manager.begin_preview_frame();
            const auto refused = scope.material(other_material);
            CHECK(refused.status == PreviewStatus::Failed);
            CHECK(refused.material_index == kInvalidBindlessIndex);
            CHECK_THAT(refused.detail, ContainsSubstring("kept for the scene"));
            CHECK(device.materials_created() == 0);
        }
        CHECK(manager.resolve_material(other_material).ok()); // the scene takes a reserved slot
        CHECK(device.free_material_slots() == kMaterialReserve - 1);

        device.set_material_capacity(kMaterialReserve + 2); // one transient, one more resident
        PreviewScope scope = manager.begin_preview();
        manager.begin_preview_frame();
        CHECK(scope.material(material).status == PreviewStatus::Ready);
    }

    SECTION("a material preview needs room for the textures it may bring") {
        device.set_texture_capacity(kTextureReserve + aurore::assets::kTextureSlotCount - 1);
        {
            PreviewScope scope = manager.begin_preview();
            manager.begin_preview_frame();
            CHECK(scope.material(material).status == PreviewStatus::Failed);
            CHECK(device.materials_created() == 0);
            CHECK(device.textures_created() == 0);
        }
        device.set_texture_capacity(kTextureReserve + aurore::assets::kTextureSlotCount);
        PreviewScope scope = manager.begin_preview();
        manager.begin_preview_frame();
        CHECK(scope.material(material).status == PreviewStatus::Ready);
        CHECK(device.free_texture_slots() >= kTextureReserve); // the reserve is kept
    }

    SECTION("a refused preview does not spend the frame's budget and a resident asset needs none") {
        device.set_texture_capacity(kTextureReserve);
        PreviewScope scope = manager.begin_preview();
        manager.begin_preview_frame();
        CHECK(scope.texture(image).status == PreviewStatus::Failed);
        CHECK(scope.mesh(sphere).status == PreviewStatus::Ready); // same frame, budget intact
        CHECK(manager.resolve_texture(other_image, TextureRole::Color).ok());
        manager.begin_preview_frame();
        CHECK(scope.texture(other_image).status == PreviewStatus::Ready); // resident: no slot
    }

    CHECK(device.invalid_destroys() == 0);
}
