#include "art/dex/file.h"
#include <array>
#include <cstdint>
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
    put(40,0x12345678); put(56,1); put(60,0xfffffff0);
    if (art::dex::validate(bytes,h)!=art::dex::ParseError::SectionOutOfBounds) return 3;
    return 0;
}
