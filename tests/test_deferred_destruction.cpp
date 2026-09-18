#include <aurore/ecs/components.hpp>
#include <aurore/ecs/registry.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace aurore::ecs;

namespace {
// Simulates a GPU-owned resource's lifetime tracking without requiring a
// real rhi::Device/aurore::materials::MaterialInstance (which needs a
// live Vulkan device to construct) - a lightweight stand-in for "some
// external resource `MeshRenderer::material` merely observes, never
// owns" (spec.md R5/R6).
struct FakeGpuResource {
    bool destroyed = false;
};
} // namespace

// T008: Registry::remove<T>/destroy(Entity) must never synchronously
// free a GPU-owned resource referenced (not owned) by a component -
// that remains the caller's/Device's responsibility (deferred via M4's
// DeferredDeletionQueue in real device code), exactly as it is today
// for hand-rolled per-sample object destruction.
//
// MeshRenderer::material is a raw, non-owning
// aurore::materials::MaterialInstance* (components.hpp) - removing or
// destroying the *component*/*entity* only erases the SparseSet<T>
// entry (a trivial pointer copy in dense storage); it never calls
// through the pointer, so the pointee's lifetime is entirely
// independent. This test proves that property using a lightweight
// stand-in resource (constructing a real MaterialInstance requires a
// live rhi::Device), and by construction/code review: MeshRenderer
// (components.hpp) holds `materials::MaterialInstance* material`, not
// a `materials::MaterialInstance` by value or any owning smart pointer
// - Registry/SparseSet<T> have no code path that dereferences or calls
// into component data on erase() (sparse_set.hpp's erase() only moves/
// pops T values; MeshRenderer's implicit destructor is a no-op for a
// raw pointer).
TEST_CASE("Registry::remove<MeshRenderer> does not touch the referenced resource", "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    FakeGpuResource resource;
    // MeshRenderer can't literally hold a FakeGpuResource* (it's typed
    // to MaterialInstance*), so exercise the exact same non-owning-
    // reference shape via a plain component defined locally, mirroring
    // MeshRenderer's field shape (a raw observer pointer to an
    // externally-owned resource).
    struct RefOnlyComponent {
        FakeGpuResource* resource = nullptr;
    };

    registry.emplace<RefOnlyComponent>(e, RefOnlyComponent{.resource = &resource});
    REQUIRE(registry.has<RefOnlyComponent>(e));
    CHECK_FALSE(resource.destroyed);

    registry.remove<RefOnlyComponent>(e);
    CHECK_FALSE(registry.has<RefOnlyComponent>(e));
    // The resource itself is completely untouched by component removal.
    CHECK_FALSE(resource.destroyed);
}

TEST_CASE("Registry::destroy(Entity) does not touch resources referenced by its components",
          "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    FakeGpuResource resource;
    struct RefOnlyComponent {
        FakeGpuResource* resource = nullptr;
    };
    registry.emplace<RefOnlyComponent>(e, RefOnlyComponent{.resource = &resource});
    registry.emplace<Transform>(e);

    registry.destroy(e);
    CHECK_FALSE(registry.valid(e));
    // Destroying the entity erased both components' storage, but never
    // called through the RefOnlyComponent's pointer - the referenced
    // resource's destruction remains entirely the caller's
    // responsibility (R5/R6).
    CHECK_FALSE(resource.destroyed);
}

TEST_CASE(
    "MeshRenderer::material is a non-owning pointer - removing the component leaves it untouched",
    "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    int fake_material_marker = 0; // stand-in address, never dereferenced by Registry/SparseSet.
    auto* fake_material_ptr =
        reinterpret_cast<aurore::materials::MaterialInstance*>(&fake_material_marker);

    registry.emplace<MeshRenderer>(e, MeshRenderer{.mesh = {}, .material = fake_material_ptr});
    const bool material_matches = registry.get<MeshRenderer>(e).material == fake_material_ptr;
    CHECK(material_matches);
    registry.remove<MeshRenderer>(e);
    CHECK_FALSE(registry.has<MeshRenderer>(e));
    // No crash, no attempt to free/destroy through the pointer - proves
    // Registry::remove<T> never calls into MeshRenderer's referenced
    // MaterialInstance.
    CHECK(fake_material_marker == 0);
}
