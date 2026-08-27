// engine/materials — module scaffold (T001, spec 0006-materials).
//
// MaterialInstance (T006) ended up fully header-only
// (include/aurore/materials/material_instance.hpp) — small enough that
// a separate .cpp added no value. This file remains only so
// `aurore_materials` has at least one translation unit (CMake requires
// a STATIC library to have sources); it is expected to gain real
// content only if a future task needs out-of-line definitions.

namespace aurore::materials {}
