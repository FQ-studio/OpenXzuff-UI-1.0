#include "art/dex/file.h"
#include <limits>

namespace art::dex {
namespace {
std::uint32_t u32(std::span<const std::uint8_t> b, std::size_t p) noexcept {
    return static_cast<std::uint32_t>(b[p]) |
        (static_cast<std::uint32_t>(b[p+1]) << 8U) |
        (static_cast<std::uint32_t>(b[p+2]) << 16U) |
        (static_cast<std::uint32_t>(b[p+3]) << 24U);
}
bool section_ok(std::uint32_t count, std::uint32_t off, std::uint32_t width,
                std::uint32_t file_size) noexcept {
    if (count == 0) return off == 0;
    if (off == 0 || off > file_size) return false;
    const std::uint64_t end = static_cast<std::uint64_t>(off) +
        static_cast<std::uint64_t>(count) * width;
    return end <= file_size;
}
}
ParseError validate(std::span<const std::uint8_t> b, Header& h) noexcept {
    if (b.size() < 0x70) return ParseError::TooSmall;
    if (b[0]!='d'||b[1]!='e'||b[2]!='x'||b[3]!='\n'||b[7]!=0) return ParseError::BadMagic;
    if (!(b[4]=='0' && b[5]=='3' && (b[6]=='5'||b[6]=='7'||b[6]=='8'||b[6]=='9'))) return ParseError::UnsupportedVersion;
    h.file_size=u32(b,32); h.header_size=u32(b,36); h.endian_tag=u32(b,40); h.map_off=u32(b,52);
    h.string_ids_size=u32(b,56); h.string_ids_off=u32(b,60);
    h.type_ids_size=u32(b,64); h.type_ids_off=u32(b,68);
    h.proto_ids_size=u32(b,72); h.proto_ids_off=u32(b,76);
    h.field_ids_size=u32(b,80); h.field_ids_off=u32(b,84);
    h.method_ids_size=u32(b,88); h.method_ids_off=u32(b,92);
    h.class_defs_size=u32(b,96); h.class_defs_off=u32(b,100);
    h.data_size=u32(b,104); h.data_off=u32(b,108);
    if (h.header_size != 0x70) return ParseError::BadHeaderSize;
    if (h.endian_tag != 0x12345678U) return ParseError::BadEndianTag;
    if (h.file_size != b.size()) return ParseError::FileSizeMismatch;
    if (!section_ok(h.string_ids_size,h.string_ids_off,4,h.file_size) ||
        !section_ok(h.type_ids_size,h.type_ids_off,4,h.file_size) ||
        !section_ok(h.proto_ids_size,h.proto_ids_off,12,h.file_size) ||
        !section_ok(h.field_ids_size,h.field_ids_off,8,h.file_size) ||
        !section_ok(h.method_ids_size,h.method_ids_off,8,h.file_size) ||
        !section_ok(h.class_defs_size,h.class_defs_off,32,h.file_size))
        return ParseError::SectionOutOfBounds;
    if ((h.data_size==0 && h.data_off!=0) ||
        (h.data_size!=0 && (h.data_off < h.header_size ||
         static_cast<std::uint64_t>(h.data_off)+h.data_size > h.file_size)))
        return ParseError::SectionOutOfBounds;
    if (h.map_off!=0 && (h.map_off < h.data_off ||
        static_cast<std::uint64_t>(h.map_off)+4 > h.file_size))
        return ParseError::SectionOutOfBounds;
    return ParseError::None;
}
bool DexFile::string_data(std::uint32_t index, std::string_view& out) const noexcept {
    out={};
    if (index >= header_.string_ids_size) return false;
    const std::size_t id_pos=header_.string_ids_off+static_cast<std::size_t>(index)*4;
    std::size_t p=u32(bytes_,id_pos);
    if (p < header_.data_off || p >= bytes_.size()) return false;
    // Skip utf16_size ULEB128, rejecting overlong/overflowing encodings.
    unsigned shift=0; std::uint32_t utf16_size=0;
    for (unsigned n=0;n<5;++n) {
        if (p>=bytes_.size()) return false;
        const std::uint8_t byte=bytes_[p++];
        if (shift==28 && (byte&0x70U)!=0) return false;
        utf16_size |= static_cast<std::uint32_t>(byte&0x7fU)<<shift;
        if ((byte&0x80U)==0) {
            const std::size_t start=p;
            while (p<bytes_.size() && bytes_[p]!=0) ++p;
            if (p==bytes_.size()) return false;
            out=std::string_view(reinterpret_cast<const char*>(bytes_.data()+start),p-start);
            (void)utf16_size; // MUTF-8 decoding/UTF-16 length verification is a verifier-stage check.
            return true;
        }
        shift+=7;
    }
    return false;
}
} // namespace art::dex
