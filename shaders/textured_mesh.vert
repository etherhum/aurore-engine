#version 450
#extension GL_EXT_nonuniform_qualifier : require

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUV;

layout(location = 0) out vec2 fragUV;

layout(push_constant) uniform PushConstants {
    mat4 view_projection;
    uint bindless_texture_index;
} pc;

void main() {
    gl_Position = pc.view_projection * vec4(inPosition, 1.0);
    fragUV = inUV;
}
