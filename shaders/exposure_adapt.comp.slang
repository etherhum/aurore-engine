// exposure_adapt.comp.slang - the exposure of the next frame, from this one's and the histogram of its
// image (exposure_histogram.comp.slang, ADR-0059 Decision 5). An image without light of the scene
// leaves it where it is.
#include "exposure.slang"

struct PassResources {
    StructuredBuffer<ExposureParams> params; // one record
    StructuredBuffer<uint> histogram;
    StructuredBuffer<ExposureState> exposure; // this frame's
    RWStructuredBuffer<ExposureState> next_exposure;
};

ParameterBlock<PassResources> pass;

[shader("compute")][numthreads(1, 1, 1)] void main() {
    float total = 0.0;
    for (uint bin = 0; bin < kExposureBins; ++bin) {
        total += float(pass.histogram[bin]);
    }
    const float low = total * kExposureLowPart;
    const float high = total * kExposureHighPart;
    float passed = 0.0;
    float counted = 0.0;
    float sum = 0.0;
    for (uint bin = 0; bin < kExposureBins; ++bin) {
        const float count = float(pass.histogram[bin]);
        const float part = max(min(passed + count, high) - max(passed, low), 0.0);
        sum += part * float(bin);
        counted += part;
        passed += count;
    }
    const float now = pass.exposure[0].ev100_offset;
    const float next = counted > 0.0 ? exposure_after(pass.params[0], now, sum / counted) : now;
    ExposureState state;
    state.ev100_offset = next;
    state.change = exp2(now - next);
    state._pad0 = 0;
    state._pad1 = 0;
    pass.next_exposure[0] = state;
}
