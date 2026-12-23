#pragma once

#include <aurore/rhi/bind_group.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::shader_system {

// The kind of resource a reflected shader parameter binds to. Mirrors the
// subset of Slang/SPIR-V resource kinds Aurore's RHI/render-graph actually
// need to distinguish (R6 — engine-facing types only, no Slang types).
enum class ResourceKind {
    Unknown,
    Sampler,
    CombinedImageSampler,
    SampledImage,
    StorageImage,
    UniformBuffer,
    StorageBuffer,
    PushConstant,
};

// One reflected shader parameter: its resource kind and, for descriptor-
// backed kinds, the Vulkan (set, binding) it was assigned by the
// compiler. Push constants have no set/binding (offset/size instead).
struct ShaderParameter {
    std::string name;
    ResourceKind kind = ResourceKind::Unknown;

    // Valid for descriptor-backed kinds (Sampler..StorageBuffer). Ignored
    // for PushConstant.
    uint32_t set = 0;
    uint32_t binding = 0;

    // Valid for PushConstant only.
    uint32_t push_constant_offset = 0;
    uint32_t push_constant_size = 0;
};

// Reflection data for one compiled shader entry point, parsed from
// slangc's `-reflection-json` output (see research.md). Deliberately a
// plain, engine-owned data structure — no Slang reflection types leak
// through this boundary (R6).
struct ReflectionData {
    // Global parameters outside any parameter block.
    std::vector<ShaderParameter> parameters;
    // The parameter blocks, the bindless table, the push constants' slot in Metal and the
    // thread-group size: what a pipeline is built from.
    rhi::ShaderBindings bindings;
};

// Parses the JSON produced by `slangc -reflection-json` (see research.md)
// into engine-owned ReflectionData. Only descriptor-backed resources
// (combined image/samplers, samplers, sampled/storage images, uniform/
// storage buffers) and push constants are extracted — everything else
// (varying inputs/outputs, i.e. vertex attributes and fragment outputs,
// and Slang's "ordinary" per-entry-point uniform parameters, which
// Aurore's shaders do not use — see plan.md) is silently skipped, not an
// error. Parameters are collected across both the top-level "parameters"
// array (global-scope resources, e.g. push constant blocks) and every
// entry point's own "parameters" array.
//
// A ParameterBlock becomes one rhi::BindGroupLayout with a field per entry, or the bindless table's
// set when it holds an unbounded texture array (shaders/bindless.slang). For Metal the "set" is the
// index of the block's argument buffer; the bindings are the same numbers. Metal has no push
// constants: a constant buffer outside a block is read as them.
//
// Throws std::runtime_error (wrapping the underlying JSON parse error)
// if `json_text` is not valid JSON, for a second constant buffer outside
// a block in a Metal reflection, or naming the field for a parameter
// block that holds something the RHI cannot bind: ordinary data, a
// combined texture-sampler, a sized array, a nested block. Does not throw
// for JSON that is merely missing fields this parser does not care about
// — those parameters are just skipped (see above).
[[nodiscard]] ReflectionData parse_reflection_json(std::string_view json_text);

} // namespace aurore::shader_system
