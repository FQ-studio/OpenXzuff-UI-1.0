#include "art/dex/file.h"
#include "art/dex/execution.h"
#include <array>
#include <cstdint>
#include <vector>
int main() {
    std::array<std::uint8_t, 0x70> bytes{};
    bytes[0]='d'; bytes[1]='e'; bytes[2]='x'; bytes[3]='\n';
    bytes[4]='0'; bytes[5]='3'; bytes[6]='5';
    auto put=[&](std::size_t p,std::uint32_t v) {
        for(unsigned i=0;i<4;++i) bytes[p+i]=static_cast<std::uint8_t>(v>>(i*8U));
    };
    put(32,0x70); put(36,0x70); put(40,0x12345678);
    const std::uint8_t signature[20]={
        0xa5,0xfc,0x7b,0xea,0x8f,0xa9,0xff,0xaa,0x52,0x24,
        0x35,0x40,0xc8,0x02,0x60,0x66,0x51,0x1b,0x9f,0xce};
    for(unsigned i=0;i<20;++i) bytes[12+i]=signature[i];
    put(8,0x3d120c30);
    if(art::dex::verify_integrity(bytes)!=art::dex::IntegrityError::None) return 18;
    auto corrupt_integrity=bytes;
    corrupt_integrity[40]^=1;
    if(art::dex::verify_integrity(corrupt_integrity)!=art::dex::IntegrityError::SignatureMismatch) return 19;
    corrupt_integrity=bytes; corrupt_integrity[8]^=1;
    if(art::dex::verify_integrity(corrupt_integrity)!=art::dex::IntegrityError::ChecksumMismatch) return 20;
    std::vector<std::uint8_t> map_file(0x8c,0);
    map_file[0]='d'; map_file[1]='e'; map_file[2]='x'; map_file[3]='\n';
    map_file[4]='0'; map_file[5]='3'; map_file[6]='5';
    auto putmap=[&](std::size_t p,std::uint32_t v) {
        for(unsigned i=0;i<4;++i) map_file[p+i]=static_cast<std::uint8_t>(v>>(i*8U));
    };
    putmap(32,static_cast<std::uint32_t>(map_file.size()));
    putmap(36,0x70); putmap(40,0x12345678); putmap(52,0x70);
    putmap(104,0x1c); putmap(108,0x70);
    putmap(0x70,2);
    putmap(0x78,1); putmap(0x7c,0);
    map_file[0x80]=0x00; map_file[0x81]=0x10;
    putmap(0x84,1); putmap(0x88,0x70);
    art::dex::Header map_header{};
    if(art::dex::validate(map_file,map_header)!=art::dex::ParseError::None) return 21;
    if(art::dex::validate_map_list(map_file,map_header)!=art::dex::MapListError::None) return 22;
    std::vector<std::uint8_t> duplicate_map(0x8c,0);
    duplicate_map[0]='d'; duplicate_map[1]='e'; duplicate_map[2]='x'; duplicate_map[3]='\n';
    duplicate_map[4]='0'; duplicate_map[5]='3'; duplicate_map[6]='5';
    auto putdup=[&](std::size_t p,std::uint32_t v) {
        for(unsigned i=0;i<4;++i) duplicate_map[p+i]=static_cast<std::uint8_t>(v>>(i*8U));
    };
    putdup(32,static_cast<std::uint32_t>(duplicate_map.size()));
    putdup(36,0x70); putdup(40,0x12345678); putdup(52,0x70);
    putdup(104,0x1c); putdup(108,0x70);
    putdup(0x70,2);
    duplicate_map[0x74]=0x00; duplicate_map[0x75]=0x10;
    putdup(0x78,1); putdup(0x7c,0x70);
    duplicate_map[0x80]=0x00; duplicate_map[0x81]=0x10;
    putdup(0x84,1); putdup(0x88,0x70);
    art::dex::Header duplicate_header{};
    if(art::dex::validate(duplicate_map,duplicate_header)!=art::dex::ParseError::None) return 23;
    if(art::dex::validate_map_list(duplicate_map,duplicate_header)!=art::dex::MapListError::DuplicateType) return 24;
    art::dex::Header h{};
    if (art::dex::validate(bytes,h)!=art::dex::ParseError::None) return 1;
    put(40,0); if (art::dex::validate(bytes,h)!=art::dex::ParseError::BadEndianTag) return 2;

    std::vector<std::uint8_t> file(0x7d,0);
    file[0]='d'; file[1]='e'; file[2]='x'; file[3]='\n';
    file[4]='0'; file[5]='3'; file[6]='5';
    auto putv=[&](std::size_t p,std::uint32_t v) {
        for(unsigned i=0;i<4;++i) file[p+i]=static_cast<std::uint8_t>(v>>(i*8U));
    };
    putv(32,static_cast<std::uint32_t>(file.size())); putv(36,0x70);
    putv(40,0x12345678); putv(56,1); putv(60,0x70);
    putv(104,9); putv(108,0x74);
    putv(0x70,0x78); file[0x78]=3; file[0x79]='d'; file[0x7a]='e';
    file[0x7b]='x'; file[0x7c]=0;
    if (art::dex::validate(file,h)!=art::dex::ParseError::None) return 3;
    art::dex::DexFile dex(file,h);
    std::string_view value;
    if (!dex.string_data(0,value) || value!="dex") return 4;
    std::vector<std::uint16_t> utf16;
    if (!dex.string_data_utf16(0,utf16) || utf16.size()!=3 ||
        utf16[0]!='d' || utf16[1]!='e' || utf16[2]!='x') return 13;
    auto mutf_file=file;
    mutf_file[0x78]=1; mutf_file[0x79]=0xc0; mutf_file[0x7a]=0x80; mutf_file[0x7b]=0;
    art::dex::Header mutf_header{};
    if (art::dex::validate(mutf_file,mutf_header)!=art::dex::ParseError::None) return 14;
    art::dex::DexFile mutf_dex(mutf_file,mutf_header);
    if (!mutf_dex.string_data_utf16(0,utf16) || utf16.size()!=1 || utf16[0]!=0) return 15;
    mutf_file[0x79]=0xc1; mutf_file[0x7a]=0x81;
    art::dex::Header invalid_mutf_header{};
    if (art::dex::validate(mutf_file,invalid_mutf_header)!=art::dex::ParseError::None) return 16;
    art::dex::DexFile invalid_mutf_dex(mutf_file,invalid_mutf_header);
    if (invalid_mutf_dex.string_data_utf16(0,utf16)) return 17;
    if (dex.string_data(1,value)) return 5;
    putv(60,0xfffffff0);
    if (art::dex::validate(file,h)!=art::dex::ParseError::SectionOutOfBounds) return 6;
    std::vector<std::uint8_t> method_file(0x100,0);
    method_file[0]='d'; method_file[1]='e'; method_file[2]='x'; method_file[3]='\n';
    method_file[4]='0'; method_file[5]='3'; method_file[6]='5';
    auto putm=[&](std::size_t p,std::uint32_t v) {
        for(unsigned i=0;i<4;++i) method_file[p+i]=static_cast<std::uint8_t>(v>>(i*8U));
    };
    putm(32,static_cast<std::uint32_t>(method_file.size())); putm(36,0x70);
    putm(40,0x12345678); putm(52,0xb4); putm(88,1); putm(92,0x70);
    putm(96,1); putm(100,0x78); putm(104,0x68); putm(108,0x98);
    putm(0x90,0x98); // class_def.class_data_off
    method_file[0x98]=0; method_file[0x99]=0; method_file[0x9a]=1; method_file[0x9b]=0;
    method_file[0x9c]=0; method_file[0x9d]=1; method_file[0x9e]=0xa0; method_file[0x9f]=0x01;
    putm(0xa0,1); putm(0xac,1); // one 16-bit instruction code unit
    method_file[0xb0]=0x0e; // return-void
    putm(0xb4,6);
    const std::uint16_t map_types[6]={0x0000,0x0005,0x0006,0x2000,0x2001,0x1000};
    const std::uint32_t map_offsets[6]={0,0x70,0x78,0x98,0xa0,0xb4};
    for(unsigned i=0;i<6;++i) {
        const std::size_t p=0xb8+i*12U;
        method_file[p]=static_cast<std::uint8_t>(map_types[i]);
        method_file[p+1]=static_cast<std::uint8_t>(map_types[i]>>8U);
        putm(p+4,1); putm(p+8,map_offsets[i]);
    }
    const std::uint8_t method_signature[20]={
        0xa7,0x60,0x66,0x5c,0x39,0x90,0x67,0xbb,0x16,0x6f,
        0xea,0x87,0x0b,0x7e,0x6e,0xaa,0xba,0xad,0x59,0xf9};
    for(unsigned i=0;i<20;++i) method_file[12+i]=method_signature[i];
    putm(8,0xffe812af);
    if (art::dex::validate(method_file,h)!=art::dex::ParseError::None) return 7;
    art::dex::DexFile method_dex(method_file,h);
    art::dex::CodeItemView item{};
    if (!method_dex.method_code(0,0,item) || item.registers_size!=1 ||
        item.insns_size!=1 || item.instruction_bytes.size()!=2 ||
        item.instruction_bytes[0]!=0x0e) return 8;
    const auto run=art::dex::execute_method(method_dex,0,0);
    if (!run || run.execution.steps!=1 || run.execution.value!=0) return 9;
    auto invalid_method_file=method_file;
    invalid_method_file[0xb0]=0x28; // goto is deliberately outside the supported subset
    art::dex::Header invalid_header{};
    if (art::dex::validate(invalid_method_file,invalid_header)!=art::dex::ParseError::None) return 10;
    art::dex::DexFile invalid_dex(invalid_method_file,invalid_header);
    const auto rejected=art::dex::execute_method(invalid_dex,0,0);
    if (rejected.error!=art::dex::PipelineError::IntegrityFailure) return 11;
    const std::int32_t unexpected_arg=7;
    const auto wrong_args=art::dex::execute_method(method_dex,0,0,{&unexpected_arg,1});
    if (wrong_args.error!=art::dex::PipelineError::ArgumentCountMismatch) return 12;
    return 0;
}
