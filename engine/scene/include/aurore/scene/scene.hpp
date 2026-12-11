#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene/environment_settings.hpp>
#include <aurore/scene/fog_settings.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/sky_settings.hpp>
#include <aurore/scene/wind_settings.hpp>

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

namespace aurore::scene {

// Scene: owns exactly one ecs::Registry (M11, spec 0011 R3/Question 6)
// and is the sole mutator of the Parent/Children hierarchy invariant
// (R1) - callers never touch Parent/Children directly.
class Scene {
public:
    [[nodiscard]] ecs::Registry& registry() noexcept {
        return registry_;
    }
    [[nodiscard]] const ecs::Registry& registry() const noexcept {
        return registry_;
    }

    // Attaches `child` under `parent`, maintaining both the child's
    // Parent component and the parent's Children list. If `child` was
    // already parented elsewhere, it is first removed from its old
    // parent's Children list (re-parenting is supported, not just
    // initial attachment).
    void set_parent(ecs::Entity child, ecs::Entity parent) {
        assert(registry_.valid(child) && "Scene::set_parent: invalid child entity");
        assert(registry_.valid(parent) && "Scene::set_parent: invalid parent entity");
        assert(child != parent && "Scene::set_parent: an entity cannot be its own parent");

        if (registry_.has<Parent>(child)) {
            remove_from_parents_children(child, registry_.get<Parent>(child).parent);
        }

        registry_.emplace<Parent>(child, Parent{.parent = parent});

        if (!registry_.has<Children>(parent)) {
            registry_.emplace<Children>(parent);
        }
        registry_.get<Children>(parent).children.push_back(child);
    }

    // Detaches `child` from its current parent (if any), making it a
    // root entity. No-op if `child` has no Parent.
    void clear_parent(ecs::Entity child) {
        assert(registry_.valid(child) && "Scene::clear_parent: invalid child entity");

        if (!registry_.has<Parent>(child)) {
            return;
        }

        remove_from_parents_children(child, registry_.get<Parent>(child).parent);
        registry_.remove<Parent>(child);
    }

    // The scene's environment (ADR-0023 section 6): at most one, not an entity. Saved as the
    // optional root key `environment`; load replaces it (absent key: none), a malformed value
    // logs one warning and leaves none. An asset that does not resolve is kept as data.
    [[nodiscard]] const std::optional<EnvironmentSettings>& environment() const noexcept {
        return environment_;
    }
    void set_environment(const std::optional<EnvironmentSettings>& environment) noexcept {
        environment_ = environment;
    }

    // The scene's manual exposure (ADR-0033 sections 5 and 6): always present, saved as the root
    // key `exposure`; load replaces it (absent key or a malformed value, with one warning: the
    // default EV100 of 15).
    [[nodiscard]] const ExposureSettings& exposure() const noexcept {
        return exposure_;
    }
    void set_exposure(const ExposureSettings& exposure) noexcept {
        exposure_ = exposure;
    }

    // The scene's computed sky (ADR-0033 section 6): at most one, not an entity, its presence turns
    // the sky on. Saved as the optional root key `sky`; load replaces it (absent key: none), a
    // malformed value logs one warning and leaves none.
    [[nodiscard]] const std::optional<SkySettings>& sky() const noexcept {
        return sky_;
    }
    void set_sky(const std::optional<SkySettings>& sky) noexcept {
        sky_ = sky;
    }

    // The scene's volumetric height fog (ADR-0034 sections 3 and 7): at most one, not an entity,
    // its presence turns the fog on. Saved as the optional root key `fog`; load replaces it (absent
    // key: none), a malformed value logs one warning and leaves none, as the sky.
    [[nodiscard]] const std::optional<FogSettings>& fog() const noexcept {
        return fog_;
    }
    void set_fog(const std::optional<FogSettings>& fog) noexcept {
        fog_ = fog;
    }

    // The scene's wind (ADR-0037 section 5): always present, saved as the root key `wind`; load
    // replaces it (absent key or a malformed value, with one warning: the default). The fog's noise
    // drifts with its velocity and the plants bend in it.
    [[nodiscard]] const WindSettings& wind() const noexcept {
        return wind_;
    }
    void set_wind(const WindSettings& wind) noexcept {
        wind_ = wind;
    }

    // Save/load a scene to/from a JSON file (T006, spec 0011 R3/R5/R6). Save writes format
    // version 5 (scene_migration.hpp), each terrain's sidecar data files (ADR-0035 section 5) and
    // the vegetation's `.veg` file (ADR-0037 section 7) beside it; load reads versions 1 to 5,
    // migrating older versions in memory (ADR-0033 section 6, ADR-0034 section 7, ADR-0035
    // section 5, ADR-0037 section 7), and refuses any other version. A second Vegetation, or one
    // whose `.veg` file is missing or malformed, is dropped with one warning.
    // save() is non-const: enumerating entities via ecs::View requires
    // a non-const Registry& (M10's View<Ts...> has no const overload,
    // and this milestone must not add new public API to engine/ecs -
    // spec.md's acceptance criteria).
    void save(const std::filesystem::path& path);
    void load(const std::filesystem::path& path);

private:
    // Removes `child` from `parent`'s Children list, if `parent` is
    // still valid and has a Children component. Tolerates a stale/
    // already-destroyed parent gracefully (no-op) rather than
    // asserting, since clear_parent/set_parent's re-parenting path can
    // legitimately be called after the old parent itself was destroyed
    // elsewhere.
    void remove_from_parents_children(ecs::Entity child, ecs::Entity parent) {
        if (!registry_.valid(parent) || !registry_.has<Children>(parent)) {
            return;
        }
        auto& siblings = registry_.get<Children>(parent).children;
        std::erase(siblings, child);
    }

    ecs::Registry registry_;
    std::optional<EnvironmentSettings> environment_;
    ExposureSettings exposure_;
    std::optional<SkySettings> sky_;
    std::optional<FogSettings> fog_;
    WindSettings wind_;
};

} // namespace aurore::scene
