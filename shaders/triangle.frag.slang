// Ported from triangle.frag (GLSL) to Slang per M5 (ADR-0007).

[shader("fragment")] float4 main(float3 fragColor : COLOR0) : SV_Target {
    return float4(fragColor, 1.0);
}
