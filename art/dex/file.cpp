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
namespace {
bool read_uleb(std::span<const std::uint8_t> b, std::size_t& p, std::uint32_t& value) noexcept {
    value=0;
    for(unsigned n=0;n<5;++n) {
        if(p>=b.size()) return false;
        const std::uint8_t byte=b[p++];
        if(n==4 && (byte&0xf0U)!=0) return false;
        value |= static_cast<std::uint32_t>(byte&0x7fU) << (n*7U);
        if((byte&0x80U)==0) return true;
    }
    return false;
}
bool skip_fields(std::span<const std::uint8_t> b, std::size_t& p, std::uint32_t count) noexcept {
    std::uint32_t ignored{};
    for(std::uint32_t i=0;i<count;++i)
        if(!read_uleb(b,p,ignored)||!read_uleb(b,p,ignored)) return false;
    return true;
}
}
bool DexFile::method_code(std::uint32_t class_def_index, std::uint32_t method_index,
                          CodeItemView& out) const noexcept {
    out={};
    if(class_def_index>=header_.class_defs_size) return false;
    if(method_index>=header_.method_ids_size) return false;
    const std::size_t cp=header_.class_defs_off+static_cast<std::size_t>(class_def_index)*32U;
    const std::uint32_t owner_class=u32(bytes_,cp);
    const std::size_t mp=header_.method_ids_off+static_cast<std::size_t>(method_index)*8U;
    const std::uint16_t method_owner=static_cast<std::uint16_t>(bytes_[mp] | (static_cast<std::uint16_t>(bytes_[mp+1])<<8U));
    if(owner_class!=method_owner) return false;
    const std::uint64_t data_end=static_cast<std::uint64_t>(header_.data_off)+header_.data_size;
    const std::uint32_t data_off=u32(bytes_,cp+24U);
    if(header_.data_size==0 || data_off==0 || data_off<header_.data_off || data_off>=data_end) return false;
    std::size_t p=data_off;
    std::uint32_t sf{}, inf{}, dm{}, vm{};
    if(!read_uleb(bytes_,p,sf)||!read_uleb(bytes_,p,inf)||
       !read_uleb(bytes_,p,dm)||!read_uleb(bytes_,p,vm)||
       !skip_fields(bytes_,p,sf)||!skip_fields(bytes_,p,inf)) return false;
    if(static_cast<std::uint64_t>(dm)+vm>header_.method_ids_size) return false;
    for(unsigned list=0;list<2;++list) {
        const std::uint32_t count=list==0?dm:vm;
        std::uint32_t index=0;
        for(std::uint32_t i=0;i<count;++i) {
            std::uint32_t diff{}, access{}, code_off{};
            if(!read_uleb(bytes_,p,diff)||!read_uleb(bytes_,p,access)||
               !read_uleb(bytes_,p,code_off)||
               diff>std::numeric_limits<std::uint32_t>::max()-index) return false;
            index+=diff;
            if(index>=header_.method_ids_size) return false;
            if(index!=method_index) continue;
            (void)access;
            if(code_off==0 || code_off<header_.data_off || code_off>=data_end ||
               (code_off&3U)!=0 || code_off>bytes_.size() ||
               bytes_.size()-code_off<16U || static_cast<std::uint64_t>(code_off)+16U>data_end) return false;
            const auto u16=[&](std::size_t q) {
                return static_cast<std::uint16_t>(bytes_[q] |
                    (static_cast<std::uint16_t>(bytes_[q+1])<<8U));
            };
            const std::uint16_t regs=u16(code_off), ins=u16(code_off+2U);
            const std::uint16_t outs=u16(code_off+4U), tries=u16(code_off+6U);
            const std::uint32_t debug=u32(bytes_,code_off+8U);
            const std::uint32_t insns=u32(bytes_,code_off+12U);
            const std::uint64_t nbytes=static_cast<std::uint64_t>(insns)*2U;
            if(ins>regs || nbytes>bytes_.size()-(code_off+16U) ||
               static_cast<std::uint64_t>(code_off)+16U+nbytes>data_end) return false;
            out={regs,ins,outs,tries,debug,insns,
                 bytes_.subspan(code_off+16U,static_cast<std::size_t>(nbytes))};
            return true;
        }
    }
    return false;
}
bool DexFile::string_data(std::uint32_t index, std::string_view& out) const noexcept {
    out={};
    if (index >= header_.string_ids_size) return false;
    const std::size_t id_pos=header_.string_ids_off+static_cast<std::size_t>(index)*4;
    std::size_t p=u32(bytes_,id_pos);
    const std::uint64_t data_end=static_cast<std::uint64_t>(header_.data_off)+header_.data_size;
    if (header_.data_size==0 || p < header_.data_off || p >= data_end) return false;
    // Skip utf16_size ULEB128, rejecting overlong/overflowing encodings.
    unsigned shift=0; std::uint32_t utf16_size=0;
    for (unsigned n=0;n<5;++n) {
        if (p>=data_end) return false;
        const std::uint8_t byte=bytes_[p++];
        if (shift==28 && (byte&0x70U)!=0) return false;
        utf16_size |= static_cast<std::uint32_t>(byte&0x7fU)<<shift;
        if ((byte&0x80U)==0) {
            const std::size_t start=p;
            while (p<data_end && bytes_[p]!=0) ++p;
            if (p==data_end) return false;
            out=std::string_view(reinterpret_cast<const char*>(bytes_.data()+start),p-start);
            (void)utf16_size; // MUTF-8 decoding/UTF-16 length verification is a verifier-stage check.
            return true;
        }
        shift+=7;
    }
    return false;
}

bool DexFile::string_data_utf16(std::uint32_t index, std::vector<std::uint16_t>& out) const noexcept {
    out.clear();
    if(index>=header_.string_ids_size) return false;
    const std::size_t id_pos=header_.string_ids_off+static_cast<std::size_t>(index)*4U;
    std::size_t p=u32(bytes_,id_pos);
    const std::uint64_t data_end=static_cast<std::uint64_t>(header_.data_off)+header_.data_size;
    if(header_.data_size==0 || p<header_.data_off || p>=data_end) return false;
    std::uint32_t expected=0;
    bool terminated=false;
    for(unsigned n=0;n<5;++n) {
        if(p>=data_end) return false;
        const std::uint8_t b=bytes_[p++];
        if(n==4 && (b&0xf0U)!=0) return false;
        expected|=static_cast<std::uint32_t>(b&0x7fU)<<(n*7U);
        if((b&0x80U)==0) { terminated=true; break; }
    }
    if(!terminated) return false;
    try {
        out.reserve(expected);
        std::uint32_t units=0;
        while(p<data_end && bytes_[p]!=0) {
            const std::uint8_t a=bytes_[p++];
            std::uint16_t value=0;
            if(a>=0x01U && a<=0x7fU) {
                value=a;
            } else if(a>=0xc0U && a<=0xdfU) {
                if(p>=data_end) { out.clear(); return false; }
                const std::uint8_t b=bytes_[p++];
                if((b&0xc0U)!=0x80U) { out.clear(); return false; }
                value=static_cast<std::uint16_t>(((a&0x1fU)<<6U)|(b&0x3fU));
                if(value==0) {
                    if(a!=0xc0U || b!=0x80U) { out.clear(); return false; }
                } else if(value<0x80U) { out.clear(); return false; }
            } else if(a>=0xe0U && a<=0xefU) {
                if(data_end-p<2U) { out.clear(); return false; }
                const std::uint8_t b=bytes_[p++], d=bytes_[p++];
                if((b&0xc0U)!=0x80U || (d&0xc0U)!=0x80U) { out.clear(); return false; }
                value=static_cast<std::uint16_t>(((a&0x0fU)<<12U)|((b&0x3fU)<<6U)|(d&0x3fU));
                if(value<0x800U) { out.clear(); return false; }
            } else {
                out.clear(); return false;
            }
            out.push_back(value);
            ++units;
        }
        if(p>=data_end || bytes_[p]!=0 || units!=expected) { out.clear(); return false; }
        return true;
    } catch(...) {
        out.clear();
        return false;
    }
}
} // namespace art::dex
