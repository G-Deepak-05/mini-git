#pragma once
#include <QString>

namespace minigit::ui {

constexpr const char* kBackground = "#1b1d23";
constexpr const char* kSurface = "#22252c";
constexpr const char* kSurfaceAlt = "#2a2e37";
constexpr const char* kBorder = "#383c46";
constexpr const char* kText = "#e6e8ee";
constexpr const char* kTextMuted = "#9aa0ac";
constexpr const char* kAccent = "#5b8cff";
constexpr const char* kAccentHover = "#7aa2ff";
constexpr const char* kAdded = "#4fbf67";
constexpr const char* kModified = "#e0a63a";
constexpr const char* kDeleted = "#e05555";

QString stylesheet();

} // namespace minigit::ui
