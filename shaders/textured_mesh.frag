#version 450
#extension GL_EXT_nonuniform_qualifier : require

layout(set = 0, binding = 0) uniform sampler2D textures[];

layout(location = 0) in vec2 fragUV;

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants {
    mat4 view_projection;
    uint bindless_texture_index;
} pc;

void main() {
    outColor = texture(textures[nonuniformEXT(pc.bindless_texture_index)], fragUV);
}
