#include "art/dex/verifier.h"
#include <cstdint>
int main() {
    const std::uint16_t valid[]={0x5012,0x3112,0x0290,0x0100,0x020f};
    if(!art::dex::verify(valid,3,0)) return 1;
    const std::uint16_t bad_register[]={0x5012,0x3112,0x0290,0x0300,0x020f};
    if(art::dex::verify(bad_register,3,0).error!=art::dex::VerifyError::InvalidRegister) return 2;
    const std::uint16_t truncated[]={0x0013};
    if(art::dex::verify(truncated,1,0).error!=art::dex::VerifyError::TruncatedInstruction) return 3;
    const std::uint16_t unsupported[]={0x0028};
    if(art::dex::verify(unsupported,1,0).error!=art::dex::VerifyError::UnsupportedOpcode) return 4;
    const std::uint16_t no_return[]={0x0012};
    if(art::dex::verify(no_return,1,0).error!=art::dex::VerifyError::MissingReturn) return 5;
    const std::uint16_t trailing[]={0x000e,0x0000};
    if(art::dex::verify(trailing,1,0).error!=art::dex::VerifyError::ReturnNotAtEnd) return 6;
    if(art::dex::verify(valid,3,4).error!=art::dex::VerifyError::InvalidRegisterWindow) return 7;
    return 0;
}
