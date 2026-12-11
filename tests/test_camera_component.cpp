// The Play camera component (0032:T001a, ADR-0029 section 1): its optional "Camera" scene entry
// (exact round trip, tolerant loading with one warning, a whole-scene save/load) and the
// eligibility rule the camera system and the Inspector share (scene::classify_camera,
// scene::choose_play_camera).

#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/scene/camera_eligibility.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/scene.hpp>

#include <algorithm>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>
#include <sstream>
#include <string>
#include <vector>

using aurore::ecs::Camera;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Registry;
using aurore::ecs::Transform;
using aurore::scene::CameraIneligibility;
using aurore::scene::component_registry;
using aurore::scene::ComponentTypeEntry;
using aurore::scene::Scene;

namespace {

const ComponentTypeEntry& camera_entry() {
    const auto& registry = component_registry();
    const auto found = std::ranges::find_if(
        registry, [](const ComponentTypeEntry& entry) { return entry.name == "Camera"; });
    REQUIRE(found != registry.end());
    return *found;
}

bool loads(const nlohmann::json& value, Camera* out = nullptr) {
    Registry registry;
    const Entity e = registry.create();
    camera_entry().load(registry, e, value);
    if (!registry.has<Camera>(e)) {
        return false;
    }
    if (out != nullptr) {
        *out = registry.get<Camera>(e);
    }
    return true;
}

bool same_bits(const Camera& a, const Camera& b) {
    const auto bits = [](const Camera& c) {
        return std::vector<std::uint32_t>{
            std::bit_cast<std::uint32_t>(c.fov_degrees),
            std::bit_cast<std::uint32_t>(c.near_plane),
            std::bit_cast<std::uint32_t>(c.far_plane),
            std::bit_cast<std::uint32_t>(c.distance),
            std::bit_cast<std::uint32_t>(c.pivot_height),
            std::bit_cast<std::uint32_t>(c.min_pitch_degrees),
            std::bit_cast<std::uint32_t>(c.max_pitch_degrees),
            std::bit_cast<std::uint32_t>(c.sensitivity),
            std::bit_cast<std::uint32_t>(c.follow_damping),
            std::bit_cast<std::uint32_t>(c.collision_radius),
        };
    };
    return bits(a) == bits(b);
}

// Captures what the "Scene" logger writes while it lives.
class SceneLogCapture {
public:
    SceneLogCapture()
        : logger_(aurore::core::Log::category("Scene")),
          sink_(std::make_shared<spdlog::sinks::ostream_sink_mt>(stream_, true)) {
        logger_->sinks().push_back(sink_);
    }
    ~SceneLogCapture() {
        std::erase(logger_->sinks(), sink_);
    }
    SceneLogCapture(const SceneLogCapture&) = delete;
    SceneLogCapture& operator=(const SceneLogCapture&) = delete;
    SceneLogCapture(SceneLogCapture&&) = delete;
    SceneLogCapture& operator=(SceneLogCapture&&) = delete;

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

std::filesystem::path temp_scene_path(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("aurore_camera_test_" + name + ".json");
}

} // namespace

TEST_CASE("The Camera component's defaults are ADR-0029's and valid", "[scene][camera]") {
    const Camera camera{};
    CHECK(camera.fov_degrees == 60.0F);
    CHECK(camera.near_plane == 0.1F);
    CHECK(camera.far_plane == 200.0F);
    CHECK(camera.distance == 4.0F);
    CHECK(camera.pivot_height == 1.6F);
    CHECK(camera.min_pitch_degrees == -60.0F);
    CHECK(camera.max_pitch_degrees == 70.0F);
    CHECK(camera.sensitivity == 0.0025F);
    CHECK(camera.follow_damping == 0.1F);
    CHECK(camera.collision_radius == 0.2F);
    CHECK(aurore::scene::valid_camera(camera));
}

TEST_CASE("component_registry's Camera entry follows the character's and round-trips every value "
          "bit for bit",
          "[scene][camera]") {
    REQUIRE(component_registry().size() == 11);
    CHECK(component_registry()[8].name == "Camera");

    const std::vector<Camera> originals = {
        Camera{},
        Camera{.fov_degrees = 10.0F,
               .near_plane = 1.0F / 3.0F,
               .far_plane = 0.3333334F,
               .distance = 0.5F,
               .pivot_height = 0.0F,
               .min_pitch_degrees = -89.0F,
               .max_pitch_degrees = 89.0F,
               .sensitivity = 0.05F,
               .follow_damping = 0.0F,
               .collision_radius = 1.0F},
        Camera{.fov_degrees = 170.0F,
               .near_plane = 0.0123456F,
               .far_plane = 9999.123F,
               .distance = 20.0F,
               .pivot_height = 5.0F,
               .min_pitch_degrees = 12.345678F,
               .max_pitch_degrees = 12.345679F,
               .sensitivity = 1e-7F,
               .follow_damping = 2.0F,
               .collision_radius = 1e-6F},
    };
    for (const Camera& original : originals) {
        REQUIRE(aurore::scene::valid_camera(original));
        Registry registry;
        const Entity e = registry.create();
        registry.emplace<Camera>(e, original);
        REQUIRE(camera_entry().has(registry, e));
        const std::string text = camera_entry().save(registry, e).dump();
        Camera loaded{};
        REQUIRE(loads(nlohmann::json::parse(text), &loaded));
        CHECK(same_bits(loaded, original));
    }

    // Exactly the ten documented keys: no runtime camera state is ever written.
    Registry registry;
    const Entity e = registry.create();
    registry.emplace<Camera>(e);
    const nlohmann::json saved = camera_entry().save(registry, e);
    REQUIRE(saved.is_object());
    CHECK(saved.size() == 10);
    for (const char* key :
         {"fov_degrees", "near", "far", "distance", "pivot_height", "min_pitch_degrees",
          "max_pitch_degrees", "sensitivity", "follow_damping", "collision_radius"}) {
        INFO(key);
        CHECK(saved.contains(key));
    }
}

TEST_CASE("A Camera entry takes the defaults for absent keys and ignores unknown ones",
          "[scene][camera]") {
    Camera camera{.fov_degrees = 99.0F, .distance = 9.0F};
    REQUIRE(loads(nlohmann::json::object(), &camera));
    CHECK(camera == Camera{});
    REQUIRE(loads(nlohmann::json{{"distance", 6}, {"yaw", 1.5}, {"future", {1, 2}}}, &camera));
    CHECK(camera.distance == 6.0F);
    CHECK(camera.fov_degrees == Camera{}.fov_degrees);
    CHECK(camera.collision_radius == Camera{}.collision_radius);
    // A given value is checked against the defaults of the absent ones.
    CHECK(loads(nlohmann::json{{"near", 199.9}}));
    CHECK_FALSE(loads(nlohmann::json{{"near", 200}}));
    CHECK(loads(nlohmann::json{{"min_pitch_degrees", 69.5}}));
    CHECK_FALSE(loads(nlohmann::json{{"min_pitch_degrees", 70}}));
    CHECK_FALSE(loads(nlohmann::json{{"max_pitch_degrees", -60}}));
}

TEST_CASE("A Camera entry with an unusable value loads no component, warns once and never throws",
          "[scene][camera]") {
    const double inf = std::numeric_limits<double>::infinity();
    const std::vector<nlohmann::json> hostile = {
        nlohmann::json::array(),
        nlohmann::json("camera"),
        nlohmann::json(nullptr),
        nlohmann::json{{"fov_degrees", "60"}},
        nlohmann::json{{"fov_degrees", 9.9}},
        nlohmann::json{{"fov_degrees", 170.1}},
        nlohmann::json{{"near", 0}},
        nlohmann::json{{"near", -0.1}},
        nlohmann::json{{"far", 0.1}},
        nlohmann::json{{"far", inf}},
        nlohmann::json{{"far", 1e300}},
        nlohmann::json{{"distance", 0.49}},
        nlohmann::json{{"distance", 20.01}},
        nlohmann::json{{"pivot_height", -0.01}},
        nlohmann::json{{"pivot_height", 5.01}},
        nlohmann::json{{"min_pitch_degrees", -89.01}},
        nlohmann::json{{"max_pitch_degrees", 89.01}},
        nlohmann::json{{"min_pitch_degrees", 10}, {"max_pitch_degrees", 10}},
        nlohmann::json{{"sensitivity", 0}},
        nlohmann::json{{"sensitivity", 0.0501}},
        nlohmann::json{{"follow_damping", -0.01}},
        nlohmann::json{{"follow_damping", 2.01}},
        nlohmann::json{{"collision_radius", 0}},
        nlohmann::json{{"collision_radius", 1.01}},
        nlohmann::json{{"collision_radius", true}},
        nlohmann::json{{"distance", {4}}},
    };
    for (const nlohmann::json& value : hostile) {
        INFO(value.dump());
        CHECK_FALSE(aurore::ecs::camera_from_json(value).has_value());
        const SceneLogCapture log;
        bool loaded = true;
        CHECK_NOTHROW(loaded = loads(value));
        CHECK_FALSE(loaded);
        CHECK(log.count("Ignoring unusable Camera") == 1);
    }
}

TEST_CASE("A scene with cameras saves and loads them, and a bad entry drops only that camera",
          "[scene][camera]") {
    const std::filesystem::path path = temp_scene_path("round_trip");
    const Camera tuned{.fov_degrees = 75.0F, .distance = 6.5F, .follow_damping = 0.0F};
    {
        Scene scene;
        auto& registry = scene.registry();
        const Entity player = registry.create();
        registry.emplace<Transform>(player);
        registry.emplace<Camera>(player, tuned);
        const Entity other = registry.create();
        registry.emplace<Transform>(other, Transform{.position = {1.0F, 2.0F, 3.0F}});
        registry.emplace<Camera>(other);
        scene.save(path);
    }
    {
        Scene loaded;
        loaded.load(path);
        std::vector<Camera> cameras;
        auto& registry = loaded.registry();
        for (const std::uint32_t index : registry.pool_for<Camera>().entities()) {
            cameras.push_back(registry.get<Camera>(
                Entity{.index = index, .generation = registry.generation_of(index)}));
        }
        REQUIRE(cameras.size() == 2);
        CHECK(std::ranges::count(cameras, tuned) == 1);
        CHECK(std::ranges::count(cameras, Camera{}) == 1);
    }

    // Corrupt one camera in the file: that entity loads without it, the rest is unchanged.
    nlohmann::json document;
    {
        std::ifstream in(path);
        in >> document;
    }
    std::size_t corrupted = 0;
    for (auto& entity : document["entities"]) {
        if (entity.contains("components") && entity["components"].contains("Camera") &&
            corrupted == 0) {
            entity["components"]["Camera"]["distance"] = -1;
            ++corrupted;
        }
    }
    REQUIRE(corrupted == 1);
    {
        std::ofstream out(path);
        out << document.dump(2);
    }
    {
        const SceneLogCapture log;
        Scene loaded;
        loaded.load(path);
        CHECK(log.count("Ignoring unusable Camera") == 1);
        CHECK(loaded.registry().pool_for<Camera>().entities().size() == 1);
        CHECK(loaded.registry().pool_for<Transform>().entities().size() == 2);
    }
    std::filesystem::remove(path);
}

TEST_CASE("classify_camera accepts a valid camera on a root entity and names each failure",
          "[scene][camera]") {
    Scene scene;
    auto& registry = scene.registry();
    const Entity plain = registry.create();
    CHECK(aurore::scene::classify_camera(registry, plain).error() ==
          CameraIneligibility::MissingCamera);

    // No Transform is required: the follow camera is placed by the character, not by the entity.
    const Entity root = registry.create();
    registry.emplace<Camera>(root);
    const auto classified = aurore::scene::classify_camera(registry, root);
    REQUIRE(classified.has_value());
    CHECK(*classified == &registry.get<Camera>(root));

    const Entity parent = registry.create();
    registry.emplace<Transform>(parent);
    const Entity child = registry.create();
    registry.emplace<Transform>(child);
    registry.emplace<Camera>(child);
    scene.set_parent(child, parent);
    CHECK(aurore::scene::classify_camera(registry, child).error() ==
          CameraIneligibility::HasParent);
    scene.clear_parent(child);
    CHECK(aurore::scene::classify_camera(registry, child).has_value());

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<Camera> invalid = {
        Camera{.fov_degrees = nan},
        Camera{.fov_degrees = 9.0F},
        Camera{.near_plane = 0.0F},
        Camera{.far_plane = 0.1F},
        Camera{.distance = 0.4F},
        Camera{.distance = 21.0F},
        Camera{.pivot_height = -1.0F},
        Camera{.min_pitch_degrees = -90.0F},
        Camera{.max_pitch_degrees = 90.0F},
        Camera{.min_pitch_degrees = 70.0F},
        Camera{.sensitivity = 0.0F},
        Camera{.sensitivity = 0.06F},
        Camera{.follow_damping = -0.1F},
        Camera{.follow_damping = 2.5F},
        Camera{.collision_radius = 0.0F},
        Camera{.collision_radius = 1.5F},
        Camera{.collision_radius = std::numeric_limits<float>::infinity()},
    };
    for (const Camera& camera : invalid) {
        registry.get<Camera>(root) = camera;
        CHECK_FALSE(aurore::scene::valid_camera(camera));
        CHECK(aurore::scene::classify_camera(registry, root).error() ==
              CameraIneligibility::InvalidCamera);
    }
    for (const CameraIneligibility reason :
         {CameraIneligibility::MissingCamera, CameraIneligibility::HasParent,
          CameraIneligibility::InvalidCamera}) {
        CHECK_FALSE(aurore::scene::camera_ineligibility_message(reason).empty());
    }
}

TEST_CASE("choose_play_camera takes the first eligible camera by entity index and lists the rest",
          "[scene][camera]") {
    Scene scene;
    auto& registry = scene.registry();
    {
        const auto none = aurore::scene::choose_play_camera(registry);
        CHECK(none.chosen == kNullEntity);
        CHECK(none.ignored.empty());
    }

    const Entity e0 = registry.create(); // no camera
    const Entity e1 = registry.create(); // invalid
    const Entity e2 = registry.create(); // child
    const Entity e3 = registry.create(); // eligible: chosen
    const Entity e4 = registry.create(); // eligible: ignored
    registry.emplace<Transform>(e0);
    registry.emplace<Transform>(e2);
    // Inserted out of index order: the choice does not depend on insertion order.
    registry.emplace<Camera>(e4);
    registry.emplace<Camera>(e3, Camera{.distance = 3.0F});
    registry.emplace<Camera>(e2);
    registry.emplace<Camera>(e1, Camera{.near_plane = -1.0F});
    scene.set_parent(e2, e0);

    const Camera before_e3 = registry.get<Camera>(e3);
    const auto choice = aurore::scene::choose_play_camera(registry);
    CHECK(choice.chosen == e3);
    REQUIRE(choice.ignored.size() == 3);
    CHECK(choice.ignored[0].entity == e1);
    CHECK(choice.ignored[0].reason == CameraIneligibility::InvalidCamera);
    CHECK(choice.ignored[1].entity == e2);
    CHECK(choice.ignored[1].reason == CameraIneligibility::HasParent);
    CHECK(choice.ignored[2].entity == e4);
    CHECK_FALSE(choice.ignored[2].reason.has_value());
    CHECK(registry.get<Camera>(e3) == before_e3); // read only

    // The chosen camera's removal hands Play to the next eligible one.
    registry.remove<Camera>(e3);
    CHECK(aurore::scene::choose_play_camera(registry).chosen == e4);
    registry.destroy(e4);
    const auto last = aurore::scene::choose_play_camera(registry);
    CHECK(last.chosen == kNullEntity);
    CHECK(last.ignored.size() == 2);
}
