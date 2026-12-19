#pragma once

#include <aurore/gpu_layouts/material.hpp>
#include <aurore/rhi/descriptor.hpp>

namespace aurore::materials {

// The GPU material record (spec 0006 R1/R2, ADR-0021 section 4), defined in
// shaders/layouts/material.slang. A MaterialTable holds one per slot, which the shaders select by
// the draw's `material_index`.
//
// The colour-space role of a map is a property of its slot, not of the file (ADR-0021 section 2):
// the base colour map is an sRGB texture, the others are linear data textures. `flags` carries the
// kMaterialFlag* bits (ADR-0037 section 2 and its 0038:T001 amendment). No reserved word is left.
using gpu_layouts::kMaterialFlagAlphaMask;
using gpu_layouts::kMaterialFlagDoubleSided;
using gpu_layouts::kMaterialFlagTranslucency;
using gpu_layouts::MaterialParams;

// The RHI's own value of "no texture" is the one the shaders test.
static_assert(gpu_layouts::kInvalidBindlessIndex == rhi::kInvalidBindlessIndex);

} // namespace aurore::materials
