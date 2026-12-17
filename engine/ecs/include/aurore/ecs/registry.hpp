#pragma once

#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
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
// Each process-local component id indexes a separately owned pool. A registry
// may have gaps for types used elsewhere. Growing the table never moves pools.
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
        for (auto& pool : pools_) {
            if (pool) {
                pool->erase(entity.index);
            }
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
    // index in the driving pool. Only meaningful for currently-alive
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
        if (auto* pool = find_pool<T>()) {
            pool->erase(entity.index);
        }
    }

    template <typename T> [[nodiscard]] bool has(Entity entity) const noexcept {
        const auto* pool = find_pool<T>();
        return pool && valid(entity) && pool->contains(entity.index);
    }

    template <typename T>
    using Component = std::conditional_t<std::is_same_v<T, EntityGuid>, const T, T>;

    template <typename T> [[nodiscard]] Component<T>& get(Entity entity) {
        assert_valid(entity);
        auto* pool = find_pool<T>();
        assert(pool && "Registry::get: component type never registered");
        return pool->get(entity.index);
    }

    template <typename T> [[nodiscard]] const T& get(Entity entity) const {
        assert_valid(entity);
        const auto* pool = find_pool<T>();
        assert(pool && "Registry::get: component type never registered");
        return pool->get(entity.index);
    }

    // Explicit access creates a missing pool. Queries use find_pool instead.
    template <typename T> [[nodiscard]] auto& pool_for() {
        static_assert(std::is_same_v<T, std::remove_cvref_t<T>>);
        if constexpr (std::is_same_v<T, EntityGuid>) {
            return std::as_const(mutable_pool<T>());
        } else {
            return mutable_pool<T>();
        }
    }

private:
    template <typename, typename...> friend class BasicView;

    // One id per type across translation units (ADR-0042). Only first use
    // needs atomics. The counter assigns ids, it does not publish pool data.
    inline static std::atomic_size_t next_type_id_{0};

    template <typename T> static std::size_t type_id() noexcept {
        static_assert(std::is_same_v<T, std::remove_cvref_t<T>>);
        static const auto id = next_type_id_.fetch_add(1, std::memory_order_relaxed);
        return id;
    }

    template <typename T> [[nodiscard]] auto* find_pool(this auto& self) noexcept {
        using Pool = std::conditional_t<std::is_const_v<std::remove_reference_t<decltype(self)>> ||
                                            std::is_same_v<T, EntityGuid>,
                                        const TypedPool<T>, TypedPool<T>>;
        const auto id = type_id<T>();
        Pool* pool = id < self.pools_.size() ? static_cast<Pool*>(self.pools_[id].get()) : nullptr;
        return pool ? &pool->set : nullptr;
    }

    template <typename T> [[nodiscard]] SparseSet<T>& mutable_pool() {
        const auto id = type_id<T>();
        if (id >= pools_.size()) {
            pools_.resize(id + 1);
        }
        auto& pool = pools_[id];
        if (!pool) {
            pool = std::make_unique<TypedPool<T>>();
        }
        return static_cast<TypedPool<T>&>(*pool).set;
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
    std::vector<std::unique_ptr<PoolBase>> pools_;
    std::unordered_map<std::uint64_t, Entity> by_guid_;
};

} // namespace aurore::ecs
