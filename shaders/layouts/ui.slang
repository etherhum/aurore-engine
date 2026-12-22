// layouts/ui.slang - the push constants of the editor's ImGui renderer (editor/ui, ADR-0047
// Decision 3, 0047:T012).

// ui.vert.slang: a vertex in ImGui display coordinates to clip space,
// clip.xy = position * scale + translate.
struct UiPushConstants {
    float2 scale;
    float2 translate;
};
