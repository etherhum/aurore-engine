#include "aurore/simulation/physics_sync.hpp"

#include <aurore/ecs/registry.hpp>
#include <aurore/world/physics_eligibility.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace aurore::simulation {
PhysicsSync::PhysicsSync(ecs::Registry& registry, physics::PhysicsBackend& backend)
    : registry_(registry), backend_(backend) {}

PhysicsSync::~PhysicsSync() {
    reset();
}

std::size_t PhysicsSync::EntityHash::operator()(ecs::Entity entity) const noexcept {
    const auto identity = (static_cast<std::uint64_t>(entity.generation) << 32) | entity.index;
    return std::hash<std::uint64_t>{}(identity);
}

std::optional<PhysicsSync::Components> PhysicsSync::eligible_components(ecs::Entity entity) const {
    const auto classified = world::classify_physics_body(registry_, entity);
    if (!classified) {
        return std::nullopt;
    }
    return *classified;
}

bool PhysicsSync::same_configuration(const BodyRecord& record,
                                     const Components& components) noexcept {
    const auto& current = *components.rigid_body;
    const auto& previous = record.rigid_body;
    // Static/kinematic mass is unused and may be NaN. Compare its representation
    // so unchanged settings do not cause repeated recreation.
    if (previous.motion_type != current.motion_type ||
        std::bit_cast<std::uint32_t>(previous.mass) != std::bit_cast<std::uint32_t>(current.mass) ||
        previous.friction != current.friction || previous.restitution != current.restitution) {
        return false;
    }
    return record.collider == *components.collider;
}

PhysicsSync::BodyRecord PhysicsSync::create_body(const Components& components) {
    const auto& transform = *components.transform;
    const auto& rigid_body = *components.rigid_body;
    const auto& collider = *components.collider;
    const physics::BodyDesc desc{
        .motion_type = rigid_body.motion_type,
        .position = transform.position,
        .rotation = transform.rotation,
        .mass = rigid_body.mass,
        .friction = rigid_body.friction,
        .restitution = rigid_body.restitution,
        .shape = collider.shape,
        .shape_offset = collider.center,
    };
    return BodyRecord{
        .body = backend_.create_body(desc), .rigid_body = rigid_body, .collider = collider};
}

void PhysicsSync::add_body(ecs::Entity entity, const Components& components) {
    const auto record = create_body(components);
    try {
        bodies_.emplace(entity, record);
    } catch (...) {
        // Successful backend creation must not escape this owner's bookkeeping.
        backend_.destroy_body(record.body);
        throw;
    }
    drive_body(record, components);
}

void PhysicsSync::drive_body(const BodyRecord& record, const Components& components) {
    if (record.rigid_body.motion_type != physics::MotionType::Dynamic) {
        backend_.set_driven_transform(
            record.body, {components.transform->position, components.transform->rotation});
    }
}

void PhysicsSync::tick() {
    reconcile();
    backend_.step_one_tick();
    write_back();
}

void PhysicsSync::reconcile() {
    reconcile_terrain();
    for (auto it = bodies_.begin(); it != bodies_.end();) {
        const auto components = eligible_components(it->first);
        if (!components) {
            backend_.destroy_body(it->second.body);
            it = bodies_.erase(it);
            continue;
        }
        if (!same_configuration(it->second, *components)) {
            backend_.destroy_body(it->second.body);
            try {
                it->second = create_body(*components);
            } catch (...) {
                // The old body is gone; never retain its stale handle on failure.
                bodies_.erase(it);
                throw;
            }
        }
        drive_body(it->second, *components);
        ++it;
    }

    // View snapshots allocate candidates each frame. Iterate the smaller existing
    // sparse pool directly; this helper never mutates registry component storage.
    const auto& transforms = registry_.pool_for<world::Transform>();
    const auto& rigid_bodies = registry_.pool_for<world::RigidBody>();
    const auto& candidates =
        transforms.size() < rigid_bodies.size() ? transforms.entities() : rigid_bodies.entities();
    for (const std::uint32_t index : candidates) {
        const ecs::Entity entity{index, registry_.generation_of(index)};
        if (bodies_.contains(entity)) {
            continue;
        }
        if (const auto components = eligible_components(entity)) {
            add_body(entity, *components);
        }
    }
}

void PhysicsSync::write_back() {
    // Eligibility cannot change during a single-threaded backend step: physics
    // knows nothing about ECS. Keep a generation/component guard at the write site.
    for (const auto& [entity, record] : bodies_) {
        if (record.rigid_body.motion_type != physics::MotionType::Dynamic ||
            !registry_.has<world::Transform>(entity)) {
            continue;
        }
        const auto simulated = backend_.get_transform(record.body);
        auto& transform = registry_.get<world::Transform>(entity);
        transform.position = simulated.position;
        transform.rotation = simulated.rotation;
    }
}

namespace {

physics::HeightFieldDesc height_field_desc(const world::Terrain& terrain, core::Vec3 origin) {
    return physics::HeightFieldDesc{
        .origin = origin,
        .sample_count = terrain.sample_count,
        .spacing = terrain.spacing,
        .height_scale = terrain.height_scale,
        .heights = terrain.heights,
    };
}

} // namespace

std::optional<PhysicsSync::TerrainCollision> PhysicsSync::terrain_collision() {
    const auto entity = world::colliding_terrain(registry_);
    if (!entity) {
        return std::nullopt;
    }
    const auto& terrain = registry_.get<world::Terrain>(*entity);
    return TerrainCollision{.entity = *entity,
                            .terrain = &terrain,
                            .origin = world::terrain_origin(
                                terrain, registry_.get<world::Transform>(*entity).position)};
}

void PhysicsSync::reconcile_terrain() {
    const auto wanted = terrain_collision();
    if (!wanted) {
        destroy_terrain();
        return;
    }
    const world::Terrain& terrain = *wanted->terrain;
    if (!terrain_ || terrain_->entity != wanted->entity) {
        destroy_terrain();
        const auto body = backend_.create_height_field(height_field_desc(terrain, wanted->origin));
        terrain_ = TerrainRecord{.entity = wanted->entity, .body = body};
    } else if (terrain_->sample_count != terrain.sample_count ||
               terrain_->spacing != terrain.spacing ||
               terrain_->height_scale != terrain.height_scale) {
        backend_.rebuild_height_field(terrain_->body, height_field_desc(terrain, wanted->origin));
    } else if (terrain_->origin != wanted->origin) {
        backend_.set_driven_transform(terrain_->body,
                                      {wanted->origin, glm::quat{1.0F, 0.0F, 0.0F, 0.0F}});
    }
    record_terrain(*wanted);
}

void PhysicsSync::rebuild_terrain() {
    const auto wanted = terrain_collision();
    if (!terrain_ || !wanted || terrain_->entity != wanted->entity) {
        reconcile_terrain();
        return;
    }
    backend_.rebuild_height_field(terrain_->body,
                                  height_field_desc(*wanted->terrain, wanted->origin));
    record_terrain(*wanted);
}

void PhysicsSync::record_terrain(const TerrainCollision& collision) noexcept {
    terrain_->origin = collision.origin;
    terrain_->sample_count = collision.terrain->sample_count;
    terrain_->spacing = collision.terrain->spacing;
    terrain_->height_scale = collision.terrain->height_scale;
}

std::optional<physics::BodyHandle> PhysicsSync::terrain_body() const noexcept {
    if (!terrain_) {
        return std::nullopt;
    }
    return terrain_->body;
}

void PhysicsSync::destroy_terrain() {
    if (terrain_) {
        const auto body = terrain_->body;
        terrain_.reset();
        backend_.destroy_body(body);
    }
}

std::size_t PhysicsSync::create_tree_trunks() {
    destroy_tree_trunks();
    std::vector<world::TreeTrunkTile> tiles = world::tree_trunk_tiles(registry_);
    std::vector<std::vector<physics::CompoundPart>> parts;
    std::vector<physics::StaticCompoundDesc> descs;
    parts.reserve(tiles.size());
    descs.reserve(tiles.size());
    std::size_t trees = 0;
    for (const world::TreeTrunkTile& tile : tiles) {
        std::vector<physics::CompoundPart>& tile_parts = parts.emplace_back();
        tile_parts.reserve(tile.trunks.size());
        for (const physics::BodyDesc& trunk : tile.trunks) {
            tile_parts.push_back({.position = trunk.position - tile.origin,
                                  .rotation = trunk.rotation,
                                  .shape = trunk.shape,
                                  .shape_offset = trunk.shape_offset});
        }
        descs.push_back({.origin = tile.origin, .parts = tile_parts});
        trees += tile_parts.size();
    }
    // Every allocation comes before the bodies, so created bodies are never lost.
    std::vector<TreeTile> created(tiles.size());
    const std::vector<physics::BodyHandle> bodies = backend_.create_static_compounds(descs);
    for (std::size_t i = 0; i < created.size(); ++i) {
        created[i].body = bodies[i];
        created[i].instances = std::move(tiles[i].instances);
    }
    tree_tiles_ = std::move(created);
    return trees;
}

std::span<const PhysicsSync::TreeTile> PhysicsSync::tree_tiles() const noexcept {
    return tree_tiles_;
}

std::optional<std::uint32_t>
PhysicsSync::tree_instance(const physics::SphereCastHit& hit) const noexcept {
    const auto tile = std::ranges::find(tree_tiles_, hit.body.value, [](const TreeTile& candidate) {
        return candidate.body.value;
    });
    if (tile == tree_tiles_.end() || hit.part >= tile->instances.size()) {
        return std::nullopt;
    }
    return tile->instances[hit.part];
}

void PhysicsSync::destroy_tree_trunks() {
    while (!tree_tiles_.empty()) {
        const physics::BodyHandle body = tree_tiles_.back().body;
        tree_tiles_.pop_back();
        backend_.destroy_body(body);
    }
}

void PhysicsSync::reset() {
    destroy_tree_trunks();
    destroy_terrain();
    while (!bodies_.empty()) {
        const auto it = bodies_.begin();
        backend_.destroy_body(it->second.body);
        bodies_.erase(it);
    }
}

} // namespace aurore::simulation
