#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
namespace art::package::detail {
bool validate_apk_signing_block(std::span<const std::uint8_t>, std::size_t) noexcept;
}
