// 0038:T004b (ADR-0037 section 9): the committed vegetation content and scene in the Sandbox
// project. Five Poly Haven CC0 plant models under `projects/Sandbox/Assets/Vegetation/` with their
// project materials, and `Scenes/vegetation_scene.json`: the committed terrain scene with a
// vegetation (plant types taken from the models, scattered by their rules, and the procedural
// grass) and its `.veg` sidecar.
//
// The foliage needs an alpha channel the downloads keep apart (a colour JPG and an alpha PNG), and
// a material has no opacity slot, so each masked material's base colour is a merged RGBA PNG: the
// JPG's colour with the alpha PNG's grey as alpha (merged_png below; the inputs are committed).
//
// The hidden case "[.][vegetation-scene-generate]" writes the merged PNGs, registers the textures
// and models (their sidecars are committed), writes the materials and the scene; run it only to
// change the content on purpose:
//   build\msvc-debug\tests\aurore_cpu_tests.exe "[vegetation-scene-generate]"
// The other cases read the committed files, so they test what File > Load opens in the editor.

#include <aurore/assets/material_asset.hpp>
#include <aurore/assets/texture_asset.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/procedural/vegetation_scatter.hpp>
#include <aurore/residency/mesh_asset.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "../editor/play_session.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "sandbox_entity.hpp"

// stb_image_write (the stb port the assets module already uses, ADR-0021 section 1): the PNG
// encoder of the merged foliage textures, in this translation unit only.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

using aurore::assets::AlphaMode;
using aurore::assets::MaterialAsset;
using aurore::assets::ResolveStatus;
using aurore::assets::TextureSlot;
using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::physics::BoxShape;
using aurore::scene_io::Scene;
using aurore::test::CountingDevice;
using aurore::world::Collider;
using aurore::world::PlantInstance;
using aurore::world::PlantPart;
using aurore::world::PlantScatterRules;
using aurore::world::PlantType;
using aurore::world::Terrain;
using aurore::world::Transform;
using aurore::world::Vegetation;

namespace {

std::filesystem::path assets_dir() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets";
}

std::filesystem::path terrain_scene_path() {
    return assets_dir() / "Scenes" / "terrain_scene.json";
}

std::filesystem::path vegetation_scene_path() {
    return assets_dir() / "Scenes" / "vegetation_scene.json";
}

// The file's bytes; text files (the scene) with every CR removed, as the repository stores them
// with LF (.gitattributes) and Scene::save writes CRLF on Windows.
std::string file_bytes(const std::filesystem::path& path, bool text) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (text) {
        std::erase(bytes, '\r');
    }
    return bytes;
}

// A foliage base colour: the colour JPG's RGB and the alpha PNG's grey (its red channel; the
// greyscale PNG decodes with R = G = B) as alpha, written as `output`.
struct MergedTexture {
    const char* color;
    const char* alpha;
    const char* output;
};
constexpr MergedTexture kMergedTextures[] = {
    {.color = "Vegetation/fern_02/textures/fern_02_diff_1k.jpg",
     .alpha = "Vegetation/fern_02/textures/fern_02_alpha_1k.png",
     .output = "Vegetation/fern_02/textures/fern_02_diff_rgba_1k.png"},
    {.color = "Vegetation/dandelion_01/textures/dandelion_01_diff_1k.jpg",
     .alpha = "Vegetation/dandelion_01/textures/dandelion_01_alpha_1k.png",
     .output = "Vegetation/dandelion_01/textures/dandelion_01_diff_rgba_1k.png"},
    {.color = "Vegetation/shrub_01/textures/shrub_01_diff_1k.jpg",
     .alpha = "Vegetation/shrub_01/textures/shrub_01_alpha_1k.png",
     .output = "Vegetation/shrub_01/textures/shrub_01_diff_rgba_1k.png"},
    {.color = "Vegetation/tree_small_02/textures/tree_small_02_leaves_diff_1k.jpg",
     .alpha = "Vegetation/tree_small_02/textures/tree_small_02_leaves_alpha_1k.png",
     .output = "Vegetation/tree_small_02/textures/tree_small_02_leaves_diff_rgba_1k.png"},
    {.color = "Vegetation/fir_sapling/textures/fir_sapling_twigs_diff_1k.jpg",
     .alpha = "Vegetation/fir_sapling/textures/fir_sapling_twigs_alpha_1k.png",
     .output = "Vegetation/fir_sapling/textures/fir_sapling_twigs_diff_rgba_1k.png"},
};

void append_png_bytes(void* context, void* data, int size) {
    auto* out = static_cast<std::string*>(context);
    const auto* bytes = static_cast<const char*>(data);
    out->append(bytes, bytes + size);
}

// The PNG bytes of a merged texture (stb_image_write's encoder at its default compression: the
// same inputs give the same bytes).
std::string merged_png(const MergedTexture& merged) {
    const aurore::assets::DecodedImage color =
        aurore::assets::decode_image_file(assets_dir() / merged.color);
    const aurore::assets::DecodedImage alpha =
        aurore::assets::decode_image_file(assets_dir() / merged.alpha);
    REQUIRE(color.width > 0);
    REQUIRE(color.height > 0);
    REQUIRE(color.width == alpha.width);
    REQUIRE(color.height == alpha.height);
    std::vector<std::byte> rgba = color.rgba8;
    for (std::size_t texel = 0; texel < rgba.size() / 4; ++texel) {
        rgba[(texel * 4) + 3] = alpha.rgba8[texel * 4];
    }
    std::string png;
    const int width = static_cast<int>(color.width);
    const int height = static_cast<int>(color.height);
    const int stride = width * 4;
    // As write_view_png. Not a REQUIRE: static analysis does not see one as the end of the case.
    if (stride < 4 || rgba.size() != static_cast<std::size_t>(stride) * color.height) {
        throw std::runtime_error("a foliage texture has another size than its pixels");
    }
    REQUIRE(stbi_write_png_to_func(append_png_bytes, &png, width, height, 4, rgba.data(), stride) !=
            0);
    return png;
}

// The registered textures (their committed .meta.json ids) by file, relative to Assets/.
struct ProjectTexture {
    AssetId id;
    const char* file;
};
// clang-format off
const ProjectTexture kTextures[] = {
    {AssetId::from_string("32bf63c7-82cc-4fee-a3c5-6b15644373da"), "Vegetation/fern_02/textures/fern_02_diff_rgba_1k.png"},
    {AssetId::from_string("02558e83-8a12-4c38-a425-bccd9106d440"), "Vegetation/fern_02/textures/fern_02_nor_gl_1k.jpg"},
    {AssetId::from_string("f3aa2ce6-8e4a-477a-a39f-61d18b2d1b31"), "Vegetation/fern_02/textures/fern_02_arm_1k.jpg"},
    {AssetId::from_string("2ba33cf7-a784-4273-8556-4d68207e1d5f"), "Vegetation/dandelion_01/textures/dandelion_01_diff_rgba_1k.png"},
    {AssetId::from_string("80bca4a9-3f3b-4569-b6bc-c699f9500c2a"), "Vegetation/dandelion_01/textures/dandelion_01_nor_gl_1k.jpg"},
    {AssetId::from_string("680d5fa7-714e-4955-97ab-e228db4981da"), "Vegetation/dandelion_01/textures/dandelion_01_arm_1k.jpg"},
    {AssetId::from_string("e9ac01cf-5a68-441c-ac9c-6d9fb7177f73"), "Vegetation/shrub_01/textures/shrub_01_diff_rgba_1k.png"},
    {AssetId::from_string("01dca77f-eba3-41af-8411-fb50eb38b653"), "Vegetation/shrub_01/textures/shrub_01_nor_gl_1k.jpg"},
    {AssetId::from_string("13c95bb8-72cf-4ec0-bf1d-0b9ea882e55b"), "Vegetation/shrub_01/textures/shrub_01_arm_1k.jpg"},
    {AssetId::from_string("80a4b5a6-ea32-40fc-aa1d-e5afb36460cb"), "Vegetation/tree_small_02/textures/tree_small_02_leaves_diff_rgba_1k.png"},
    {AssetId::from_string("1b20b99e-b5ec-4de5-8b59-eb9035d37b1c"), "Vegetation/tree_small_02/textures/tree_small_02_leaves_nor_gl_1k.jpg"},
    {AssetId::from_string("d2b38b2b-aa9a-4813-8c62-abeba7903f9c"), "Vegetation/tree_small_02/textures/tree_small_02_leaves_arm_1k.jpg"},
    {AssetId::from_string("425c87d0-9dc1-491d-bd10-9b196e9cd3dc"), "Vegetation/tree_small_02/textures/tree_small_02_diff_1k.jpg"},
    {AssetId::from_string("7d1659c3-00cf-45f8-9031-105a1055fbe2"), "Vegetation/tree_small_02/textures/tree_small_02_nor_gl_1k.jpg"},
    {AssetId::from_string("8350f388-02b5-41c3-89c5-4180f3bdc0b7"), "Vegetation/tree_small_02/textures/tree_small_02_arm_1k.jpg"},
    {AssetId::from_string("8894dbc5-97b0-4abb-ab9f-f69903aa356d"), "Vegetation/fir_sapling/textures/fir_sapling_branches_diff_1k.jpg"},
    {AssetId::from_string("20bc5e1e-9351-4463-8eff-7d9df5dde9e1"), "Vegetation/fir_sapling/textures/fir_sapling_branches_nor_gl_1k.jpg"},
    {AssetId::from_string("3791588b-a199-43c0-acf1-5f7adab4b594"), "Vegetation/fir_sapling/textures/fir_sapling_branches_arm_1k.jpg"},
    {AssetId::from_string("45746255-ec81-48ae-a50d-2fd3ee85fb9b"), "Vegetation/fir_sapling/textures/fir_sapling_twigs_diff_rgba_1k.png"},
    {AssetId::from_string("76ce8075-afa3-468b-9e2e-5b10dec1cbf3"), "Vegetation/fir_sapling/textures/fir_sapling_twigs_nor_gl_1k.jpg"},
    {AssetId::from_string("a243ed27-ba06-4af0-8ef6-b07b6671c821"), "Vegetation/fir_sapling/textures/fir_sapling_twigs_arm_1k.jpg"},
};
// clang-format on

// The models (their committed .meta.json ids).
struct ProjectModel {
    AssetId id;
    const char* file;
};
enum Model : std::uint8_t { kFern, kDandelion, kShrub, kTree, kFir };
const ProjectModel kModels[] = {
    {AssetId::from_string("7e8f659d-27a2-4364-bff8-7a9ba781c76b"),
     "Vegetation/fern_02/fern_02_1k.gltf"},
    {AssetId::from_string("5f692c82-6d91-4658-bf5a-0403dfdf10dc"),
     "Vegetation/dandelion_01/dandelion_01_1k.gltf"},
    {AssetId::from_string("89d1f5d2-ba05-4ab7-83e2-6d9a820bd14f"),
     "Vegetation/shrub_01/shrub_01_1k.gltf"},
    {AssetId::from_string("327c50bb-027d-4e51-878c-9299a2e8a50b"),
     "Vegetation/tree_small_02/tree_small_02_1k.gltf"},
    {AssetId::from_string("bde4251e-6506-46c0-abdf-0b10821c0196"),
     "Vegetation/fir_sapling/fir_sapling_1k.gltf"},
};

// The project materials: kTextures indices of the base colour, the normal map and the packed
// arm map (occlusion R, roughness G, metallic B); masked foliage is cut out at 0.5 and transmits
// sun light. Every plant surface is double-sided like its glTF material, and not metallic.
struct ProjectMaterial {
    AssetId id;
    const char* file;
    std::size_t base_color;
    std::size_t normal;
    std::size_t arm;
    bool mask;
    float translucency;
};
enum Material : std::uint8_t {
    kFernMaterial,
    kDandelionMaterial,
    kShrubMaterial,
    kTreeLeavesMaterial,
    kTreeBarkMaterial,
    kFirBranchesMaterial,
    kFirTwigsMaterial
};
const ProjectMaterial kMaterials[] = {
    {AssetId::from_string("b21ec16b-c615-4386-ba34-457bbe40f34c"),
     "Vegetation/fern_02/fern_02.material.json", 0, 1, 2, true, 0.5F},
    {AssetId::from_string("d4654a54-6fce-40d2-84cb-2d339cc76fb0"),
     "Vegetation/dandelion_01/dandelion_01.material.json", 3, 4, 5, true, 0.4F},
    {AssetId::from_string("ffb8f719-9b17-41ba-a9b0-7985520ac8d5"),
     "Vegetation/shrub_01/shrub_01.material.json", 6, 7, 8, true, 0.4F},
    {AssetId::from_string("d4362b79-95b6-4308-8cf0-eeafb72af45b"),
     "Vegetation/tree_small_02/tree_small_02_leaves.material.json", 9, 10, 11, true, 0.5F},
    {AssetId::from_string("9abebda0-17bb-4331-8016-8b974f40c434"),
     "Vegetation/tree_small_02/tree_small_02_bark.material.json", 12, 13, 14, false, 0.0F},
    {AssetId::from_string("ebb1082a-eb63-4a33-8c56-14d1906f76b6"),
     "Vegetation/fir_sapling/fir_sapling_branches.material.json", 15, 16, 17, false, 0.0F},
    {AssetId::from_string("d59bb7b4-2ccc-4479-ac1a-252bff204ebb"),
     "Vegetation/fir_sapling/fir_sapling_twigs.material.json", 18, 19, 20, true, 0.4F},
};

MaterialAsset material_asset(const ProjectMaterial& material) {
    MaterialAsset asset;
    asset.metallic_factor = 0.0F;
    asset.texture(TextureSlot::BaseColor) = kTextures[material.base_color].id;
    asset.texture(TextureSlot::Normal) = kTextures[material.normal].id;
    for (const TextureSlot slot :
         {TextureSlot::Occlusion, TextureSlot::Roughness, TextureSlot::Metallic}) {
        asset.texture(slot) = kTextures[material.arm].id;
    }
    asset.alpha_mode = material.mask ? AlphaMode::Mask : AlphaMode::Opaque;
    asset.double_sided = true;
    asset.translucency = material.translucency;
    return asset;
}

// A plant part: the first index of its sub-mesh in the imported model and its material.
struct PartSpec {
    std::uint32_t first_index;
    Material material;
};

// A plant type: one variant of a model (the downloads line several variants up side by side; each
// becomes its own type, centred on the plant's origin), its drawing, bending and collision values
// and its scatter rules (plants per 100 m² on the dirt, grass and rock layers).
struct TypeSpec {
    const char* name;
    Model model;
    std::vector<PartSpec> parts;
    Vec3 offset;
    float draw_distance;
    bool cast_shadows;
    float stiffness;
    bool tree;
    Collider trunk;
    PlantScatterRules scatter;
};

PlantScatterRules rules(float dirt, float grass, float rock, float slope_max, float min_spacing,
                        float scale_min, float scale_max, std::uint32_t seed) {
    return PlantScatterRules{.layer_density = {dirt, grass, rock, 0.0F},
                             .slope_min_degrees = 0.0F,
                             .slope_max_degrees = slope_max,
                             .height_min = 0.0F,
                             .height_max = 1.0F,
                             .scale_min = scale_min,
                             .scale_max = scale_max,
                             .min_spacing = min_spacing,
                             .seed = seed};
}

// The sub-mesh first indices are the imported models' (checked by "The vegetation models import
// with the parts the plant types draw").
std::vector<TypeSpec> type_specs() {
    std::vector<TypeSpec> specs;
    const auto small = [&](const char* name, Model model, std::uint32_t first_index,
                           Material material, float draw_distance, float stiffness,
                           const PlantScatterRules& scatter) {
        specs.push_back({.name = name,
                         .model = model,
                         .parts = {{.first_index = first_index, .material = material}},
                         .offset = {0.0F, 0.0F, 0.0F},
                         .draw_distance = draw_distance,
                         .cast_shadows = false,
                         .stiffness = stiffness,
                         .tree = false,
                         .trunk = {},
                         .scatter = scatter});
    };
    const std::uint32_t fern[] = {13896U, 0U, 7152U, 16248U};
    const char* fern_names[] = {"Fern A", "Fern B", "Fern C", "Fern D"};
    for (std::uint32_t i = 0; i < 4; ++i) {
        small(fern_names[i], kFern, fern[i], kFernMaterial, 50.0F, 0.3F,
              rules(1.0F, 3.0F, 0.0F, 35.0F, 0.8F, 0.8F, 1.3F, 11U + i));
    }
    const std::uint32_t dandelion[] = {0U, 70626U, 140700U, 150240U, 158052U};
    const char* dandelion_names[] = {"Dandelion A", "Dandelion B", "Dandelion C", "Dandelion D",
                                     "Dandelion E"};
    for (std::uint32_t i = 0; i < 5; ++i) {
        small(dandelion_names[i], kDandelion, dandelion[i], kDandelionMaterial, 30.0F, 0.2F,
              rules(0.0F, 4.0F, 0.0F, 25.0F, 0.4F, 0.8F, 1.2F, 21U + i));
    }
    specs.push_back({.name = "Shrub",
                     .model = kShrub,
                     .parts = {{.first_index = 0U, .material = kShrubMaterial}},
                     .offset = {1.16F, 0.0F, 0.0F},
                     .draw_distance = 60.0F,
                     .cast_shadows = true,
                     .stiffness = 0.5F,
                     .tree = false,
                     .trunk = {},
                     .scatter = rules(0.5F, 0.5F, 0.0F, 30.0F, 3.0F, 0.9F, 1.3F, 31U)});
    const std::uint32_t fir[][2] = {{0U, 1638U}, {472206U, 473736U}, {924834U, 925986U}};
    const char* fir_names[] = {"Fir Sapling A", "Fir Sapling B", "Fir Sapling C"};
    for (std::uint32_t i = 0; i < 3; ++i) {
        specs.push_back({.name = fir_names[i],
                         .model = kFir,
                         .parts = {{.first_index = fir[i][0], .material = kFirBranchesMaterial},
                                   {.first_index = fir[i][1], .material = kFirTwigsMaterial}},
                         .offset = {0.0F, 0.0F, 0.0F},
                         .draw_distance = 90.0F,
                         .cast_shadows = true,
                         .stiffness = 0.7F,
                         .tree = true,
                         .trunk = {.center = {0.0F, 0.4F, 0.0F},
                                   .shape = BoxShape{.half_extents = {0.06F, 0.4F, 0.06F}}},
                         .scatter = rules(0.1F, 0.15F, 0.1F, 35.0F, 2.0F, 1.0F, 1.6F, 41U + i)});
    }
    // The tree's branches use a second UV set the importer does not read (TEXCOORD_0 only), so
    // they take the trunk's bark material through the first.
    specs.push_back({.name = "Small Tree",
                     .model = kTree,
                     .parts = {{.first_index = 0U, .material = kTreeBarkMaterial},
                               {.first_index = 284442U, .material = kTreeLeavesMaterial},
                               {.first_index = 6102582U, .material = kTreeBarkMaterial}},
                     .offset = {0.0F, 0.0F, 0.0F},
                     .draw_distance = 150.0F,
                     .cast_shadows = true,
                     .stiffness = 0.85F,
                     .tree = true,
                     // The leaning trunk's lowest 1.8 m (measured from the glTF's trunk primitive).
                     .trunk = {.center = {0.18F, 0.9F, 0.16F},
                               .shape = BoxShape{.half_extents = {0.27F, 0.9F, 0.27F}}},
                     .scatter = rules(0.1F, 0.15F, 0.0F, 25.0F, 8.0F, 0.9F, 1.2F, 51U)});
    return specs;
}

PlantType plant_type(const TypeSpec& spec) {
    PlantType type;
    type.name = spec.name;
    type.mesh = kModels[spec.model].id;
    for (const PartSpec& part : spec.parts) {
        type.parts.push_back(PlantPart{.first_index = part.first_index,
                                       .material = kMaterials[part.material].id,
                                       .position = spec.offset});
    }
    type.draw_distance = spec.draw_distance;
    type.cast_shadows = spec.cast_shadows;
    type.stiffness = spec.stiffness;
    type.tree = spec.tree;
    type.trunk = spec.trunk;
    type.scatter = spec.scatter;
    return type;
}

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}

// The committed terrain scene with a vegetation entity: every plant type scattered by its rules
// over the whole terrain, and the default procedural grass.
void build_vegetation_scene(Scene& scene) {
    REQUIRE(scene.load(terrain_scene_path()));
    Registry& registry = scene.registry();
    const Entity ground = named(registry, "Terrain");
    REQUIRE(ground != kNullEntity);
    const Terrain& terrain = registry.get<Terrain>(ground);
    const Vec3 translation = registry.get<Transform>(ground).position;
    const Vec3 origin = aurore::world::terrain_origin(terrain, translation);
    const float extent = static_cast<float>(terrain.sample_count - 1) * terrain.spacing;

    Vegetation vegetation;
    for (const TypeSpec& spec : type_specs()) {
        vegetation.plant_types.push_back(plant_type(spec));
    }
    std::vector<std::uint32_t> all(vegetation.plant_types.size());
    std::iota(all.begin(), all.end(), 0U);
    const auto scattered = aurore::procedural::scatter_vegetation(vegetation, terrain, translation,
                                                                  {.min_x = origin.x,
                                                                   .min_z = origin.z,
                                                                   .max_x = origin.x + extent,
                                                                   .max_z = origin.z + extent},
                                                                  all);
    REQUIRE(scattered.has_value());

    const Entity entity =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Terrain);
    registry.emplace<Transform>(entity, Transform{});
    registry.emplace<Name>(entity, Name{.value = "Vegetation"});
    registry.emplace<Vegetation>(entity, std::move(vegetation));
}

// The scene's sidecar data files beside `scene_path`, by name.
std::vector<std::filesystem::path> sidecars(const std::filesystem::path& scene_path) {
    std::vector<std::filesystem::path> found;
    const std::string prefix = aurore::core::to_utf8(scene_path.stem()) + ".";
    for (const auto& entry : std::filesystem::directory_iterator(scene_path.parent_path())) {
        const std::string name = aurore::core::to_utf8(entry.path().filename());
        if (name.starts_with(prefix) && entry.path().extension() != ".json") {
            found.push_back(entry.path().filename());
        }
    }
    std::ranges::sort(found);
    return found;
}

void no_prepare(Scene& /*scene*/) {}

// Stops the Play session however the test case ends, like test_terrain_scene's StopOnExit.
class StopOnExit {
public:
    StopOnExit(PlaySession& session, std::unique_ptr<Scene>& scene, SelectionState& selection)
        : session_(session), scene_(scene), selection_(selection) {}
    StopOnExit(const StopOnExit&) = delete;
    StopOnExit& operator=(const StopOnExit&) = delete;
    StopOnExit(StopOnExit&&) = delete;
    StopOnExit& operator=(StopOnExit&&) = delete;
    ~StopOnExit() {
        static_cast<void>(session_.stop(scene_, selection_));
    }

private:
    PlaySession& session_;
    std::unique_ptr<Scene>& scene_;
    SelectionState& selection_;
};

} // namespace

TEST_CASE("Write the vegetation content and scene", "[.][vegetation-scene-generate]") {
    for (const MergedTexture& merged : kMergedTextures) {
        std::ofstream out(assets_dir() / merged.output, std::ios::binary | std::ios::trunc);
        const std::string png = merged_png(merged);
        out.write(png.data(), static_cast<std::streamsize>(png.size()));
        REQUIRE(out.good());
    }
    // Registering writes the sidecars on the first run and reuses them after.
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());
    for (const ProjectTexture& texture : kTextures) {
        const AssetId id = manager.database.import_project_texture(assets_dir() / texture.file);
        INFO(texture.file << " is " << id.to_string());
        CHECK(id == texture.id);
    }
    for (const ProjectModel& model : kModels) {
        const aurore::assets::ProjectImport imported =
            manager.import_project_mesh(assets_dir() / model.file);
        INFO(model.file << " is " << imported.id.to_string());
        CHECK(imported.id == model.id);
        const aurore::assets::MeshAsset* mesh = manager.find(imported.id);
        const std::vector<aurore::assets::ModelNode>* nodes = manager.find_nodes(imported.id);
        REQUIRE(mesh != nullptr);
        REQUIRE(nodes != nullptr);
        for (const aurore::assets::ModelNode& node : *nodes) {
            for (const std::uint32_t sub_mesh : node.sub_meshes) {
                UNSCOPED_INFO(model.file << " node " << node.name << " sub-mesh " << sub_mesh
                                         << " first index "
                                         << mesh->sub_meshes[sub_mesh].first_index << " count "
                                         << mesh->sub_meshes[sub_mesh].index_count);
            }
        }
        for (const std::string& warning : imported.warnings) {
            UNSCOPED_INFO(model.file << ": " << warning);
        }
    }
    for (const ProjectMaterial& material : kMaterials) {
        const std::filesystem::path relative = material.file;
        const MaterialAsset asset = material_asset(material);
        if (const auto existing = manager.database.resolve_path(relative)) {
            // A committed material stays: regenerating it means deleting the file and sidecar.
            INFO(material.file << " is " << existing->to_string());
            CHECK(*existing == material.id);
            CHECK(aurore::assets::load_material_file(assets_dir() / relative) == asset);
        } else {
            const AssetId id = manager.database.create_material_asset(relative, asset);
            INFO(material.file << " is " << id.to_string());
            CHECK(id == material.id);
        }
    }
    Scene scene;
    build_vegetation_scene(scene);
    REQUIRE(scene.save(vegetation_scene_path()));
    SUCCEED("wrote " + vegetation_scene_path().string());
}

TEST_CASE("The merged foliage textures are reproducible byte for byte and cut out",
          "[vegetation][vegetation-scene]") {
    for (const MergedTexture& merged : kMergedTextures) {
        INFO(merged.output);
        const std::string png = merged_png(merged);
        CHECK(png == file_bytes(assets_dir() / merged.output, false));
        // Leaves and the gaps between them: some texels are cut out, some kept.
        const aurore::assets::DecodedImage image =
            aurore::assets::decode_image_file(assets_dir() / merged.output);
        std::size_t cut = 0;
        std::size_t kept = 0;
        for (std::size_t texel = 0; texel < image.rgba8.size() / 4; ++texel) {
            const auto alpha = std::to_integer<std::uint32_t>(image.rgba8[(texel * 4) + 3]);
            cut += alpha < 128U ? 1U : 0U;
            kept += alpha >= 128U ? 1U : 0U;
        }
        CHECK(cut > image.rgba8.size() / 4 / 20);
        CHECK(kept > image.rgba8.size() / 4 / 20);
    }
}

TEST_CASE("The vegetation scene is reproducible byte for byte (line endings aside)",
          "[vegetation][vegetation-scene]") {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "aurore_vegetation_scene_test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path generated = directory / vegetation_scene_path().filename();
    Scene scene;
    build_vegetation_scene(scene);
    REQUIRE(scene.save(generated));

    CHECK(file_bytes(generated, true) == file_bytes(vegetation_scene_path(), true));
    const std::vector<std::filesystem::path> files = sidecars(generated);
    CHECK(files == sidecars(vegetation_scene_path()));
    REQUIRE(files.size() == 3); // the terrain's heights and weights, the plants
    for (const std::filesystem::path& file : files) {
        INFO(file.string());
        CHECK(file_bytes(directory / file, false) ==
              file_bytes(vegetation_scene_path().parent_path() / file, false));
    }
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
}

TEST_CASE("The committed vegetation scene holds plants of every type on the terrain",
          "[vegetation][vegetation-scene]") {
    Scene terrain_scene;
    REQUIRE(terrain_scene.load(terrain_scene_path()));
    Scene scene;
    REQUIRE(scene.load(vegetation_scene_path()));
    Registry& registry = scene.registry();

    // The terrain scene's ground, sky, fog and wind, unchanged.
    const Entity ground = named(registry, "Terrain");
    REQUIRE(ground != kNullEntity);
    CHECK(registry.get<Terrain>(ground) ==
          terrain_scene.registry().get<Terrain>(named(terrain_scene.registry(), "Terrain")));
    CHECK(scene.sky() == terrain_scene.sky());
    CHECK(scene.fog() == terrain_scene.fog());
    CHECK(scene.wind() == terrain_scene.wind());

    const aurore::world::VegetationChoice choice = aurore::world::choose_vegetation(registry);
    REQUIRE(choice.found);
    CHECK(choice.ignored == 0);
    Vegetation& vegetation = registry.get<Vegetation>(choice.entity);
    REQUIRE(aurore::world::validate_vegetation(vegetation).has_value());
    CHECK(vegetation.grass.enabled);

    const std::vector<TypeSpec> specs = type_specs();
    REQUIRE(vegetation.plant_types.size() == specs.size());
    std::vector<std::size_t> counts(specs.size(), 0);
    for (const PlantInstance& instance : vegetation.instances) {
        ++counts[instance.plant_type];
    }
    std::size_t trees = 0;
    for (std::size_t i = 0; i < specs.size(); ++i) {
        INFO(specs[i].name << ": " << counts[i] << " plants");
        CHECK(vegetation.plant_types[i] == plant_type(specs[i]));
        CHECK(counts[i] > 0);
        trees += vegetation.plant_types[i].tree ? counts[i] : 0;
    }
    // A small forest.
    INFO(trees << " trees");
    CHECK(trees >= 10);
    CHECK(trees < 256);

    // Every plant stands on the ground: putting them back on the terrain moves none.
    const Vec3 translation = registry.get<Transform>(ground).position;
    CHECK(aurore::procedural::resnap_vegetation(vegetation, registry.get<Terrain>(ground),
                                                translation) == 0);
}

TEST_CASE("The vegetation materials resolve with their textures and foliage keys",
          "[vegetation][vegetation-scene][assets]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());
    for (const ProjectMaterial& material : kMaterials) {
        INFO(material.file);
        CHECK(manager.database.resolve_path(material.file) == material.id);
        REQUIRE(manager.resolve_material(material.id).status == ResolveStatus::Loaded);
        const aurore::residency::ResidentMaterial* resident = manager.find_material(material.id);
        REQUIRE(resident != nullptr);
        CHECK(resident->asset == material_asset(material));
        for (std::size_t slot = 0; slot < aurore::assets::kTextureSlotCount; ++slot) {
            INFO("slot " << slot);
            CHECK(resident->texture_indices[slot] != aurore::rhi::kInvalidBindlessIndex);
        }
        // The file is already in the writer's exact format.
        CHECK(aurore::assets::serialize_material(
                  aurore::assets::load_material_file(assets_dir() / material.file)) ==
              file_bytes(assets_dir() / material.file, false));
    }
    for (const ProjectTexture& texture : kTextures) {
        INFO(texture.file);
        CHECK(manager.database.resolve_path(texture.file) == texture.id);
    }
}

TEST_CASE("The vegetation models import with the parts the plant types draw",
          "[vegetation][vegetation-scene][assets]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());
    for (const ProjectModel& model : kModels) {
        INFO(model.file);
        CHECK(manager.database.resolve_path(model.file) == model.id);
    }
    // The tree (2 million triangles) is left to the live run; the other models are imported and
    // every part's first index is the start of one of the model's sub-meshes.
    for (const Model model : {kFern, kDandelion, kShrub, kFir}) {
        INFO(kModels[model].file);
        REQUIRE(manager.resolve(kModels[model].id).status == ResolveStatus::Loaded);
        const aurore::assets::MeshAsset* mesh = manager.find(kModels[model].id);
        REQUIRE(mesh != nullptr);
        for (const TypeSpec& spec : type_specs()) {
            if (spec.model != model) {
                continue;
            }
            for (const PartSpec& part : spec.parts) {
                INFO(spec.name << " part at " << part.first_index);
                CHECK(std::ranges::any_of(mesh->sub_meshes, [&](const auto& sub_mesh) {
                    return sub_mesh.first_index == part.first_index;
                }));
            }
        }
    }
}

TEST_CASE("In Play the vegetation scene's trees collide and the other plants do not",
          "[vegetation][vegetation-scene][character]") {
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(vegetation_scene_path()));
    Registry& registry = scene->registry();
    const auto tiles = aurore::world::tree_trunk_tiles(registry);
    std::size_t trunks = 0;
    for (const auto& tile : tiles) {
        trunks += tile.trunks.size();
    }
    std::size_t trees = 0;
    const Vegetation& vegetation =
        registry.get<Vegetation>(aurore::world::choose_vegetation(registry).entity);
    for (const PlantInstance& instance : vegetation.instances) {
        trees += vegetation.plant_types[instance.plant_type].tree ? 1U : 0U;
    }
    CHECK(trunks == trees);
    CHECK(trunks < vegetation.instances.size() / 10);

    SelectionState selection;
    PlaySession session;
    const aurore::editor::PlayStartResult started = session.play(scene, selection, no_prepare);
    REQUIRE(started.status == PlayStartStatus::Started);
    const StopOnExit stop(session, scene, selection);
    // The terrain, the player's capsule is a character (not a body), and one body per tile of
    // trunks.
    CHECK(started.bodies == tiles.size() + 1);
}
