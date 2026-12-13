#include "openxzuff/gui/compositor.hpp"

#include <algorithm>
#include <cstdint>

namespace openxzuff::gui {
namespace {

void fill_rect(Framebuffer& target, std::int64_t x, std::int64_t y,
               std::uint32_t width, std::uint32_t height, Pixel color) noexcept {
    const auto left = std::max<std::int64_t>(0, x);
    const auto top = std::max<std::int64_t>(0, y);
    const auto right = std::min<std::int64_t>(
        static_cast<std::int64_t>(target.width()), x + width);
    const auto bottom = std::min<std::int64_t>(
        static_cast<std::int64_t>(target.height()), y + height);
    for (auto py = top; py < bottom; ++py) {
        for (auto px = left; px < right; ++px) {
            target.set_pixel(static_cast<std::size_t>(px),
                             static_cast<std::size_t>(py), color);
        }
    }
}

} // namespace

Compositor::Compositor(Pixel desktop_color) noexcept
    : desktop_color_(desktop_color) {}

void Compositor::render(const WindowManager& manager,
                        Framebuffer& target) const noexcept {
    target.clear(desktop_color_);

    constexpr std::uint32_t border = 2;
    constexpr std::uint32_t titlebar_height = 24;
    const Pixel border_color{78, 94, 122, 255};
    const Pixel titlebar_color{31, 67, 112, 255};

    for (const auto& window : manager.windows()) {
        if (!window.visible) continue;
        const auto x = static_cast<std::int64_t>(window.bounds.x);
        const auto y = static_cast<std::int64_t>(window.bounds.y);
        const auto width = window.bounds.width;
        const auto height = window.bounds.height;
        fill_rect(target, x, y, width, height, border_color);
        if (width <= border * 2 || height <= border * 2) continue;

        fill_rect(target, x + border, y + border,
                  width - border * 2, height - border * 2, window.background);
        const auto inner_width = width - border * 2;
        const auto bar_height = std::min(titlebar_height, height - border * 2);
        fill_rect(target, x + border, y + border,
                  inner_width, bar_height, titlebar_color);
    }
}

} // namespace openxzuff::gui
