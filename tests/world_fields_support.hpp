#pragma once

#include <aurore/world/fields.hpp>

namespace aurore::test {

// What the Inspector does after an edit, for each described field in turn.
template <typename Owner> void settle_fields(Owner& owner) {
    for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
        if (field.shown == nullptr || field.shown(owner)) {
            world::settle_field(field, owner);
        }
    }
}

} // namespace aurore::test
