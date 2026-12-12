#include "../rv64_emitter.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

using LuaX::Jit::RV64::Emitter;

int main() {
    Emitter emitter;
    emitter.addi(10, 10, 1); // addi a0, a0, 1
    emitter.add(10, 10, 11); // add a0, a0, a1
    emitter.sub(10, 10, 11); // sub a0, a0, a1
    emitter.ret();           // ret

    const auto& words = emitter.words();
    assert(words.size() == 4);
    assert(words[0] == 0x00150513U);
    assert(words[1] == 0x00b50533U);
    assert(words[2] == 0x40b50533U);
    assert(words[3] == 0x00008067U);

    const auto& bytes = emitter.bytes();
    assert(bytes.size() == 16);
    assert(bytes[0] == 0x13 && bytes[1] == 0x05 &&
           bytes[2] == 0x15 && bytes[3] == 0x00);

    bool rejectedImmediate = false;
    try {
        emitter.addi(10, 10, 2048);
    } catch (const std::out_of_range&) {
        rejectedImmediate = true;
    }
    assert(rejectedImmediate);

    bool rejectedRegister = false;
    try {
        emitter.add(32, 10, 11);
    } catch (const std::out_of_range&) {
        rejectedRegister = true;
    }
    assert(rejectedRegister);

    emitter.clear();
    assert(emitter.words().empty());
    assert(emitter.bytes().empty());
    return 0;
}
