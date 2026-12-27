#pragma once
#include "BrowserCommands.h"
#include "core/Model.h"

namespace glass {
struct Window;
namespace helly {
// Apply an explicitly parsed, typed local browser preference. No page
// context, model call, arbitrary setting name or user account is accessed.
struct BrowserSettingResult {
    bool success{};
    Str message;
    bool changed{};
};
std::optional<BrowserSettingResult> applyBrowserSetting(Window& window, const BrowserCommand& command);
}
}
