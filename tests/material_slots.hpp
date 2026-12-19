#pragma once

#include <aurore/materials/material_instance.hpp>

#include <cstdint>
#include <vector>

namespace aurore::test {

// Takes the slots of `table` until `free` are left, as a scene full of materials would. The slots
// return to the table when the result is destroyed, which must be before the table is.
[[nodiscard]] inline std::vector<materials::MaterialInstance>
leave_free_slots(materials::MaterialTable& table, std::uint32_t free) {
    std::vector<materials::MaterialInstance> held;
    while (table.free_count() > free) {
        held.emplace_back(table, materials::MaterialParams{});
    }
    return held;
}

} // namespace aurore::test
