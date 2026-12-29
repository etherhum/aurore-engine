#pragma once

#include <aurore/core/error.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/cloud_settings.hpp>
#include <aurore/world/environment_settings.hpp>
#include <aurore/world/fog_settings.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/particle_settings.hpp>
#include <aurore/world/sky_settings.hpp>
#include <aurore/world/time_of_day.hpp>
#include <aurore/world/weather.hpp>
#include <aurore/world/wind_settings.hpp>

#include <expected>
#include <filesystem>
#include <optional>

namespace aurore::scene_io {

// Scene: owns exactly one ecs::Registry (M11, spec 0011 R3/Question 6)
// and delegates the world::Parent/world::Children hierarchy invariant to world
// (R1) - callers never touch world::Parent/world::Children directly.
class Scene {
public:
    [[nodiscard]] ecs::Registry& registry() noexcept {
        return registry_;
    }
    [[nodiscard]] const ecs::Registry& registry() const noexcept {
        return registry_;
    }

    // Attaches `child` under `parent`, maintaining both the child's
    // world::Parent component and the parent's world::Children list. If `child` was
    // already parented elsewhere, it is first removed from its old
    // parent's world::Children list (re-parenting is supported, not just
    // initial attachment).
    void set_parent(ecs::Entity child, ecs::Entity parent) {
        world::set_parent(registry_, child, parent);
    }

    void clear_parent(ecs::Entity child) {
        world::clear_parent(registry_, child);
    }

    // The scene's environment (ADR-0023 section 6): at most one, not an entity. Saved as the
    // optional root key `environment`; load replaces it (absent key: none), a malformed value
    // logs one warning and leaves none. An asset that does not resolve is kept as data.
    [[nodiscard]] const std::optional<world::EnvironmentSettings>& environment() const noexcept {
        return environment_;
    }
    void set_environment(const std::optional<world::EnvironmentSettings>& environment) noexcept {
        environment_ = environment;
    }

    // The scene's exposure (ADR-0033 sections 5 and 6, ADR-0059 Decision 5): always present, saved
    // as the root key `exposure`; load replaces it (absent key or a malformed value, with one
    // warning: the default EV100 of 15).
    [[nodiscard]] const world::ExposureSettings& exposure() const noexcept {
        return exposure_;
    }
    void set_exposure(const world::ExposureSettings& exposure) noexcept {
        exposure_ = exposure;
    }

    // The scene's computed sky (ADR-0033 section 6): at most one, not an entity, its presence turns
    // the sky on. Saved as the optional root key `sky`; load replaces it (absent key: none), a
    // malformed value logs one warning and leaves none.
    [[nodiscard]] const std::optional<world::SkySettings>& sky() const noexcept {
        return sky_;
    }
    void set_sky(const std::optional<world::SkySettings>& sky) noexcept {
        sky_ = sky;
    }

    // The scene's time of day (ADR-0059): its presence makes the sun follow the hour. Saved as the
    // optional root key `time_of_day` and loaded as the sky.
    [[nodiscard]] const std::optional<world::TimeOfDay>& time_of_day() const noexcept {
        return time_of_day_;
    }
    void set_time_of_day(const std::optional<world::TimeOfDay>& time) noexcept {
        time_of_day_ = time;
    }

    // The scene's volumetric height fog (ADR-0034 sections 3 and 7): at most one, not an entity,
    // its presence turns the fog on. Saved as the optional root key `fog`; load replaces it (absent
    // key: none), a malformed value logs one warning and leaves none, as the sky.
    [[nodiscard]] const std::optional<world::FogSettings>& fog() const noexcept {
        return fog_;
    }
    void set_fog(const std::optional<world::FogSettings>& fog) noexcept {
        fog_ = fog;
    }

    // The scene's wind (ADR-0037 section 5): always present, saved as the root key `wind`; load
    // replaces it (absent key or a malformed value, with one warning: the default). The fog's noise
    // drifts with its velocity and the plants bend in it.
    [[nodiscard]] const world::WindSettings& wind() const noexcept {
        return wind_;
    }
    void set_wind(const world::WindSettings& wind) noexcept {
        wind_ = wind;
    }

    // The scene's volumetric clouds (ADR-0055): their presence turns them on. Saved as the optional
    // root key `clouds`; load replaces them (absent key: none), a malformed value logs one warning
    // and leaves none, as the fog.
    [[nodiscard]] const std::optional<world::CloudSettings>& clouds() const noexcept {
        return clouds_;
    }
    void set_clouds(const std::optional<world::CloudSettings>& clouds) noexcept {
        clouds_ = clouds;
    }

    // The scene's particles (ADR-0056 Decision 7): amounts of 0 are none. Saved as the root key
    // `particles` when they are not the default; load replaces them (absent key or a malformed
    // value, with one warning: the default).
    [[nodiscard]] const world::ParticleSettings& particles() const noexcept {
        return particles_;
    }
    void set_particles(const world::ParticleSettings& particles) noexcept {
        particles_ = particles;
    }

    // The scene's weather (ADR-0055 Decision 7), which replaces the clouds, fog, wind and particles
    // above.
    // Saved as the optional root key `weather` and loaded as the clouds. It must be valid
    // (world::weather_is_valid).
    [[nodiscard]] const std::optional<world::Weather>& weather() const noexcept {
        return weather_;
    }
    void set_weather(std::optional<world::Weather> weather) noexcept {
        weather_ = std::move(weather);
    }

    // Saves the scene as JSON format version 11 with persistent GUIDs (ADR-0040) and its terrain
    // and vegetation data in content-addressed sidecars beside it (ADR-0042 Decision 5): the
    // sidecars whose bytes changed are written first, each atomically, then the scene file is
    // replaced atomically, then the sidecars only the previous scene file referenced are removed. A
    // failure at any step returns the error and leaves the previous scene and its sidecars
    // loadable.
    [[nodiscard]] std::expected<void, core::Error> save(const std::filesystem::path& path);

    // Loads a scene file into this scene, migrating versions 1 to 10 in memory (ADR-0009). A file
    // that cannot be read (Io), is not scene JSON or has a malformed entity list, id, GUID or
    // parent reference (Parse, Invalid), or has an unknown version (Unsupported) returns the error
    // and leaves this scene unchanged; GUIDs that clash with live entities are Invalid. An unusable
    // optional entry or component, a second Vegetation, or a missing or malformed sidecar is
    // dropped with one warning and the rest loads.
    [[nodiscard]] std::expected<void, core::Error> load(const std::filesystem::path& path);

private:
    ecs::Registry registry_;
    std::optional<world::EnvironmentSettings> environment_;
    world::ExposureSettings exposure_;
    std::optional<world::SkySettings> sky_;
    std::optional<world::TimeOfDay> time_of_day_;
    std::optional<world::FogSettings> fog_;
    world::WindSettings wind_;
    std::optional<world::CloudSettings> clouds_;
    world::ParticleSettings particles_;
    std::optional<world::Weather> weather_;
};

} // namespace aurore::scene_io
