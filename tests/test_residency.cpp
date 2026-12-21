#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/core/jobs/job_system.hpp>
#include <aurore/residency/residency_manager.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stb_image_write.h>
#include <string>
#include <thread>
#include <vector>

#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"
#include "log_capture.hpp"
#include "material_slots.hpp"
#include "project_test_support.hpp"

// The residency manager over a counting device (ADR-0045 Decision 4, 0046:T005).

using aurore::assets::AssetDatabase;
using aurore::assets::AssetKind;
using aurore::assets::kTextureSlotCount;
using aurore::assets::MaterialAsset;
using aurore::assets::ResolveStatus;
using aurore::assets::TextureRole;
using aurore::assets::TextureSlot;
using aurore::core::AssetId;
using aurore::core::jobs::Pool;
using aurore::editor::SceneAssets;
using aurore::residency::Budget;
using aurore::residency::kMinUploadBytes;
using aurore::residency::kPreviewMaterialReserve;
using aurore::residency::kPreviewTextureReserve;
using aurore::residency::MaterialHandle;
using aurore::residency::MeshHandle;
using aurore::residency::Priority;
using aurore::residency::ResidencyManager;
using aurore::residency::State;
using aurore::residency::TextureHandle;
using aurore::rhi::kInvalidBindlessIndex;
using aurore::test::CountingDevice;
using aurore::test::leave_free_slots;
using aurore::test::LogCapture;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

// The committed sphere.glb's identity (see test_asset_catalog.cpp).
const AssetId kSphereId = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");

// A square texture of `edge` texels with its mips, in device memory.
std::uint64_t texture_memory(std::uint32_t edge) {
    std::uint64_t bytes = 0;
    for (; edge > 0; edge /= 2) {
        bytes += std::uint64_t{edge} * edge * 4;
    }
    return bytes;
}

void append_png(void* context, void* data, int size) {
    static_cast<std::string*>(context)->append(static_cast<const char*>(data),
                                               static_cast<std::size_t>(size));
}

struct Bench {
    TempDir dir{"aurore_residency_"};
    CountingDevice device;
    Pool pool{{.workers = 2}};
    AssetDatabase database;
    std::unique_ptr<ResidencyManager> manager;
    std::uint64_t peak = 0; // the most one update uploaded

    Bench() {
        write_project(dir.root, "Residency");
        manager = std::make_unique<ResidencyManager>(device, database, pool);
    }

    // A project is scanned once its files are written.
    ResidencyManager& open(const Budget& budget = {}) {
        database.open_project(aurore::assets::load_project(dir.root).value());
        manager->set_budget(budget);
        return *manager;
    }
    [[nodiscard]] std::filesystem::path path(const std::string& relative) const {
        const std::filesystem::path target = dir.root / "Assets" / relative;
        std::filesystem::create_directories(target.parent_path());
        return target;
    }
    // Every texel of the texture is `grey`.
    AssetId add_texture(const std::string& relative, int edge = 4, unsigned char grey = 128) {
        const std::vector<unsigned char> texels(static_cast<std::size_t>(edge) * edge * 4, grey);
        std::string png;
        REQUIRE(stbi_write_png_to_func(append_png, &png, edge, edge, 4, texels.data(), edge * 4) !=
                0);
        return add_file(relative, png, AssetKind::Texture);
    }
    AssetId add_material(const std::string& relative, const MaterialAsset& material) {
        aurore::assets::write_material_file(path(relative), material);
        const AssetId id = AssetId::generate();
        write_sidecar(path(relative), id, AssetKind::Material);
        return id;
    }
    AssetId add_file(const std::string& relative, const std::string& content, AssetKind kind) {
        write_text_file(path(relative), content);
        const AssetId id = AssetId::generate();
        write_sidecar(path(relative), id, kind);
        return id;
    }
    AssetId add_sphere() {
        const std::filesystem::path sandbox =
            std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets";
        std::filesystem::copy_file(sandbox / "sphere.glb", path("sphere.glb"));
        std::filesystem::copy_file(sandbox / "sphere.glb.meta.json", path("sphere.glb.meta.json"));
        return kSphereId;
    }

    void update() {
        static_cast<void>(device.take_uploaded_bytes());
        manager->update();
        const std::uint64_t uploaded = device.take_uploaded_bytes();
        CHECK(uploaded <= manager->budget().upload_bytes_per_frame);
        CHECK(uploaded == manager->stats().uploaded_bytes);
        peak = std::max(peak, uploaded);
    }
    // Frames until nothing is loading; returns how many.
    int settle() {
        int frames = 0;
        do {
            update();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            REQUIRE(++frames < 20000);
        } while (manager->stats().loading != 0);
        update(); // the materials see their last textures
        return frames;
    }
};

MaterialAsset textured(const AssetId& color) {
    MaterialAsset material;
    material.texture(TextureSlot::BaseColor) = color;
    return material;
}

} // namespace

TEST_CASE("a scene of 300 materials loads within its budgets", "[residency][scene]") {
    constexpr std::uint32_t kMaterials = 300;
    constexpr std::uint32_t kEdge = 64;
    Bench bench;
    std::vector<AssetId> ids;
    for (std::uint32_t i = 0; i < kMaterials; ++i) {
        const std::string name = std::to_string(i);
        ids.push_back(
            bench.add_material("Materials/" + name + ".material.json",
                               textured(bench.add_texture("Textures/" + name + ".png", kEdge,
                                                          static_cast<unsigned char>(i % 256)))));
    }
    const Budget budget{.memory_bytes = kMaterials * texture_memory(kEdge),
                        .texture_slots = kMaterials,
                        .upload_bytes_per_frame = std::uint64_t{64} << 10U};
    ResidencyManager& manager = bench.open(budget);

    std::vector<MaterialHandle> scene;
    for (const AssetId id : ids) {
        scene.push_back(manager.request_material(id));
        CHECK(scene.back().state() == State::Requested);
        CHECK(scene.back().get() == nullptr);
    }
    CHECK(bench.device.take_uploaded_bytes() == 0); // a request never uploads
    const int frames = bench.settle();

    for (std::uint32_t i = 0; i < kMaterials; ++i) {
        REQUIRE(scene[i].get() != nullptr);
        CHECK(scene[i].get()->complete);
        const std::uint32_t index = scene[i].get()->material->texture_indices[0];
        CHECK(index != kInvalidBindlessIndex);
        CHECK(manager.material_table()
                  .records()[scene[i].get()->material->instance.material_index()]
                  .base_color_texture == index);
    }
    CHECK(bench.device.live_textures() == kMaterials);
    CHECK(manager.stats().resident_bytes == budget.memory_bytes);
    CHECK(manager.stats().evictions == 0);
    CHECK(manager.stats().peak_uploaded_bytes == bench.peak);
    // Level 0 of every texture through the 64 KiB budget.
    CHECK(frames >=
          static_cast<int>(kMaterials * kEdge * kEdge * 4 / budget.upload_bytes_per_frame));
}

TEST_CASE("an evicted asset loads again", "[residency][eviction]") {
    Bench bench;
    const AssetId first = bench.add_texture("a.png", 8, 10);
    const AssetId second = bench.add_texture("b.png", 8, 20);
    const AssetId third = bench.add_texture("c.png", 8, 30);
    ResidencyManager& manager = bench.open({.memory_bytes = 2 * texture_memory(8)});

    TextureHandle a = manager.request_texture(first, TextureRole::Color);
    TextureHandle b = manager.request_texture(second, TextureRole::Color);
    bench.settle();
    REQUIRE(a.get() != nullptr);
    REQUIRE(b.get() != nullptr);
    // Released, they stay while there is room; `a` is the least recently used.
    a = {};
    b = {};
    bench.update();
    CHECK(manager.find_texture(second, TextureRole::Color));
    CHECK(manager.find_texture(first, TextureRole::Color)); // and now `second` is
    CHECK(manager.stats().evictions == 0);

    const TextureHandle c = manager.request_texture(third, TextureRole::Color);
    bench.settle();
    REQUIRE(c.get() != nullptr);
    CHECK(manager.stats().evictions == 1);
    CHECK_FALSE(manager.find_texture(second, TextureRole::Color));
    CHECK(manager.find_texture(first, TextureRole::Color));
    CHECK(bench.device.live_textures() == 2);

    b = manager.request_texture(second, TextureRole::Color);
    bench.settle();
    REQUIRE(b.get() != nullptr);
    const std::vector<std::byte>& pixels = bench.device.texture_pixels(b.get()->texture);
    REQUIRE(pixels.size() == std::size_t{8} * 8 * 4);
    CHECK(std::ranges::all_of(pixels, [](std::byte value) { return value == std::byte{20}; }));
    CHECK(manager.stats().resident_bytes <= manager.budget().memory_bytes);
    CHECK(bench.device.invalid_destroys() == 0);
}

TEST_CASE("what is referenced is never evicted, even over the budget", "[residency][eviction]") {
    Bench bench;
    std::vector<AssetId> ids;
    ids.reserve(4);
    for (int i = 0; i < 4; ++i) {
        ids.push_back(bench.add_texture(std::to_string(i) + ".png", 8));
    }
    const LogCapture log("Assets");
    ResidencyManager& manager = bench.open({.texture_slots = 2});
    std::vector<TextureHandle> held;
    held.reserve(ids.size());
    for (const AssetId id : ids) {
        held.push_back(manager.request_texture(id, TextureRole::Data));
    }
    bench.settle();
    bench.update();
    for (const TextureHandle& texture : held) {
        CHECK(texture.get() != nullptr);
    }
    CHECK(log.count("exceed the budget") == 1);

    held.clear();
    bench.update();
    CHECK(bench.device.live_textures() == 2);
    manager.evict_unreferenced();
    CHECK(bench.device.live_textures() == 0);
    CHECK(manager.stats().resident_bytes == 0);
}

TEST_CASE("a large texture is spread over frames and only then used", "[residency][upload]") {
    Bench bench;
    const AssetId large = bench.add_texture("large.png", 256); // 256 KiB
    const AssetId material = bench.add_material("m.material.json", textured(large));
    ResidencyManager& manager = bench.open({.upload_bytes_per_frame = 1}); // raised to the minimum
    CHECK(manager.budget().upload_bytes_per_frame == kMinUploadBytes);

    const MaterialHandle handle = manager.request_material(material);
    int partial = 0;
    for (int frame = 0; frame < 20000 && (handle.get() == nullptr || !handle.get()->complete);
         ++frame) {
        bench.update();
        if (bench.device.live_textures() == 1 && !handle.get()->complete) {
            // The material already draws, with the slot's neutral value.
            CHECK(handle.get()->material->texture_indices[0] == kInvalidBindlessIndex);
            ++partial;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(handle.get() != nullptr);
    CHECK(handle.get()->complete);
    CHECK(handle.get()->material->texture_indices[0] != kInvalidBindlessIndex);
    CHECK(partial >= 256 * 256 * 4 / static_cast<int>(kMinUploadBytes) - 1);
}

TEST_CASE("a mesh is uploaded in slices with its nodes", "[residency][mesh]") {
    Bench bench;
    const AssetId sphere = bench.add_sphere();
    ResidencyManager& manager = bench.open({.upload_bytes_per_frame = kMinUploadBytes});
    MeshHandle mesh = manager.request_mesh(sphere);
    bench.settle();
    REQUIRE(mesh.get() != nullptr);
    CHECK(mesh.get()->has_nodes);
    CHECK_FALSE(mesh.get()->nodes.empty());
    CHECK(mesh.get()->bytes == manager.stats().resident_bytes);
    CHECK(bench.device.live_buffers() == 3);
    mesh = {};
    manager.evict_unreferenced();
    CHECK(bench.device.live_buffers() == 0);
}

TEST_CASE("finish completes one asset at once", "[residency][finish]") {
    Bench bench;
    const AssetId color = bench.add_texture("color.png", 128);
    const AssetId other = bench.add_texture("other.png");
    const AssetId material = bench.add_material("m.material.json", textured(color));
    ResidencyManager& manager = bench.open({.upload_bytes_per_frame = kMinUploadBytes});
    const TextureHandle waiting = manager.request_texture(other, TextureRole::Color);
    const MaterialHandle handle = manager.request_material(material);
    manager.finish(handle);
    REQUIRE(handle.get() != nullptr);
    CHECK(handle.get()->complete);
    CHECK(waiting.get() == nullptr);
    bench.settle();
    CHECK(waiting.get() != nullptr);
}

TEST_CASE("a failure keeps its cause and is tried again on request", "[residency][failure]") {
    Bench bench;
    const AssetId broken = bench.add_file("a.png", "not an image", AssetKind::Texture);
    const AssetId mesh = bench.add_file("a.glb", "not a glb", AssetKind::Mesh);
    const AssetId material = bench.add_file("a.material.json", "{}", AssetKind::Material);
    ResidencyManager& manager = bench.open();

    const TextureHandle texture = manager.request_texture(broken, TextureRole::Color);
    const MeshHandle model = manager.request_mesh(mesh);
    const MaterialHandle invalid = manager.request_material(material);
    const TextureHandle unknown = manager.request_texture(AssetId::generate(), TextureRole::Color);
    CHECK(unknown.state() == State::Failed); // known at once
    CHECK(unknown.failure().status == ResolveStatus::NotInCatalog);
    CHECK(manager.request_mesh(broken).failure().status == ResolveStatus::WrongKind);
    bench.settle();
    CHECK(texture.state() == State::Failed);
    CHECK(texture.failure().status == ResolveStatus::ImportFailed);
    CHECK_THAT(texture.failure().detail, ContainsSubstring("a.png"));
    CHECK(model.state() == State::Failed);
    CHECK(invalid.state() == State::Failed);
    CHECK(bench.device.live_textures() == 0);
    CHECK(bench.device.live_buffers() == 0);
    CHECK(manager.material_table().size() == 0);

    // The file is repaired: the old handle keeps its failure, a new request reads it again.
    std::filesystem::copy_file(std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / "rgba_4x2.png",
                               bench.path("a.png"),
                               std::filesystem::copy_options::overwrite_existing);
    const TextureHandle again = manager.request_texture(broken, TextureRole::Color);
    manager.finish(again);
    CHECK(again.get() != nullptr);
    CHECK(texture.state() == State::Failed);
}

TEST_CASE("a device failure during a load releases what it created", "[residency][failure]") {
    for (std::size_t step = 1; step <= 3; ++step) {
        for (const bool at_upload : {false, true}) {
            CAPTURE(step, at_upload);
            Bench bench;
            const AssetId sphere = bench.add_sphere();
            ResidencyManager& manager = bench.open();
            at_upload ? bench.device.fail_upload_at(step) : bench.device.fail_creation_at(step);
            const MeshHandle mesh = manager.request_mesh(sphere);
            manager.finish(mesh);
            CHECK(mesh.state() == State::Failed);
            CHECK_THAT(mesh.failure().detail, ContainsSubstring("sphere.glb"));
            CHECK(bench.device.live_buffers() == 0);
            CHECK(manager.stats().resident_bytes == 0);
        }
    }
}

TEST_CASE("a load nobody waits for is dropped", "[residency][cancel]") {
    Bench bench;
    const AssetId color = bench.add_texture("color.png");
    const AssetId material = bench.add_material("m.material.json", textured(color));
    ResidencyManager& manager = bench.open();
    {
        const TextureHandle texture = manager.request_texture(color, TextureRole::Data);
        const MaterialHandle handle = manager.request_material(material);
        bench.update();
    }
    bench.settle();
    CHECK(bench.device.live_textures() == 0);
    CHECK(manager.material_table().size() == 0);
    CHECK(manager.stats().materials == 0);
}

TEST_CASE("handles may outlive their manager", "[residency][lifetime]") {
    Bench bench;
    const AssetId color = bench.add_texture("color.png");
    const AssetId slow = bench.add_texture("slow.png", 256);
    const AssetId material = bench.add_material("m.material.json", textured(color));
    ResidencyManager& manager = bench.open();
    const MaterialHandle handle = manager.request_material(material);
    manager.finish(handle);
    const TextureHandle loading = manager.request_texture(slow, TextureRole::Color);
    manager.update();
    bench.manager.reset();
    CHECK(handle.state() == State::Failed);
    CHECK(handle.get() == nullptr);
    CHECK(loading.state() == State::Failed);
    CHECK(bench.device.live_textures() == 0);
}

TEST_CASE("one texture exists per colour space and is shared", "[residency][texture]") {
    Bench bench;
    const AssetId image = bench.add_texture("a.png");
    const AssetId m1 = bench.add_material("1.material.json", textured(image));
    const AssetId m2 = bench.add_material("2.material.json", textured(image));
    ResidencyManager& manager = bench.open();
    const MaterialHandle first = manager.request_material(m1);
    const MaterialHandle second = manager.request_material(m2, Priority::Preview);
    const TextureHandle data = manager.request_texture(image, TextureRole::Data);
    bench.settle();
    CHECK(bench.device.live_textures() == 2);
    CHECK(first.get()->material->texture_indices[0] == second.get()->material->texture_indices[0]);
    CHECK(bench.device.texture_desc(data.get()->texture)->format ==
          aurore::rhi::Format::R8G8B8A8_UNORM);
    CHECK(bench.device.texture_desc(data.get()->texture)->generate_mips);
}

TEST_CASE("a preview leaves the reserves to the scene", "[residency][preview]") {
    Bench bench;
    const AssetId color = bench.add_texture("color.png");
    const AssetId material = bench.add_material("m.material.json", textured(color));
    const AssetId plain = bench.add_material("plain.material.json", {});
    ResidencyManager& manager = bench.open();

    bench.device.set_texture_capacity(kPreviewTextureReserve);
    const MaterialHandle refused = manager.request_material(material, Priority::Preview);
    bench.settle();
    CHECK(refused.state() == State::Failed);
    CHECK_THAT(refused.failure().detail, ContainsSubstring("leaves no room"));
    CHECK(bench.device.live_textures() == 0);
    CHECK(manager.material_table().size() == 0);
    // The scene may use them.
    const MaterialHandle placed = manager.request_material(material);
    bench.settle();
    REQUIRE(placed.get() != nullptr);
    CHECK(placed.get()->material->texture_indices[0] != kInvalidBindlessIndex);

    {
        const auto held = leave_free_slots(manager.material_table(), kPreviewMaterialReserve);
        const MaterialHandle no_slot = manager.request_material(plain, Priority::Preview);
        bench.settle();
        CHECK(no_slot.state() == State::Failed);
        CHECK_THAT(no_slot.failure().detail, ContainsSubstring("capacity"));
    }
    const MaterialHandle preview = manager.request_material(plain, Priority::Preview);
    bench.settle();
    CHECK(preview.get() != nullptr);

    // Nor does a preview go over the memory budget.
    manager.set_budget({.memory_bytes = manager.stats().resident_bytes});
    const TextureHandle over = manager.request_texture(color, TextureRole::Data, Priority::Preview);
    bench.settle();
    CHECK(over.state() == State::Failed);
}

TEST_CASE("a scene takes over a load a preview began", "[residency][preview]") {
    Bench bench;
    const AssetId color = bench.add_texture("color.png");
    const AssetId material = bench.add_material("m.material.json", textured(color));
    ResidencyManager& manager = bench.open();
    bench.device.set_texture_capacity(1); // refused to a preview
    const MaterialHandle preview = manager.request_material(material, Priority::Preview);
    const MaterialHandle scene = manager.request_material(material);
    bench.settle();
    REQUIRE(scene.get() != nullptr);
    CHECK(scene.get() == preview.get());
    CHECK(scene.get()->material->texture_indices[0] != kInvalidBindlessIndex);
}

TEST_CASE("browsing many assets evicts the oldest instead of filling up", "[residency][preview]") {
    Bench bench;
    std::vector<AssetId> ids;
    for (int i = 0; i < 40; ++i) {
        const std::string name = std::to_string(i);
        ids.push_back(bench.add_material(name + ".material.json",
                                         textured(bench.add_texture(name + ".png"))));
    }
    ResidencyManager& manager = bench.open({.texture_slots = kPreviewTextureReserve + 4});
    for (const AssetId id : ids) {
        const MaterialHandle preview = manager.request_material(id, Priority::Preview);
        bench.settle();
        REQUIRE(preview.get() != nullptr);
        CHECK(preview.get()->complete);
        CHECK(bench.device.live_textures() <= 4);
    }
    CHECK(manager.stats().evictions > 0);
    CHECK(bench.device.invalid_destroys() == 0);
}

TEST_CASE("an unsaved material is never evicted", "[residency][material]") {
    Bench bench;
    const AssetId id = bench.add_material("m.material.json", {});
    ResidencyManager& manager = bench.open();
    MaterialHandle handle = manager.request_material(id);
    manager.finish(handle);
    MaterialAsset edited;
    edited.roughness_factor = 0.25F;
    REQUIRE(manager.update_material(id, edited).ok());
    handle = {};
    manager.evict_unreferenced();
    const MaterialHandle kept = manager.find_material(id);
    REQUIRE(kept);
    CHECK(kept.get()->material->asset == edited);
    CHECK(manager.dirty_materials() == std::vector{id});
}

TEST_CASE("leaving a scene unloads what the next one does not use", "[residency][scene_assets]") {
    Bench bench;
    const AssetId shared =
        bench.add_material("shared.material.json", textured(bench.add_texture("shared.png")));
    const AssetId old =
        bench.add_material("old.material.json", textured(bench.add_texture("old.png")));
    const AssetId sphere = bench.add_sphere();
    SceneAssets manager{bench.database, bench.open()};
    const AssetId builtin = AssetId::generate();
    manager.register_builtin_mesh(builtin, {});
    REQUIRE(manager.resolve_material(shared).ok());
    REQUIRE(manager.resolve_material(old).ok());
    REQUIRE(manager.resolve(sphere).ok());
    CHECK(bench.device.live_textures() == 2);

    manager.begin_scene();
    CHECK(manager.stream_material(shared).status == ResolveStatus::AlreadyLoaded);
    manager.end_scene();
    manager.residency.evict_unreferenced();

    CHECK(manager.find_material(shared) != nullptr);
    CHECK(manager.find_material(old) == nullptr);
    CHECK(manager.find(sphere) == nullptr);
    CHECK(manager.find(builtin) != nullptr);
    CHECK(bench.device.live_textures() == 1);
    CHECK(bench.device.live_buffers() == 0);
    CHECK(manager.resolve(sphere).status == ResolveStatus::Loaded);
}

TEST_CASE("streaming reports a bad file at once and uploads later", "[residency][scene_assets]") {
    Bench bench;
    const AssetId sphere = bench.add_sphere();
    const AssetId broken = bench.add_file("bad.glb", "not a glb", AssetKind::Mesh);
    const AssetId color = bench.add_texture("color.png");
    const AssetId bad_color = bench.add_file("bad.png", "no", AssetKind::Texture);
    const LogCapture log("Assets");
    SceneAssets manager{bench.database, bench.open()};

    CHECK(manager.stream(broken).status == ResolveStatus::ImportFailed);
    CHECK(manager.stream(sphere).ok());
    CHECK(manager.find(sphere) == nullptr);
    CHECK(bench.device.uploads() == 0);
    std::uint32_t index = kInvalidBindlessIndex;
    for (int frame = 0; frame < 20000 &&
                        (index == kInvalidBindlessIndex || manager.residency.stats().loading != 0);
         ++frame) {
        manager.residency.update();
        index = manager.stream_texture(color, TextureRole::Color);
        CHECK(manager.stream_texture(bad_color, TextureRole::Color) == kInvalidBindlessIndex);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(index != kInvalidBindlessIndex);
    CHECK(manager.find(sphere) != nullptr);
    static_cast<void>(manager.stream_texture(bad_color, TextureRole::Color));
    CHECK(log.count("cannot be used") == 1);

    // A scenario's frames do not depend on timing.
    aurore::assets::AssetDatabase blocking_db;
    aurore::residency::ResidencyManager blocking_gpu{bench.device, blocking_db, bench.pool};
    SceneAssets blocking{blocking_db, blocking_gpu};
    blocking.set_blocking(true);
    blocking.database.open_project(aurore::assets::load_project(bench.dir.root).value());
    CHECK(blocking.stream(sphere).ok());
    CHECK(blocking.find(sphere) != nullptr);
    CHECK(blocking.stream_texture(color, TextureRole::Color) != kInvalidBindlessIndex);
}

TEST_CASE("a preview keeps a scene mesh alive after the scene closes",
          "[residency][scene_assets]") {
    Bench bench;
    const AssetId sphere = bench.add_sphere();
    ResidencyManager& gpu = bench.open();
    {
        const MeshHandle preview = gpu.request_mesh(sphere, Priority::Preview);
        gpu.finish(preview);
        REQUIRE(preview.get() != nullptr);
        {
            SceneAssets scene{bench.database, gpu};
            REQUIRE(scene.resolve(sphere).ok());
            CHECK(scene.find(sphere) == &preview.get()->mesh);
        }
        gpu.evict_unreferenced();
        CHECK(bench.device.live_buffers() > 0);
    }
    gpu.evict_unreferenced();
    CHECK(bench.device.live_buffers() == 0);
}
