#pragma once

#include <cassert>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "aurore/ecs/entity.hpp"
#include "aurore/ecs/sparse_set.hpp"

namespace aurore::ecs {

// Registry: owns entity creation/destruction/recycling and one
// SparseSet<T> per registered component type (M10, spec 0010 R1/R3).
//
// Entity indices are recycled via a free-list (LIFO): destroying an
// entity does not shrink entities_, it pushes the freed index onto
// free_indices_ and bumps that slot's generation, so a later create()
// reuses the index with a new generation - any Entity handle captured
// before the destruction now fails valid() (its generation no longer
// matches), rather than silently aliasing the new entity (plan.md's
// "Data layout", spec.md R1/R8).
//
// Component storage is type-erased: one SparseSet<T> per component type
// T, keyed by std::type_index (a from-scratch, non-vendored scheme per
// plan.md's "Risks" - not part of any EnTT-derived code). Each pool is
// independent - attaching/detaching a component of type A never touches
// type B's pool (spec.md R3), verified directly (not just through
// has<T>()) by T005's tests.
class Registry {
public:
    [[nodiscard]] Entity create();
    // Load and history replay restore an identity. Zero and live GUIDs are invalid.
    [[nodiscard]] Entity create(EntityGuid guid);
    [[nodiscard]] Entity find(EntityGuid guid) const noexcept;

    void destroy(Entity entity) {
        if (!valid(entity)) {
            return;
        }

        by_guid_.erase(get<EntityGuid>(entity).value);
        // Remove this entity from every component pool it might be in.
        // Pools don't know which entities have them without asking, so
        // ask each one directly (type-erased, but each pool knows how to
        // erase its own entity index).
        for (auto& [type, pool] : pools_) {
            pool->erase(entity.index);
        }

        EntityRecord& record = entities_[entity.index];
        record.alive = false;
        ++record.generation;
        free_indices_.push_back(entity.index);
    }

    [[nodiscard]] bool valid(Entity entity) const noexcept {
        if (entity.index >= entities_.size()) {
            return false;
        }
        const EntityRecord& record = entities_[entity.index];
        return record.alive && record.generation == entity.generation;
    }

    // Reconstructs the current generation for a live entity index. Used
    // by View<Ts...> (T006) to rebuild a full Entity handle from an
    // index-only candidate list. Only meaningful for currently-alive
    // indices - a stale/never-created index returns an unspecified value.
    [[nodiscard]] std::uint32_t generation_of(std::uint32_t index) const noexcept {
        return entities_[index].generation;
    }

    template <typename T, typename... Args> T& emplace(Entity entity, Args&&... args) {
        assert_valid(entity);
        return pool_for<T>().emplace(entity.index, std::forward<Args>(args)...);
    }

    template <typename T> void remove(Entity entity) {
        assert_valid(entity);
        pool_for<T>().erase(entity.index);
    }

    template <typename T> [[nodiscard]] bool has(Entity entity) const noexcept {
        if (!valid(entity)) {
            return false;
        }
        const auto it = pools_.find(std::type_index(typeid(T)));
        if (it == pools_.end()) {
            return false;
        }
        return static_cast<const TypedPool<T>&>(*it->second).set.contains(entity.index);
    }

    template <typename T>
    using Component = std::conditional_t<std::is_same_v<T, EntityGuid>, const T, T>;

    template <typename T> [[nodiscard]] Component<T>& get(Entity entity) {
        assert_valid(entity);
        return pool_for<T>().get(entity.index);
    }

    template <typename T> [[nodiscard]] const T& get(Entity entity) const {
        assert(valid(entity) && "Registry::get on an invalid Entity");
        const auto it = pools_.find(std::type_index(typeid(T)));
        assert(it != pools_.end() && "Registry::get: component type never registered");
        return static_cast<const TypedPool<T>&>(*it->second).set.get(entity.index);
    }

    // Exposes the underlying SparseSet<T> for a component type, mainly
    // for View<Ts...> (T006) to drive iteration from the smallest pool,
    // and for tests that need to inspect a pool's contents directly
    // (spec.md R3's "touches only its own pool" property).
    template <typename T> [[nodiscard]] auto& pool_for() {
        static_assert(std::is_same_v<T, std::remove_cvref_t<T>>);
        if constexpr (std::is_same_v<T, EntityGuid>) {
            return std::as_const(mutable_pool<T>());
        } else {
            return mutable_pool<T>();
        }
    }

private:
    template <typename T> [[nodiscard]] SparseSet<T>& mutable_pool() {
        const std::type_index key(typeid(T));
        auto it = pools_.find(key);
        if (it == pools_.end()) {
            it = pools_.emplace(key, std::make_unique<TypedPool<T>>()).first;
        }
        return static_cast<TypedPool<T>&>(*it->second).set;
    }

    struct EntityRecord {
        std::uint32_t generation = 0;
        bool alive = false;
    };

    // Type-erased base so Registry::destroy() can remove an entity from
    // every pool without knowing each pool's component type.
    struct PoolBase {
        virtual ~PoolBase() = default;
        virtual void erase(std::uint32_t entity_index) = 0;
    };

    template <typename T> struct TypedPool final : PoolBase {
        SparseSet<T> set;
        void erase(std::uint32_t entity_index) override {
            set.erase(entity_index);
        }
    };

    void assert_valid([[maybe_unused]] Entity entity) const {
        assert(valid(entity) && "Registry: operation on an invalid Entity");
    }

    std::vector<EntityRecord> entities_;      // indexed by Entity::index
    std::vector<std::uint32_t> free_indices_; // recycled indices (LIFO)
    std::unordered_map<std::type_index, std::unique_ptr<PoolBase>> pools_;
    std::unordered_map<std::uint64_t, Entity> by_guid_;
};

} // namespace aurore::ecs
