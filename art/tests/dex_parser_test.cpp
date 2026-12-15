#include "art/dex/file.h"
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
    if (dex.string_data(1,value)) return 5;
    putv(60,0xfffffff0);
    if (art::dex::validate(file,h)!=art::dex::ParseError::SectionOutOfBounds) return 6;
    return 0;
}
