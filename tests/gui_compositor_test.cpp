#include "openxzuff/gui/compositor.hpp"
#include "openxzuff/gui/window_manager.hpp"

#include <cassert>

int main() {
    using namespace openxzuff::gui;

    WindowManager manager;
    const auto first = manager.create_window(
        "First", Rect{10, 10, 80, 60}, Pixel{200, 20, 20, 255});
    const auto second = manager.create_window(
        "Second", Rect{30, 25, 80, 60}, Pixel{20, 200, 20, 255});
    assert(first.has_value() && second.has_value());
    assert(manager.windows().size() == 2);
    assert(manager.window_at(35, 30) == second);
    assert(manager.focus_window(*first));
    assert(manager.window_at(35, 30) == first);
    assert(manager.move_window(*first, 100, 100));
    assert(manager.resize_window(*first, 90, 70));
    assert(manager.window_at(35, 30) == second);
    assert(!manager.resize_window(*first, 0, 10));

    Framebuffer framebuffer(200, 160);
    const Pixel desktop{12, 18, 30, 255};
    Compositor compositor(desktop);
    compositor.render(manager, framebuffer);
    assert(framebuffer.pixel_at(0, 0).r == desktop.r);
    assert(framebuffer.pixel_at(35, 30).b == 112);
    assert(manager.close_window(*second));
    assert(!manager.close_window(*second));

    compositor.render(manager, framebuffer);
    assert(framebuffer.pixel_at(35, 30).r == desktop.r);
    assert(framebuffer.pixel_at(105, 105).b == 112);
    return 0;
}
