// sky_light_fade.comp.slang - moves the light of a cloudy sky (ADR-0055) from what the scene shows
// towards the last environment built, so that builds that follow each other show no step. One
// dispatch per level of the prefiltered chain; the first also moves the diffuse coefficients.
import layouts.environment;

struct PassResources {
    Texture2DArray<float4> built; // one level
    StructuredBuffer<EnvironmentDiffuse> built_diffuse;
    [format("rgba16f")]
    RWTexture2DArray<float4> shown;
    RWStructuredBuffer<EnvironmentDiffuse> shown_diffuse;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
SkyLightFadePushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    // At 1 what is shown may hold nothing yet.
    const bool replace = pc.amount >= 1.0;
    const float4 built = pass.built.Load(int4(int3(id), 0));
    pass.shown[id] = replace ? built : lerp(pass.shown[id], built, pc.amount);
    if (pc.level == 0 && id.x < 9 && id.y == 0 && id.z == 0) {
        const float4 coefficient = pass.built_diffuse[0].coefficients[id.x];
        pass.shown_diffuse[0].coefficients[id.x] =
            replace ? coefficient
                    : lerp(pass.shown_diffuse[0].coefficients[id.x], coefficient, pc.amount);
    }
}
