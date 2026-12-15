#include "art/dex/verifier.h"

namespace art::dex {
namespace {
constexpr std::uint8_t op(std::uint16_t v) noexcept { return static_cast<std::uint8_t>(v & 0xffU); }
constexpr std::uint8_t aa(std::uint16_t v) noexcept { return static_cast<std::uint8_t>(v >> 8U); }
constexpr std::uint8_t a4(std::uint16_t v) noexcept { return static_cast<std::uint8_t>((v >> 8U) & 0x0fU); }
constexpr std::uint8_t b4(std::uint16_t v) noexcept { return static_cast<std::uint8_t>(v >> 12U); }
constexpr std::uint8_t lo(std::uint16_t v) noexcept { return static_cast<std::uint8_t>(v & 0xffU); }
constexpr std::uint8_t hi(std::uint16_t v) noexcept { return static_cast<std::uint8_t>(v >> 8U); }
}
VerifyResult verify(std::span<const std::uint16_t> code,
                    std::uint16_t registers_size,
                    std::uint16_t ins_size) noexcept {
    if(code.empty()) return {VerifyError::EmptyCode,0};
    if(ins_size>registers_size) return {VerifyError::InvalidRegisterWindow,0};
    std::size_t pc=0;
    bool returned=false;
    while(pc<code.size()) {
        const std::size_t start=pc;
        const std::uint16_t ins=code[pc++];
        const std::uint8_t opcode=op(ins), A=aa(ins);
        const auto valid=[&](std::size_t r) noexcept { return r<registers_size; };
        const auto truncated=[&]() noexcept { return VerifyResult{VerifyError::TruncatedInstruction,start}; };
        const auto badreg=[&]() noexcept { return VerifyResult{VerifyError::InvalidRegister,start}; };
        switch(opcode) {
        case 0x00: break; // nop
        case 0x01:
            if(!valid(a4(ins))||!valid(b4(ins))) return badreg();
            break;
        case 0x02:
            if(pc>=code.size()) return truncated();
            if(!valid(A)||!valid(code[pc])) return badreg();
            ++pc; break;
        case 0x03:
            if(pc+1>=code.size()) return truncated();
            if(!valid(code[pc])||!valid(code[pc+1])) return badreg();
            pc+=2; break;
        case 0x0e:
            returned=true;
            if(pc!=code.size()) return {VerifyError::ReturnNotAtEnd,start};
            break;
        case 0x0f:
            if(!valid(A)) return badreg();
            returned=true;
            if(pc!=code.size()) return {VerifyError::ReturnNotAtEnd,start};
            break;
        case 0x12:
            if(!valid(a4(ins))) return badreg();
            break;
        case 0x13:
            if(pc>=code.size()) return truncated();
            if(!valid(A)) return badreg();
            ++pc; break;
        case 0x14:
            if(code.size()-pc<2) return truncated();
            if(!valid(A)) return badreg();
            pc+=2; break;
        case 0x90: case 0x91: case 0x92:
            if(pc>=code.size()) return truncated();
            if(!valid(A)||!valid(lo(code[pc]))||!valid(hi(code[pc]))) return badreg();
            ++pc; break;
        default:
            return {VerifyError::UnsupportedOpcode,start};
        }
    }
    if(!returned) return {VerifyError::MissingReturn,code.size()};
    return {};
}
} // namespace art::dex
