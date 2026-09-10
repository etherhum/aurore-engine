// engine/shadows — cascade_data.cpp (T002/T003, spec 0009-shadows).
//
// ShadowCascadeData is header-only (aurore/shadows/cascade_data.hpp).
// This translation unit only exists so `aurore_shadows` is a valid,
// buildable static library target (mirrors engine/lighting's M8 T002
// precedent). Real CPU-side logic (compute_cascade_splits(),
// compute_cascade_view_projection()) lands in T004/T005.

#include <aurore/shadows/cascade_data.hpp>

namespace aurore::shadows {}
