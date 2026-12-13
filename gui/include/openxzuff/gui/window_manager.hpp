#pragma once

#include "openxzuff/gui/framebuffer.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace openxzuff::gui {

struct Rect {
    std::int32_t x{};
    std::int32_t y{};
    std::uint32_t width{};
    std::uint32_t height{};
};

struct Window {
    std::uint32_t id{};
    std::string title;
    Rect bounds;
    Pixel background{32, 38, 52, 255};
    bool visible{true};
};

class WindowManager {
public:
    std::optional<std::uint32_t> create_window(
        std::string title, Rect bounds,
        Pixel background = Pixel{32, 38, 52, 255});
    bool close_window(std::uint32_t id) noexcept;
    bool focus_window(std::uint32_t id) noexcept;
    bool move_window(std::uint32_t id, std::int32_t x, std::int32_t y) noexcept;
    bool resize_window(std::uint32_t id, std::uint32_t width,
                       std::uint32_t height) noexcept;
    std::optional<std::uint32_t> window_at(std::int32_t x,
                                           std::int32_t y) const noexcept;
    const std::vector<Window>& windows() const noexcept;

private:
    std::vector<Window> windows_;
    std::uint32_t next_id_{1};
};

} // namespace openxzuff::gui
