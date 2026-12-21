// Links and runs every portable port of the repository manifest.

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_version.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <enkiTS/TaskScheduler.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <memory>
#include <mikktspace.h>
#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "probe.hpp"

// ImGuizmo.h uses imgui.h without including it.
// clang-format off
#include <imgui.h>
#include <ImGuizmo.h>
// clang-format on

// Vendor implementation files, compiled here only to prove them; not under our warnings.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <tiny_gltf.h>
#pragma clang diagnostic pop

namespace probe {
namespace {

constexpr JPH::ObjectLayer kStatic = 0;
constexpr JPH::ObjectLayer kMoving = 1;

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override {
        return 2;
    }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(layer));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override {
        return "probe";
    }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer object, JPH::BroadPhaseLayer layer) const override {
        return object == kMoving || layer == JPH::BroadPhaseLayer(kMoving);
    }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return a == kMoving || b == kMoving;
    }
};

// Drops a unit box from 5 m on a floor whose top is at 0; returns its height after 3 s.
float drop_box() {
    const BroadPhaseLayers layers;
    const ObjectVsBroadPhase object_vs_layer;
    const ObjectPairs pairs;
    JPH::PhysicsSystem world;
    world.Init(16, 0, 16, 16, layers, object_vs_layer, pairs);
    auto& bodies = world.GetBodyInterface();
    const JPH::BodyCreationSettings floor(new JPH::BoxShape(JPH::Vec3(5.0F, 0.5F, 5.0F)),
                                          JPH::RVec3(0, -0.5F, 0), JPH::Quat::sIdentity(),
                                          JPH::EMotionType::Static, kStatic);
    const JPH::BodyCreationSettings box(new JPH::BoxShape(JPH::Vec3::sReplicate(0.5F)),
                                        JPH::RVec3(0, 5, 0), JPH::Quat::sIdentity(),
                                        JPH::EMotionType::Dynamic, kMoving);
    const JPH::BodyID floor_id = bodies.CreateAndAddBody(floor, JPH::EActivation::DontActivate);
    const JPH::BodyID box_id = bodies.CreateAndAddBody(box, JPH::EActivation::Activate);
    require(!floor_id.IsInvalid() && !box_id.IsInvalid(), "Jolt creates bodies");

    JPH::TempAllocatorImpl scratch(4 * 1024 * 1024);
    JPH::JobSystemThreadPool jobs(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 3);
    for (int tick = 0; tick < 180; ++tick) {
        require(world.Update(1.0F / 60.0F, 1, &scratch, &jobs) == JPH::EPhysicsUpdateError::None,
                "Jolt step");
    }
    const auto height = static_cast<float>(bodies.GetCenterOfMassPosition(box_id).GetY());
    for (const JPH::BodyID id : {box_id, floor_id}) {
        bodies.RemoveBody(id);
        bodies.DestroyBody(id);
    }
    return height;
}

} // namespace

void jobs() {
    enki::TaskScheduler scheduler;
    enki::TaskSchedulerConfig config;
    config.numTaskThreadsToCreate = std::max(2U, std::thread::hardware_concurrency()) - 1;
    scheduler.Initialize(config);

    constexpr std::uint32_t kCount = 100'000;
    std::vector<std::uint32_t> visits(kCount, 0);
    std::atomic<std::uint64_t> sum = 0;
    enki::TaskSet outer(kCount, [&](enki::TaskSetPartition range, std::uint32_t) {
        std::uint64_t local = 0;
        for (auto i = range.start; i < range.end; ++i) {
            ++visits[i];
            local += i;
        }
        // A nested task and wait from a worker, as the engine pool does.
        enki::TaskSet inner(1, [&](enki::TaskSetPartition, std::uint32_t) { sum += local; });
        scheduler.AddTaskSetToPipe(&inner);
        scheduler.WaitforTask(&inner);
    });
    scheduler.AddTaskSetToPipe(&outer);
    scheduler.WaitforTask(&outer);

    const auto main_thread = std::this_thread::get_id();
    std::thread::id ran_on;
    enki::LambdaPinnedTask pinned([&] { ran_on = std::this_thread::get_id(); });
    scheduler.AddPinnedTask(&pinned);
    scheduler.RunPinnedTasks();
    scheduler.WaitforTask(&pinned);
    scheduler.WaitforAllAndShutdown();

    require(std::ranges::all_of(visits, [](std::uint32_t v) { return v == 1; }),
            "enkiTS visits each index once");
    require(sum == std::uint64_t{kCount} * (kCount - 1) / 2, "enkiTS nested tasks");
    require(ran_on == main_thread, "enkiTS pins a task to the main thread");
}

void physics() {
    JPH::RegisterDefaultAllocator();
    JPH::Factory factory;
    JPH::Factory::sInstance = &factory;
    JPH::RegisterTypes();
    const float height = drop_box();
    JPH::UnregisterTypes();
    JPH::Factory::sInstance = nullptr;
    require(std::abs(height - 0.5F) < 0.05F, std::format("Jolt box rests at {}", height));
}

void libraries() {
    require(SDL_GetVersion() == SDL_VERSION, "SDL3 headers match the library");
    require(SDL_Init(0), "SDL3 initialises");
    SDL_Quit();

    IMGUI_CHECKVERSION();
    ImGuiContext* context = ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable; // Only in the docking branch.
    ImGuizmo::SetImGuiContext(context);
    ImGui::DestroyContext(context);

    const auto translated =
        glm::translate(glm::mat4(1.0F), {1.0F, 2.0F, 3.0F}) * glm::vec4(0, 0, 0, 1);
    require(translated == glm::vec4(1, 2, 3, 1), "glm");
    require(nlohmann::json::parse(R"({"a":[1,2]})").at("a").at(1) == 2, "nlohmann-json");

    std::ostringstream log;
    spdlog::logger logger("probe", std::make_shared<spdlog::sinks::ostream_sink_st>(log));
    logger.info("value {}", 42);
    require(log.str().contains("value 42"), "spdlog");

    SMikkTSpaceInterface callbacks{};
    callbacks.m_getNumFaces = [](const SMikkTSpaceContext*) { return 0; };
    SMikkTSpaceContext tangents{};
    tangents.m_pInterface = &callbacks;
    static_cast<void>(genTangSpaceDefault(&tangents)); // An empty mesh: links and runs only.

    const std::array<unsigned char, 4> pixel{10, 20, 30, 255};
    int size = 0;
    const std::unique_ptr<unsigned char, void (*)(void*)> png(
        stbi_write_png_to_mem(pixel.data(), 4, 1, 1, 4, &size), std::free);
    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<unsigned char, void (*)(void*)> decoded(
        stbi_load_from_memory(png.get(), size, &width, &height, &channels, 4), stbi_image_free);
    require(decoded && width == 1 && height == 1 &&
                std::equal(pixel.begin(), pixel.end(), decoded.get()),
            "stb PNG round trip");

    tinygltf::TinyGLTF loader;
    tinygltf::Model model;
    std::string error;
    std::string warning;
    const std::string gltf = R"({"asset":{"version":"2.0"},"nodes":[{"name":"probe"}]})";
    require(loader.LoadASCIIFromString(&model, &error, &warning, gltf.data(),
                                       static_cast<unsigned>(gltf.size()), "") &&
                model.nodes.size() == 1,
            "tinygltf");
}

} // namespace probe
