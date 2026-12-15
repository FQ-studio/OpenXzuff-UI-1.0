#pragma once
#include "art/gc/heap.h"
#include <string>
#include <string_view>

namespace art::libcore {
class String final : public gc::Object {
public:
    explicit String(std::string value) : value_(std::move(value)) {}
    std::string_view utf8() const noexcept { return value_; }
    std::size_t length_bytes() const noexcept { return value_.size(); }
    bool equals(const String& other) const noexcept { return value_ == other.value_; }
private:
    std::string value_;
};
} // namespace art::libcore
