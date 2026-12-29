// layouts/demo.slang - the push constants of the samples' own shaders.

// volume_demo_volume.comp.slang.
struct VolumeDemoVolumePushConstants {
    float time;
    uint size;
    uint _pad0;
    uint _pad1;
};

// volume_demo_sky.comp.slang.
struct VolumeDemoSkyPushConstants {
    float time;
    uint width;
    uint height;
    uint _pad0;
};

// volume_demo.frag.slang.
struct VolumeDemoPresentPushConstants {
    float time;
    float _pad0;
    float _pad1;
    float _pad2;
};

// atmosphere_check.frag.slang.
struct AtmosphereCheckPushConstants {
    uint lookup; // 0 = transmittance, 1 = multiple scattering, 2 = aerial perspective, 3 = the
                 // environment record's diffuse coefficients (width 9, height 1), 4 = the integrated
                 // fog volume, 5 = the sky view, whose slice is a source of light
    uint channel_pair; // 0 = rg, 1 = ba
    uint width;        // the selected lookup's size
    uint height;
    uint depth; // the selected volume's slices
    uint slice; // the slice copied
    uint _pad0;
    uint _pad1;
};
