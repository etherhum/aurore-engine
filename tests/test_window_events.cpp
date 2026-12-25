// The portable window events and their shared rules (spec 0047 R4, 0047:T008, ADR-0047
// Decision 2): the order of one pump, keys apart from text, capture releases and geometry.

#include <aurore/platform/events.hpp>
#include <aurore/platform/input.hpp>
#include <aurore/platform/native_window.hpp>

#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string_view>

using aurore::platform::CloseEvent;
using aurore::platform::Extent;
using aurore::platform::FocusEvent;
using aurore::platform::InputState;
using aurore::platform::InputSystem;
using aurore::platform::Key;
using aurore::platform::KeyEvent;
using aurore::platform::MouseButton;
using aurore::platform::MoveEvent;
using aurore::platform::NativeWindow;
using aurore::platform::NativeWindowKind;
using aurore::platform::PointerButtonEvent;
using aurore::platform::PointerMoveEvent;
using aurore::platform::RelativeMotionEvent;
using aurore::platform::ResizeEvent;
using aurore::platform::ScrollEvent;
using aurore::platform::TextEvent;
using aurore::platform::Utf16TextDecoder;
using aurore::platform::WindowEventRouter;
using aurore::platform::WindowGeometry;

namespace {

WindowGeometry same_size(int width, int height) {
    return WindowGeometry{.logical = {width, height}, .pixels = {width, height}};
}

} // namespace

TEST_CASE("Window events keep the order of one pump", "[platform][events]") {
    InputSystem input;
    WindowEventRouter router(input, same_size(640, 480));

    input.begin_frame();
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::Space, .down = true}));
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::Space, .down = false}));
    const InputState& tapped = input.state();
    CHECK(tapped.was_pressed(Key::Space));
    CHECK(tapped.was_released(Key::Space));
    CHECK_FALSE(tapped.is_down(Key::Space));

    // Released, then pressed again within the next pump: both edges, held at the end.
    input.begin_frame();
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::W, .down = true}));
    input.begin_frame();
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::W, .down = false}));
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::W, .down = true}));
    CHECK(input.state().was_released(Key::W));
    CHECK(input.state().was_pressed(Key::W));
    CHECK(input.state().is_down(Key::W));

    // The last pointer position of the pump wins; wheel and relative motion add up.
    input.begin_frame();
    CHECK_FALSE(router.dispatch(PointerMoveEvent{.x = 10.0F, .y = 20.0F}));
    CHECK_FALSE(router.dispatch(PointerButtonEvent{.button = MouseButton::Right, .down = true}));
    CHECK_FALSE(router.dispatch(PointerMoveEvent{.x = 30.0F, .y = 40.0F}));
    CHECK_FALSE(router.dispatch(ScrollEvent{.delta = 1.0F}));
    CHECK_FALSE(router.dispatch(ScrollEvent{.delta = -0.5F}));
    CHECK_FALSE(router.dispatch(RelativeMotionEvent{.dx = 2.0F, .dy = -1.0F}));
    CHECK_FALSE(router.dispatch(RelativeMotionEvent{.dx = 3.0F, .dy = 4.0F}));
    const InputState& moved = input.state();
    CHECK(moved.mouse_x() == 30.0F);
    CHECK(moved.mouse_y() == 40.0F);
    CHECK(moved.is_mouse_down(MouseButton::Right));
    CHECK(moved.mouse_scroll_delta() == 0.5F);
    CHECK(moved.mouse_delta_x() == 5.0F);
    CHECK(moved.mouse_delta_y() == 3.0F);
}

TEST_CASE("Window events keep physical keys apart from text", "[platform][events]") {
    InputSystem input;
    WindowEventRouter router(input, same_size(640, 480));

    input.begin_frame();
    // A key press makes no text, and text (an AZERTY "z", an accented letter, an emoji)
    // presses no key.
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::W, .down = true}));
    CHECK(input.state().text().empty());
    CHECK_FALSE(router.dispatch(TextEvent{.code_point = U'z'}));
    CHECK_FALSE(router.dispatch(TextEvent{.code_point = U'\u00E9'}));
    CHECK_FALSE(router.dispatch(TextEvent{.code_point = U'\U0001F600'}));
    CHECK(input.state().text() == std::u32string_view(U"z\u00E9\U0001F600"));
    CHECK(input.state().is_down(Key::W));
    CHECK_FALSE(input.state().was_pressed(Key::Unknown));

    // The next frame starts without text.
    input.begin_frame();
    CHECK(input.state().text().empty());
    CHECK(input.state().is_down(Key::W));
}

TEST_CASE("Text input drops control characters and stops at the frame's capacity",
          "[platform][events]") {
    InputSystem input;
    input.begin_frame();
    input.on_text(U'\b');   // backspace
    input.on_text(U'\r');   // enter
    input.on_text(U'\x7F'); // delete
    input.on_text(U'\x85'); // C1 next line
    input.on_text(0xD800U); // a surrogate is not a scalar value
    input.on_text(0x110000U);
    CHECK(input.state().text().empty());

    for (std::size_t i = 0; i < InputState::max_text_per_frame + 5; ++i) {
        input.on_text(U'a');
    }
    CHECK(input.state().text().size() == InputState::max_text_per_frame);
}

TEST_CASE("Window events release the capture on focus loss, move, resize and close",
          "[platform][events]") {
    InputSystem input;
    WindowEventRouter router(input, same_size(640, 480));

    input.begin_frame();
    CHECK_FALSE(router.dispatch(KeyEvent{.key = Key::A, .down = true}));
    CHECK_FALSE(router.dispatch(PointerButtonEvent{.button = MouseButton::Left, .down = true}));

    // Focus loss: nothing stays held (ADR-0027 section 1) and the capture ends (section 3).
    input.begin_frame();
    CHECK(router.dispatch(FocusEvent{.gained = false}));
    CHECK_FALSE(input.state().is_down(Key::A));
    CHECK(input.state().was_released(Key::A));
    CHECK_FALSE(input.state().is_mouse_down(MouseButton::Left));
    CHECK_FALSE(router.dispatch(FocusEvent{.gained = true}));

    CHECK(router.dispatch(MoveEvent{}));
    CHECK(router.dispatch(ResizeEvent{.geometry = same_size(800, 600)}));
    CHECK_FALSE(router.close_requested());
    CHECK(router.dispatch(CloseEvent{}));
    CHECK(router.close_requested());
    router.cancel_close();
    CHECK_FALSE(router.close_requested());
}

TEST_CASE("Window geometry follows resizes, minimize and scale in pixels", "[platform][events]") {
    InputSystem input;
    WindowEventRouter router(input, same_size(1280, 720));
    CHECK(router.geometry().pixels == Extent{1280, 720});
    CHECK(router.geometry().pixel_scale() == 1.0F);

    // Minimized: both extents empty, so no swapchain is resized to zero (KI-0015).
    static_cast<void>(router.dispatch(ResizeEvent{.geometry = same_size(0, 0)}));
    CHECK(router.geometry().pixels.empty());
    CHECK(router.geometry().logical.empty());
    CHECK(router.geometry().pixel_scale() == 1.0F);

    static_cast<void>(router.dispatch(ResizeEvent{.geometry = same_size(1280, 720)}));
    CHECK_FALSE(router.geometry().pixels.empty());

    // A scaled display: rendering uses the pixel extent, the scale is applied once.
    const WindowGeometry retina{.logical = {800, 600}, .pixels = {1600, 1200}};
    static_cast<void>(router.dispatch(ResizeEvent{.geometry = retina}));
    CHECK(router.geometry() == retina);
    CHECK(router.geometry().pixel_scale() == 2.0F);

    CHECK(Extent{0, 10}.empty());
    CHECK(Extent{10, 0}.empty());
    CHECK(Extent{-1, 10}.empty());
}

TEST_CASE("UTF-16 text units reassemble into Unicode scalar values", "[platform][events]") {
    Utf16TextDecoder decoder;
    CHECK(decoder.push(u'A') == std::optional<char32_t>(U'A'));
    CHECK(decoder.push(u'\u00E9') == std::optional<char32_t>(U'\u00E9'));

    // U+1F600 arrives as D83D DE00.
    CHECK_FALSE(decoder.push(static_cast<char16_t>(0xD83DU)).has_value());
    CHECK(decoder.push(static_cast<char16_t>(0xDE00U)) == std::optional<char32_t>(0x1F600U));

    // A lone low surrogate is dropped; an unpaired high one is dropped by what follows.
    CHECK_FALSE(decoder.push(static_cast<char16_t>(0xDE00U)).has_value());
    CHECK_FALSE(decoder.push(static_cast<char16_t>(0xD83DU)).has_value());
    CHECK(decoder.push(u'b') == std::optional<char32_t>(U'b'));
    CHECK_FALSE(decoder.push(static_cast<char16_t>(0xDE00U)).has_value());

    // A second high surrogate replaces the first.
    CHECK_FALSE(decoder.push(static_cast<char16_t>(0xD800U)).has_value());
    CHECK_FALSE(decoder.push(static_cast<char16_t>(0xD83DU)).has_value());
    CHECK(decoder.push(static_cast<char16_t>(0xDE00U)) == std::optional<char32_t>(0x1F600U));
}

TEST_CASE("A borrowed native window is valid only with a kind and a window", "[platform][events]") {
    int dummy = 0;
    CHECK_FALSE(NativeWindow{}.valid());
    CHECK_FALSE(NativeWindow{.kind = NativeWindowKind::Win32}.valid());
    CHECK_FALSE(NativeWindow{.kind = NativeWindowKind::None, .window = &dummy}.valid());
    CHECK(NativeWindow{.kind = NativeWindowKind::Win32, .window = &dummy}.valid());
    CHECK(NativeWindow{.kind = NativeWindowKind::Cocoa, .window = &dummy}.valid());
}
