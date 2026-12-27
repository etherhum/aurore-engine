#pragma once

#include <aurore/world/fields.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::editor {

// Brings every number of `owner` into the range the scene loader accepts; false when one is not
// finite.
template <typename Owner> [[nodiscard]] bool clamp_numbers(Owner& owner) {
    for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
        for (float& number : world::field_numbers(field, owner)) {
            if (!std::isfinite(number)) {
                return false;
            }
            number = std::clamp(number, field.valid.low, field.valid.high);
        }
    }
    return true;
}

} // namespace aurore::editor
