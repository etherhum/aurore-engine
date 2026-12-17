#include <aurore/ecs/registry.hpp>

#include <random>
#include <stdexcept>

namespace aurore::ecs {

Entity Registry::create() {
    thread_local std::mt19937_64 generator = [] {
        std::random_device source;
        std::seed_seq seed{source(), source(), source(), source()};
        return std::mt19937_64(seed);
    }();
    EntityGuid guid;
    do {
        guid.value = generator();
    } while (guid.value == 0 || by_guid_.contains(guid.value));
    return create(guid);
}

Entity Registry::create(EntityGuid guid) {
    if (guid.value == 0 || by_guid_.contains(guid.value)) {
        throw std::invalid_argument("Registry::create: zero or duplicate entity GUID");
    }
    auto index = static_cast<std::uint32_t>(entities_.size());
    if (free_indices_.empty()) {
        entities_.emplace_back();
    } else {
        index = free_indices_.back();
        free_indices_.pop_back();
    }
    entities_[index].alive = true;
    const Entity entity{.index = index, .generation = entities_[index].generation};
    mutable_pool<EntityGuid>().emplace(index, guid);
    by_guid_.emplace(guid.value, entity);
    return entity;
}

Entity Registry::find(EntityGuid guid) const noexcept {
    const auto found = by_guid_.find(guid.value);
    return found == by_guid_.end() ? kNullEntity : found->second;
}

} // namespace aurore::ecs
