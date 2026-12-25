#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <string>

#include "../editor/automation_commands.hpp"
#include "../editor/command_registry.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/selection_state.hpp"

namespace {

namespace ecs = aurore::ecs;
namespace world = aurore::world;
namespace editor = aurore::editor;
namespace scene_io = aurore::scene_io;
using editor::CommandResult;
using editor::CommandStatus;
using nlohmann::json;

constexpr ecs::EntityGuid kId{0xabc};
const json kArgs = {{"guid", "0000000000000abc"}};

struct Session {
    scene_io::Scene scene;
    editor::EditHistory history;
    ecs::Entity entity = scene.registry().create(kId);

    Session() {
        scene.registry().emplace<world::Transform>(entity);
        scene.registry().emplace<ecs::Name>(entity, ecs::Name{.value = "Lamp"});
    }
};

struct Fixture {
    Session authored;
    Session* active = &authored;
    editor::SelectionState selection;
    editor::OrbitCameraState orbit;
    editor::CommandRegistry commands;
    bool busy = false;
    bool fit = true;
    ecs::Entity framed = ecs::kNullEntity;

    Fixture() {
        editor::register_automation_commands(
            commands, [this]() -> scene_io::Scene& { return active->scene; },
            [this]() -> editor::EditHistory& { return active->history; }, selection, orbit,
            [this] {
                framed = selection.selected(active->scene.registry());
                return fit ? CommandResult::success() : CommandResult::refused("Cannot frame");
            },
            [this] { return busy; }, [this] { return active != &authored; });
    }
};

} // namespace

TEST_CASE("Automation queries and deletes by GUID in the active scene and history",
          "[editor][commands][automation]") {
    Fixture fixture;
    Session runtime;
    fixture.active = &runtime;
    auto& registry = runtime.scene.registry();
    registry.get<ecs::Name>(runtime.entity).value = "Runtime";
    fixture.selection.select(registry, runtime.entity);
    const auto list = fixture.commands.run("entity.query");
    REQUIRE(list.ok());
    CHECK(list.data.at("entities") ==
          json::array({{{"guid", "0000000000000abc"}, {"name", "Runtime"}, {"selected", true}}}));
    const auto child = registry.create();
    registry.emplace<world::Transform>(child);
    runtime.scene.set_parent(child, runtime.entity);
    REQUIRE(fixture.commands.run("entity.delete", kArgs).ok());
    CHECK(fixture.selection.selected(registry) == ecs::kNullEntity);
    CHECK(registry.find(kId) == ecs::kNullEntity);
    CHECK_FALSE(registry.has<world::Parent>(child));
    CHECK(runtime.history.undo_count() == 1);
    CHECK(fixture.authored.history.undo_count() == 0);
    CHECK(fixture.authored.scene.registry().valid(fixture.authored.entity));
    CHECK(fixture.commands.run("entity.delete", kArgs).status == CommandStatus::InvalidArguments);
    REQUIRE(runtime.history.undo(runtime.scene, fixture.selection));
    REQUIRE(registry.has<world::Parent>(child));
    CHECK(registry.get<world::Parent>(child).parent == registry.find(kId));
    CHECK(registry.get<ecs::Name>(registry.find(kId)).value == "Runtime");
}

TEST_CASE("Automation respects brush and gizmo ownership and Play data restrictions",
          "[editor][commands][automation]") {
    Fixture fixture;
    fixture.busy = true;
    CHECK(fixture.commands.run("entity.query").ok());
    CHECK(fixture.commands.run("entity.delete", kArgs).status == CommandStatus::Refused);
    CHECK(fixture.commands.run("camera.frame", kArgs).status == CommandStatus::Refused);
    CHECK(fixture.commands.run("camera.set", {{"yaw", 1}}).status == CommandStatus::Refused);
    CHECK(fixture.orbit.yaw == 0.0F);
    CHECK(fixture.framed == ecs::kNullEntity);
    fixture.busy = false;
    Session runtime;
    fixture.active = &runtime;
    auto& registry = runtime.scene.registry();
    SECTION("terrain") {
        registry.emplace<world::Terrain>(runtime.entity);
    }
    SECTION("vegetation") {
        registry.emplace<world::Vegetation>(runtime.entity);
    }
    CHECK(fixture.commands.run("entity.delete", kArgs).status == CommandStatus::Refused);
    CHECK(registry.valid(runtime.entity));
    CHECK(runtime.history.undo_count() == 0);
}

TEST_CASE("Automation frames a GUID through the editor selection and restores it on refusal",
          "[editor][commands][automation]") {
    Fixture fixture;
    auto& registry = fixture.authored.scene.registry();
    const auto prior = registry.create();
    fixture.selection.select(registry, prior);
    CHECK(fixture.commands.run("camera.frame", {{"guid", "bad"}}).status ==
          CommandStatus::InvalidArguments);
    CHECK(fixture.framed == ecs::kNullEntity);
    fixture.fit = false;
    CHECK(fixture.commands.run("camera.frame", kArgs).status == CommandStatus::Refused);
    CHECK(fixture.framed == fixture.authored.entity);
    CHECK(fixture.selection.selected(registry) == prior);
    // A group too.
    fixture.selection.toggle(registry, fixture.authored.entity);
    CHECK(fixture.commands.run("camera.frame", kArgs).status == CommandStatus::Refused);
    CHECK(fixture.selection.all(registry).size() == 2);
    CHECK(fixture.commands.run("entity.query").data.at("entities").at(0).at("selected") == true);
    fixture.fit = true;
    REQUIRE(fixture.commands.run("camera.frame", kArgs).ok());
    CHECK(fixture.selection.selected(registry) == fixture.authored.entity);
}

TEST_CASE("Automation validates orbit updates before changing the camera",
          "[editor][commands][automation]") {
    Fixture fixture;
    const auto set = [&](const json& args) { return fixture.commands.run("camera.set", args); };
    const auto spec = fixture.commands.find("camera.set");
    REQUIRE(spec != nullptr);
    CHECK(editor::argument_schema(*spec).at("properties").at("target").at("type") == "array");
    REQUIRE(set({{"target", {1, 2, 3}}, {"yaw", 0}, {"pitch", 0}, {"distance", 5}}).ok());
    CHECK(fixture.orbit.position() == aurore::core::Vec3(1, 2, 8));
    REQUIRE(set({{"distance", 10}}).ok());
    CHECK(fixture.orbit.position() == aurore::core::Vec3(1, 2, 13));
    const auto reject = [&](const json& args) {
        CHECK(set(args).status == CommandStatus::InvalidArguments);
        CHECK(fixture.orbit.position() == aurore::core::Vec3(1, 2, 13));
    };
    reject(json::object());
    reject({{"target", 1}});
    reject({{"target", {1, 2}}});
    reject({{"target", {0, 1, true}}});
    reject({{"target", {1e30, 1e30, 1e30}}});
    reject({{"target", {5, 6, 7}}, {"pitch", 1.51}});
    reject({{"distance", 0.49}});
    reject({{"distance", 1001}});
    reject({{"yaw", std::numeric_limits<double>::infinity()}});
    CHECK(fixture.authored.history.undo_count() == 0);
}
