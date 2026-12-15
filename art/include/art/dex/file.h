#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace art::dex {
enum class ParseError {
    None, TooSmall, BadMagic, UnsupportedVersion, BadHeaderSize,
    BadEndianTag, FileSizeMismatch, SectionOutOfBounds, InvalidStringIndex,
    InvalidStringData, InvalidUleb128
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
struct ParseResult;
class DexFile final {
public:
    static ParseResult open(std::span<const std::uint8_t> bytes) noexcept;
    const Header& header() const noexcept { return header_; }
    std::span<const std::uint8_t> bytes() const noexcept { return bytes_; }
    bool string_data(std::uint32_t index, std::string_view& out) const noexcept;
private:
    DexFile(std::span<const std::uint8_t> bytes, Header header) noexcept : bytes_(bytes), header_(header) {}
    std::span<const std::uint8_t> bytes_;
    Header header_{};
};
struct ParseResult {
    ParseError error{ParseError::None};
    DexFile* unused{}; // Reserved: use file storage returned by open_owned in a later API.
    bool valid() const noexcept { return error == ParseError::None; }
};
// Parse and validate the complete fixed header and all fixed-size ID tables.
// The input storage must outlive the DexFile view.
ParseError validate(std::span<const std::uint8_t> bytes, Header& out) noexcept;
} // namespace art::dex
