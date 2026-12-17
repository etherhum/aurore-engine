#pragma once

namespace aurore::editor {

// Local-only, not-registered-for-serialization render color (mirrors
// the retired scene_demo sample's DemoColor - deliberately duplicated
// rather than shared, neither module links against the other and this
// is a ~5-line struct, not worth a shared sample-utility dependency,
// same reasoning M5/M6's samples already documented for their own
// small duplicated helpers). Lives in its own header so editor logic that
// copies it (entity_ops) does not pull in ImGui/Vulkan through the viewport.
struct DemoColor {
    float r = 1.0F;
    float g = 1.0F;
    float b = 1.0F;
};

// The color an entity gets when nothing chose one (a default renderable or an imported model).
inline constexpr DemoColor kDefaultDemoColor{.r = 0.6F, .g = 0.6F, .b = 0.7F};

} // namespace aurore::editor
