#pragma once
#include "Draw.h"
#include <memory>
namespace glass::ui {
// The desktop compositor samples the backdrop. GLASS has no CPU copy of the page.
class Backdrop {
    struct Impl;
    std::unique_ptr<Impl> state;
public:
    Backdrop();
    ~Backdrop();
    bool create(HWND owner);
    HWND hwnd() const;
    void hide();
    bool place(RECT window, const std::vector<std::pair<FRect,float>>& masks,float scale);
};
} // namespace glass::ui
