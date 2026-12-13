#pragma once

#include "openxzuff/gui/framebuffer.hpp"
#include "openxzuff/gui/window_manager.hpp"

namespace openxzuff::gui {

class Compositor {
public:
    explicit Compositor(Pixel desktop_color = Pixel{12, 18, 30, 255}) noexcept;
    void render(const WindowManager& manager, Framebuffer& target) const noexcept;

private:
    Pixel desktop_color_;
};

} // namespace openxzuff::gui
