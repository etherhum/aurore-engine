#pragma once

// The icons of the editor, by meaning, as text of the interface's font: Lucide 1.96.0
// (assets/fonts/, codepoints.json of its release). A test checks that the font has each of them.

#include <array>

namespace aurore::editor::kit::icon {

inline constexpr const char* kUndo = "\uE2A1";     // undo-2
inline constexpr const char* kRedo = "\uE2A0";     // redo-2
inline constexpr const char* kAdd = "\uE13D";      // plus
inline constexpr const char* kSun = "\uE178";      // sun
inline constexpr const char* kLight = "\uE1C2";    // lightbulb
inline constexpr const char* kSpot = "\uE682";     // spotlight
inline constexpr const char* kPlay = "\uE13C";     // play
inline constexpr const char* kPause = "\uE12E";    // pause
inline constexpr const char* kStep = "\uE3EA";     // step-forward
inline constexpr const char* kStop = "\uE167";     // square
inline constexpr const char* kSave = "\uE14D";     // save
inline constexpr const char* kOpen = "\uE247";     // folder-open
inline constexpr const char* kRefresh = "\uE145";  // refresh-cw
inline constexpr const char* kCheck = "\uE06C";    // check
inline constexpr const char* kExpand = "\uE06F";   // chevron-right
inline constexpr const char* kCollapse = "\uE06D"; // chevron-down
inline constexpr const char* kSelect = "\uE1C3";   // mouse-pointer-2
inline constexpr const char* kMove = "\uE121";     // move
inline constexpr const char* kRotate = "\uE2EA";   // rotate-3d
inline constexpr const char* kScale = "\uE2EC";    // scaling
inline constexpr const char* kWorld = "\uE0E8";    // globe
inline constexpr const char* kLocal = "\uE061";    // box
inline constexpr const char* kSnap = "\uE2B5";     // magnet
inline constexpr const char* kClear = "\uE1B2";    // x

inline constexpr std::array kAll{kUndo,    kRedo,  kAdd,    kSun,      kLight,  kSpot,
                                 kPlay,    kPause, kStep,   kStop,     kSave,   kOpen,
                                 kRefresh, kCheck, kExpand, kCollapse, kSelect, kMove,
                                 kRotate,  kScale, kWorld,  kLocal,    kSnap,   kClear};

} // namespace aurore::editor::kit::icon
