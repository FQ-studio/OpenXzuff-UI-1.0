#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace art::dex {
enum class IntegrityError { None, TooSmall, SignatureMismatch, ChecksumMismatch };
enum class MapListError { None, MissingMap, Truncated, InvalidEntry, DuplicateType, InvalidOrder, FixedSectionMismatch };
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
struct CodeItemView {
    std::uint16_t registers_size{}, ins_size{}, outs_size{}, tries_size{};
    std::uint32_t debug_info_off{}, insns_size{};
    std::span<const std::uint8_t> instruction_bytes{};
};
class DexFile final {
public:
    DexFile(std::span<const std::uint8_t> bytes, const Header& header) noexcept
        : bytes_(bytes), header_(header) {}
    const Header& header() const noexcept { return header_; }
    std::span<const std::uint8_t> bytes() const noexcept { return bytes_; }
    // Returns the encoded MUTF-8 byte sequence; decoding and UTF-16 length
    // validation are deliberately separate from structural file parsing.
    bool string_data(std::uint32_t index, std::string_view& out) const noexcept;
    // Decodes DEX Modified UTF-8 into UTF-16 code units and validates utf16_size.
    bool string_data_utf16(std::uint32_t index, std::vector<std::uint16_t>& out) const noexcept;
    // Finds a defined method by its DEX method_idx inside one class definition.
    bool method_code(std::uint32_t class_def_index, std::uint32_t method_index,
                     CodeItemView& out) const noexcept;
private:
    std::span<const std::uint8_t> bytes_;
    Header header_{};
};
// Validates the fixed DEX header and bounds of all fixed-size ID tables.
ParseError validate(std::span<const std::uint8_t> bytes, Header& out) noexcept;
// Checks the DEX SHA-1 signature (bytes 12..31) and Adler-32 checksum (bytes 8..11).
IntegrityError verify_integrity(std::span<const std::uint8_t> bytes) noexcept;
// Validates map_list entries, uniqueness/order, and fixed-table cross references.
MapListError validate_map_list(std::span<const std::uint8_t> bytes, const Header& header) noexcept;
} // namespace art::dex
