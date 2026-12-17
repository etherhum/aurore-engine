#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <type_traits>

#include "aurore/ecs/registry.hpp"

namespace aurore::ecs {

// A borrowed range over the smallest requested pool (first on ties).
// Component values can be edited through View. Structural changes to a
// participating pool invalidate the range, so collect edits before applying them.
template <typename RegistryType, typename... Ts> class BasicView {
    static_assert(sizeof...(Ts) > 0);
    using Indices = std::span<const std::uint32_t>;

    template <typename T>
    using Value =
        std::conditional_t<std::is_const_v<RegistryType>, const T, Registry::Component<T>>;

    template <typename T>
    using Pool = std::conditional_t<std::is_const_v<Value<T>>, const SparseSet<T>, SparseSet<T>>;

public:
    explicit BasicView(RegistryType& registry) noexcept
        : registry_(&registry), pools_(registry.template find_pool<Ts>()...) {
        std::apply(
            [this](const auto*... pools) {
                const std::array ranges{(pools ? Indices{pools->entities()} : Indices{})...};
                driver_ = *std::ranges::min_element(ranges, {}, &Indices::size);
            },
            pools_);
    }

    class Iterator {
    public:
        Iterator(const BasicView& view, std::size_t pos) noexcept : view_(&view), pos_(pos) {
            advance_to_match();
        }

        [[nodiscard]] bool operator==(const Iterator&) const noexcept = default;

        Iterator& operator++() noexcept {
            ++pos_;
            advance_to_match();
            return *this;
        }

        [[nodiscard]] std::tuple<Entity, Value<Ts>&...> operator*() const {
            const auto index = view_->driver_[pos_];
            const Entity entity{index, view_->registry_->generation_of(index)};
            return std::apply(
                [&](auto*... pools) {
                    return std::tuple<Entity, Value<Ts>&...>{entity, pools->get(index)...};
                },
                view_->pools_);
        }

    private:
        void advance_to_match() noexcept {
            if constexpr (sizeof...(Ts) > 1) {
                while (pos_ < view_->driver_.size()) {
                    const auto index = view_->driver_[pos_];
                    if (std::apply(
                            [index](const auto*... pools) {
                                return (pools->contains(index) && ...);
                            },
                            view_->pools_)) {
                        break;
                    }
                    ++pos_;
                }
            }
        }

        const BasicView* view_;
        std::size_t pos_;
    };

    [[nodiscard]] Iterator begin() const noexcept {
        return Iterator(*this, 0);
    }
    [[nodiscard]] Iterator end() const noexcept {
        return Iterator(*this, driver_.size());
    }

private:
    const Registry* registry_;
    std::tuple<Pool<Ts>*...> pools_;
    Indices driver_;
};

template <typename... Ts> using View = BasicView<Registry, Ts...>;
template <typename... Ts> using ConstView = BasicView<const Registry, Ts...>;

} // namespace aurore::ecs
