#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace art::dex {
enum class ParseError {
    None, TooSmall, BadMagic, UnsupportedVersion, BadHeaderSize,
    BadEndianTag, FileSizeMismatch, SectionOutOfBounds
};
struct Header {
    std::uint32_t file_size{}, header_size{}, endian_tag{}, map_off{};
    std::uint32_t string_ids_size{}, string_ids_off{};
    std::uint32_t type_ids_size{}, type_ids_off{};
    std::uint32_t proto_ids_size{}, proto_ids_off{};
    std::uint32_t field_ids_size{}, field_ids_off{};
    std::uint32_t method_ids_size{}, method_ids_off{};
    std::uint32_t class_defs_size{}, class_defs_off{};
    std::uint32_t data_size{}, data_off{};
};
// Non-owning view. The source byte buffer must outlive this object.
class DexFile final {
public:
    DexFile(std::span<const std::uint8_t> bytes, const Header& header) noexcept
        : bytes_(bytes), header_(header) {}
    const Header& header() const noexcept { return header_; }
    std::span<const std::uint8_t> bytes() const noexcept { return bytes_; }
    // Returns the encoded MUTF-8 byte sequence; decoding and UTF-16 length
    // validation are deliberately separate from structural file parsing.
    bool string_data(std::uint32_t index, std::string_view& out) const noexcept;
private:
    std::span<const std::uint8_t> bytes_;
    Header header_{};
};
// Validates the fixed DEX header and bounds of all fixed-size ID tables.
ParseError validate(std::span<const std::uint8_t> bytes, Header& out) noexcept;
} // namespace art::dex
