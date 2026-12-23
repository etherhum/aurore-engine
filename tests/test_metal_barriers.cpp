// How the Metal backend translates barriers. What they do on the GPU is in test_gpu_barriers.cpp.

#include <aurore/rhi/sync.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>

#include "metal_barriers.hpp"

using namespace aurore;
using rhi::ResourceState;
using rhi::StateChange;

namespace {

constexpr MTL::Stages kCompute = MTL::StageDispatch | MTL::StageBlit;

void add(rhi::MetalBarriers& barriers, ResourceState before, ResourceState after) {
    const StateChange change{.before = before, .after = after};
    barriers.add({&change, 1});
}

} // namespace

TEST_CASE("a Metal barrier names the stages of its two states", "[rhi]") {
    rhi::MetalBarriers barriers;
    add(barriers, ResourceState::ComputeWrite, ResourceState::ShaderReadOnly);
    CHECK(barriers.kept(MTL::StageFragment) == kCompute);
    CHECK(barriers.kept(MTL::StageVertex) == 0);
    CHECK(barriers.kept(MTL::StageDispatch) == 0);

    for (const ResourceState state :
         {ResourceState::VertexBufferRead, ResourceState::IndexBufferRead,
          ResourceState::IndirectArgumentRead}) {
        CHECK(rhi::stages_of(state) == MTL::StageVertex);
    }
    // No contents and the display are nobody's work, except before a color attachment.
    rhi::MetalBarriers none;
    add(none, ResourceState::Undefined, ResourceState::ComputeWrite);
    add(none, ResourceState::ColorAttachmentWrite, ResourceState::PresentSrc);
    CHECK(none.kept(MTL::StageAll) == 0);
    add(none, ResourceState::Undefined, ResourceState::ColorAttachmentWrite);
    CHECK(none.kept(MTL::StageFragment) == MTL::StageFragment);
}

TEST_CASE("Metal barriers chain through a stage that did not run", "[rhi]") {
    rhi::MetalBarriers barriers;
    add(barriers, ResourceState::ColorAttachmentWrite, ResourceState::ComputeShaderReadOnly);
    SECTION("nothing was dispatched in between") {
        add(barriers, ResourceState::ComputeShaderReadOnly, ResourceState::VertexBufferRead);
        CHECK(barriers.kept(MTL::StageVertex) == (kCompute | MTL::StageFragment));
    }
    SECTION("a dispatch carries the wait") {
        barriers.used(MTL::StageDispatch);
        add(barriers, ResourceState::ComputeShaderReadOnly, ResourceState::VertexBufferRead);
        CHECK(barriers.kept(MTL::StageVertex) == kCompute);
    }
    SECTION("one batch does not chain") {
        rhi::MetalBarriers batch;
        const std::array<StateChange, 2> changes{
            {{.before = ResourceState::ColorAttachmentWrite,
              .after = ResourceState::ComputeShaderReadOnly},
             {.before = ResourceState::ComputeWrite, .after = ResourceState::VertexBufferRead}}};
        batch.add(changes);
        CHECK(batch.kept(MTL::StageVertex) == kCompute);
    }
}
