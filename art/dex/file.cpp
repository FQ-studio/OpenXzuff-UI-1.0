#include "art/dex/file.h"
#include <array>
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
    if (h.map_off!=0 && (h.data_size==0 || (h.map_off&3U)!=0 ||
        h.map_off < h.data_off ||
        static_cast<std::uint64_t>(h.map_off)+4U >
            static_cast<std::uint64_t>(h.data_off)+h.data_size))
        return ParseError::SectionOutOfBounds;
    return ParseError::None;
}


MapListError validate_map_list(std::span<const std::uint8_t> bytes, const Header& h) noexcept {
    if(h.map_off==0) return MapListError::MissingMap;
    if((h.map_off&3U)!=0 || h.map_off>bytes.size() || bytes.size()-h.map_off<4U)
        return MapListError::Truncated;
    const std::uint32_t count=u32(bytes,h.map_off);
    const std::size_t available=(bytes.size()-h.map_off-4U)/12U;
    if(count==0 || count>available) return MapListError::Truncated;
    std::array<std::uint16_t,256> seen{};
    std::size_t seen_count=0;
    std::uint32_t previous_offset=0;
    bool first=true;
    bool saw_map=false;
    bool saw_header=false;
    bool saw_strings=false, saw_types=false, saw_protos=false;
    bool saw_fields=false, saw_methods=false, saw_classes=false;
    for(std::uint32_t i=0;i<count;++i) {
        const std::size_t p=static_cast<std::size_t>(h.map_off)+4U+static_cast<std::size_t>(i)*12U;
        const std::uint16_t type=static_cast<std::uint16_t>(bytes[p] |
            (static_cast<std::uint16_t>(bytes[p+1])<<8U));
        const std::uint16_t unused=static_cast<std::uint16_t>(bytes[p+2] |
            (static_cast<std::uint16_t>(bytes[p+3])<<8U));
        const std::uint32_t size=u32(bytes,p+4U), offset=u32(bytes,p+8U);
        if(unused!=0 || size==0 || offset>=bytes.size()) return MapListError::InvalidEntry;
        if(!first && offset<previous_offset) return MapListError::InvalidOrder;
        first=false; previous_offset=offset;
        for(std::size_t j=0;j<seen_count;++j)
            if(seen[j]==type) return MapListError::DuplicateType;
        if(seen_count>=seen.size()) return MapListError::InvalidEntry;
        seen[seen_count++]=type;
        const auto fixed=[&](std::uint32_t expected_size,std::uint32_t expected_offset) noexcept {
            return size==expected_size && offset==expected_offset;
        };
        switch(type) {
        case 0x0000:
            if(!fixed(1,0)) return MapListError::FixedSectionMismatch;
            saw_header=true; break;
        case 0x0001:
            if(!fixed(h.string_ids_size,h.string_ids_off)) return MapListError::FixedSectionMismatch;
            saw_strings=true; break;
        case 0x0002:
            if(!fixed(h.type_ids_size,h.type_ids_off)) return MapListError::FixedSectionMismatch;
            saw_types=true; break;
        case 0x0003:
            if(!fixed(h.proto_ids_size,h.proto_ids_off)) return MapListError::FixedSectionMismatch;
            saw_protos=true; break;
        case 0x0004:
            if(!fixed(h.field_ids_size,h.field_ids_off)) return MapListError::FixedSectionMismatch;
            saw_fields=true; break;
        case 0x0005:
            if(!fixed(h.method_ids_size,h.method_ids_off)) return MapListError::FixedSectionMismatch;
            saw_methods=true; break;
        case 0x0006:
            if(!fixed(h.class_defs_size,h.class_defs_off)) return MapListError::FixedSectionMismatch;
            saw_classes=true; break;
        case 0x1000:
            if(!fixed(1,h.map_off)) return MapListError::FixedSectionMismatch;
            saw_map=true; break;
        default:
            if(offset<h.data_off || static_cast<std::uint64_t>(offset)>=
               static_cast<std::uint64_t>(h.data_off)+h.data_size)
                return MapListError::InvalidEntry;
            break;
        }
    }
    if(!saw_map || !saw_header ||
       (h.string_ids_size!=0&&!saw_strings) ||
       (h.type_ids_size!=0&&!saw_types) ||
       (h.proto_ids_size!=0&&!saw_protos) ||
       (h.field_ids_size!=0&&!saw_fields) ||
       (h.method_ids_size!=0&&!saw_methods) ||
       (h.class_defs_size!=0&&!saw_classes))
        return MapListError::FixedSectionMismatch;
    return MapListError::None;
}

IntegrityError verify_integrity(std::span<const std::uint8_t> bytes) noexcept {
    if(bytes.size()<0x70U) return IntegrityError::TooSmall;
    std::array<std::uint32_t,5> state{0x67452301U,0xefcdab89U,0x98badcfeU,0x10325476U,0xc3d2e1f0U};
    const auto data=bytes.subspan(32U);
    const std::uint64_t bit_length=static_cast<std::uint64_t>(data.size())*8U;
    const std::size_t blocks=(data.size()+9U+63U)/64U;
    for(std::size_t block=0;block<blocks;++block) {
        std::array<std::uint8_t,64> chunk{};
        const std::size_t base=block*64U;
        for(std::size_t i=0;i<64U;++i) {
            const std::size_t pos=base+i;
            if(pos<data.size()) chunk[i]=data[pos];
            else if(pos==data.size()) chunk[i]=0x80U;
        }
        if(block==blocks-1U) {
            for(unsigned i=0;i<8U;++i)
                chunk[56U+i]=static_cast<std::uint8_t>(bit_length>>((7U-i)*8U));
        }
        std::array<std::uint32_t,80> w{};
        for(unsigned i=0;i<16U;++i) {
            const std::size_t p=i*4U;
            w[i]=(static_cast<std::uint32_t>(chunk[p])<<24U)|
                 (static_cast<std::uint32_t>(chunk[p+1])<<16U)|
                 (static_cast<std::uint32_t>(chunk[p+2])<<8U)|chunk[p+3];
        }
        for(unsigned i=16U;i<80U;++i) {
            const std::uint32_t v=w[i-3U]^w[i-8U]^w[i-14U]^w[i-16U];
            w[i]=(v<<1U)|(v>>31U);
        }
        std::uint32_t a=state[0],b=state[1],d=state[3],e=state[4],cc=state[2];
        for(unsigned i=0;i<80U;++i) {
            std::uint32_t f=0,k=0;
            if(i<20U) { f=(b&cc)|((~b)&d); k=0x5a827999U; }
            else if(i<40U) { f=b^cc^d; k=0x6ed9eba1U; }
            else if(i<60U) { f=(b&cc)|(b&d)|(cc&d); k=0x8f1bbcdcU; }
            else { f=b^cc^d; k=0xca62c1d6U; }
            const std::uint32_t rot=(a<<5U)|(a>>27U);
            const std::uint32_t temp=rot+f+e+k+w[i];
            e=d; d=cc; cc=(b<<30U)|(b>>2U); b=a; a=temp;
        }
        state[0]+=a; state[1]+=b; state[2]+=cc; state[3]+=d; state[4]+=e;
    }
    std::array<std::uint8_t,20> signature{};
    for(unsigned i=0;i<5U;++i)
        for(unsigned j=0;j<4U;++j)
            signature[i*4U+j]=static_cast<std::uint8_t>(state[i]>>((3U-j)*8U));
    for(std::size_t i=0;i<signature.size();++i)
        if(bytes[12U+i]!=signature[i]) return IntegrityError::SignatureMismatch;
    std::uint32_t a=1U,b=0U;
    for(std::size_t i=12U;i<bytes.size();++i) {
        a=(a+bytes[i])%65521U;
        b=(b+a)%65521U;
    }
    const std::uint32_t checksum=(b<<16U)|a;
    if(u32(bytes,8U)!=checksum) return IntegrityError::ChecksumMismatch;
    return IntegrityError::None;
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
bool read_sleb(std::span<const std::uint8_t> b, std::size_t& p, std::int32_t& value) noexcept {
    std::int64_t result=0;
    unsigned shift=0;
    std::uint8_t byte=0;
    for(unsigned n=0;n<5U;++n) {
        if(p>=b.size()) return false;
        byte=b[p++];
        result|=static_cast<std::int64_t>(byte&0x7fU)<<shift;
        shift+=7U;
        if((byte&0x80U)==0) {
            if((byte&0x40U)!=0U && shift<64U) result|=-(std::int64_t{1}<<shift);
            if(result<std::numeric_limits<std::int32_t>::min() ||
               result>std::numeric_limits<std::int32_t>::max()) return false;
            value=static_cast<std::int32_t>(result);
            return true;
        }
    }
    return false;
}
bool valid_string_p1(std::uint32_t index_p1,const Header& h) noexcept {
    return index_p1==0 || index_p1-1U<h.string_ids_size;
}
bool valid_type_p1(std::uint32_t index_p1,const Header& h) noexcept {
    return index_p1==0 || index_p1-1U<h.type_ids_size;
}
bool validate_debug_info(std::span<const std::uint8_t> b,std::uint32_t off,
                         const Header& h,std::uint16_t registers,
                         std::uint32_t insns_size) noexcept {
    if(off<h.data_off || off>=static_cast<std::uint64_t>(h.data_off)+h.data_size) return false;
    std::size_t p=off;
    std::uint32_t line_start{},parameters{};
    if(!read_uleb(b,p,line_start)||line_start>static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())||
       !read_uleb(b,p,parameters)||parameters>b.size()-p) return false;
    for(std::uint32_t i=0;i<parameters;++i) {
        std::uint32_t name{};
        if(!read_uleb(b,p,name)||!valid_string_p1(name,h)) return false;
    }
    std::uint64_t address=0;
    std::int64_t line=line_start;
    while(p<b.size()) {
        const std::uint8_t opcode=b[p++];
        std::uint32_t a{},d{};
        std::int32_t signed_value{};
        switch(opcode) {
        case 0x00: return true; // DBG_END_SEQUENCE
        case 0x01: // DBG_ADVANCE_PC
            if(!read_uleb(b,p,a) || address+a>insns_size) return false;
            address+=a; break;
        case 0x02: // DBG_ADVANCE_LINE
            if(!read_sleb(b,p,signed_value)) return false;
            line+=signed_value;
            if(line<std::numeric_limits<std::int32_t>::min() ||
               line>std::numeric_limits<std::int32_t>::max()) return false;
            break;
        case 0x03: // DBG_START_LOCAL
        case 0x04: // DBG_START_LOCAL_EXTENDED
            if(!read_uleb(b,p,a)||a>=registers ||
               !read_uleb(b,p,d)||!valid_string_p1(d,h)) return false;
            if(!read_uleb(b,p,d)||!valid_type_p1(d,h)) return false;
            if(opcode==0x04 && (!read_uleb(b,p,d)||!valid_string_p1(d,h))) return false;
            break;
        case 0x05: // DBG_END_LOCAL
        case 0x06: // DBG_RESTART_LOCAL
            if(!read_uleb(b,p,a)||a>=registers) return false;
            break;
        case 0x07: // DBG_SET_PROLOGUE_END
        case 0x08: // DBG_SET_EPILOGUE_BEGIN
            break;
        case 0x09: // DBG_SET_FILE
            if(!read_uleb(b,p,a)||!valid_string_p1(a,h)) return false;
            break;
        default: { // special opcode: advance address and line
            const std::uint32_t adjusted=static_cast<std::uint32_t>(opcode)-0x0aU;
            address+=adjusted/15U;
            line+=-4+static_cast<std::int32_t>(adjusted%15U);
            if(address>insns_size || line<std::numeric_limits<std::int32_t>::min() ||
               line>std::numeric_limits<std::int32_t>::max()) return false;
            break;
        }
        }
    }
    return false; // sequence must terminate with DBG_END_SEQUENCE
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
    const auto data_bytes=bytes_.first(static_cast<std::size_t>(data_end));
    std::size_t p=data_off;
    std::uint32_t sf{}, inf{}, dm{}, vm{};
    if(!read_uleb(data_bytes,p,sf)||!read_uleb(data_bytes,p,inf)||
       !read_uleb(data_bytes,p,dm)||!read_uleb(data_bytes,p,vm)||
       !skip_fields(data_bytes,p,sf)||!skip_fields(data_bytes,p,inf)) return false;
    if(static_cast<std::uint64_t>(dm)+vm>header_.method_ids_size) return false;
    for(unsigned list=0;list<2;++list) {
        const std::uint32_t count=list==0?dm:vm;
        std::uint32_t index=0;
        for(std::uint32_t i=0;i<count;++i) {
            std::uint32_t diff{}, access{}, code_off{};
            if(!read_uleb(data_bytes,p,diff)||!read_uleb(data_bytes,p,access)||
               !read_uleb(data_bytes,p,code_off)||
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
            if(debug!=0 && !validate_debug_info(data_bytes,debug,header_,regs,insns)) return false;

            // Validate the complete try table and encoded catch-handler list before
            // exposing this code item to the interpreter.
            if(tries!=0) {
                std::uint64_t tries_pos=static_cast<std::uint64_t>(code_off)+16U+nbytes;
                if((insns&1U)!=0) tries_pos+=2U; // code_item alignment padding
                const std::uint64_t tries_bytes=static_cast<std::uint64_t>(tries)*8U;
                if(tries_pos>data_end || tries_bytes>data_end-tries_pos) return false;
                const std::size_t handlers_pos=static_cast<std::size_t>(tries_pos+tries_bytes);
                std::size_t hp=handlers_pos;
                std::uint32_t handler_count{};
                if(!read_uleb(data_bytes,hp,handler_count) || handler_count==0) return false;
                const auto get16=[&](std::size_t q) noexcept {
                    return static_cast<std::uint16_t>(bytes_[q] |
                        (static_cast<std::uint16_t>(bytes_[q+1U])<<8U));
                };
                const auto read_sleb_bounded=[&](std::size_t& q,std::int32_t& value) noexcept {
                    std::uint32_t raw=0; unsigned shift=0; std::uint8_t byte=0;
                    for(unsigned n=0;n<5U;++n) {
                        if(q>=data_bytes.size()) return false;
                        byte=data_bytes[q++];
                        if(n==4U && (byte&0x70U)!=0U && (byte&0x70U)!=0x70U) return false;
                        raw|=static_cast<std::uint32_t>(byte&0x7fU)<<shift;
                        shift+=7U;
                        if((byte&0x80U)==0) {
                            if(shift<32U && (byte&0x40U)!=0) raw|=(~0U)<<shift;
                            value=static_cast<std::int32_t>(raw);
                            return true;
                        }
                    }
                    return false;
                };
                for(std::uint32_t t=0;t<tries;++t) {
                    const std::size_t tp=static_cast<std::size_t>(tries_pos)+static_cast<std::size_t>(t)*8U;
                    const std::uint32_t start=u32(bytes_,tp);
                    const std::uint16_t length=get16(tp+4U), handler_off=get16(tp+6U);
                    if(length==0 || start>=insns || static_cast<std::uint64_t>(start)+length>insns)
                        return false;
                    // The handler offset is relative to the encoded handler-list start.
                    if(handler_off>=data_end-handlers_pos) return false;
                }
                for(std::uint32_t hidx=0;hidx<handler_count;++hidx) {
                    const std::size_t handler_start=hp-handlers_pos;
                    for(std::uint32_t t=0;t<tries;++t) {
                        const std::size_t tp=static_cast<std::size_t>(tries_pos)+static_cast<std::size_t>(t)*8U;
                        if(get16(tp+6U)==handler_start) break;
                        if(t+1U==tries) return false;
                    }
                    std::int32_t signed_count{};
                    if(!read_sleb_bounded(hp,signed_count) || signed_count==std::numeric_limits<std::int32_t>::min())
                        return false;
                    const std::uint32_t typed_count=static_cast<std::uint32_t>(
                        signed_count<0 ? -signed_count : signed_count);
                    for(std::uint32_t n=0;n<typed_count;++n) {
                        std::uint32_t type_idx{}, address{};
                        if(!read_uleb(data_bytes,hp,type_idx) || !read_uleb(data_bytes,hp,address) ||
                           type_idx>=header_.type_ids_size || address>=insns) return false;
                    }
                    if(signed_count<=0) {
                        std::uint32_t catch_all{};
                        if(!read_uleb(data_bytes,hp,catch_all) || catch_all>=insns) return false;
                    }
                }
            }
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
    if(!terminated || expected>data_end-p) return false;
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
