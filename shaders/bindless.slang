// The device's bindless table (ADR-0043 Decision 2): every loaded 2D texture, addressed by its slot
// (rhi::Texture::bindless_index), and the sampler they share (trilinear, repeat, anisotropic when the
// device supports it). Textures and samplers are separate because slangc cannot emit Metal for an
// unbounded array of combined ones. The RHI owns the set: the field order is its contract
// (rhi::kBindlessSamplerBinding, rhi::kBindlessTextureBinding).
//
// Read the table only through the functions below. A slot may differ between the pixels of a draw,
// so Vulkan needs NonUniformResourceIndex, which a Metal fragment stage rejects (E36107), and the
// choice must surround the whole access: slangc silently drops the qualifier from an index that
// comes back from a function.
//
// Metal has no unbounded array in an argument buffer, so there the table has a fixed size:
// rhi::kMetalBindlessTextures, 8 bytes each. The build defines AURORE_METAL for the Metal targets.

struct BindlessTable {
    SamplerState repeat_sampler;
#ifdef AURORE_METAL
    Texture2D<float4> textures[16384];
#else
    Texture2D<float4> textures[];
#endif
};

ParameterBlock<BindlessTable> bindless;

// Samples with the screen derivatives of `uv`: call it in uniform control flow.
float4 sample_texture(uint slot, float2 uv) {
    __target_switch {
    case metal:
        return bindless.textures[slot].Sample(bindless.repeat_sampler, uv);
    default:
        return bindless.textures[NonUniformResourceIndex(slot)].Sample(bindless.repeat_sampler, uv);
    }
}

float4 sample_texture_grad(uint slot, float2 uv, float2 dx, float2 dy) {
    __target_switch {
    case metal:
        return bindless.textures[slot].SampleGrad(bindless.repeat_sampler, uv, dx, dy);
    default:
        return bindless.textures[NonUniformResourceIndex(slot)].SampleGrad(bindless.repeat_sampler,
                                                                           uv, dx, dy);
    }
}

// The extent of mip 0, in texels.
float2 texture_size(uint slot) {
    uint width;
    uint height;
    __target_switch {
    case metal:
        bindless.textures[slot].GetDimensions(width, height);
        break;
    default:
        bindless.textures[NonUniformResourceIndex(slot)].GetDimensions(width, height);
        break;
    }
    return float2(float(width), float(height));
}
