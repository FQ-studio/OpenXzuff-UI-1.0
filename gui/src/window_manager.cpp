#include "openxzuff/gui/window_manager.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

namespace openxzuff::gui {

std::optional<std::uint32_t> WindowManager::create_window(
    std::string title, Rect bounds, Pixel background) {
    if (bounds.width == 0 || bounds.height == 0 ||
        next_id_ == std::numeric_limits<std::uint32_t>::max()) {
        return std::nullopt;
    }

    const auto id = next_id_++;
    windows_.push_back(Window{id, std::move(title), bounds, background, true});
    return id;
}

bool WindowManager::close_window(std::uint32_t id) noexcept {
    const auto it = std::find_if(windows_.begin(), windows_.end(),
        [id](const Window& window) { return window.id == id; });
    if (it == windows_.end()) return false;
    windows_.erase(it);
    return true;
}

bool WindowManager::focus_window(std::uint32_t id) noexcept {
    const auto it = std::find_if(windows_.begin(), windows_.end(),
        [id](const Window& window) { return window.id == id; });
    if (it == windows_.end()) return false;
    if (std::next(it) == windows_.end()) return true;
    Window focused = std::move(*it);
    windows_.erase(it);
    windows_.push_back(std::move(focused));
    return true;
}

bool WindowManager::move_window(std::uint32_t id, std::int32_t x,
                                std::int32_t y) noexcept {
    for (auto& window : windows_) {
        if (window.id == id) {
            window.bounds.x = x;
            window.bounds.y = y;
            return true;
        }
    }
    return false;
}

bool WindowManager::resize_window(std::uint32_t id, std::uint32_t width,
                                 std::uint32_t height) noexcept {
    if (width == 0 || height == 0) return false;
    for (auto& window : windows_) {
        if (window.id == id) {
            window.bounds.width = width;
            window.bounds.height = height;
            return true;
        }
    }
    return false;
}

std::optional<std::uint32_t> WindowManager::window_at(
    std::int32_t x, std::int32_t y) const noexcept {
    for (auto it = windows_.rbegin(); it != windows_.rend(); ++it) {
        if (!it->visible) continue;
        const auto left = static_cast<std::int64_t>(it->bounds.x);
        const auto top = static_cast<std::int64_t>(it->bounds.y);
        const auto right = left + it->bounds.width;
        const auto bottom = top + it->bounds.height;
        if (x >= left && x < right && y >= top && y < bottom) return it->id;
    }
    return std::nullopt;
}

const std::vector<Window>& WindowManager::windows() const noexcept {
    return windows_;
}

} // namespace openxzuff::gui
