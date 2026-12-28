#include "openxzuff/kernel/xexe_loader.hpp"
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {
void put(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value, std::size_t width) {
    for (std::size_t i = 0; i < width; ++i) bytes[offset + i] = static_cast<std::uint8_t>((value >> (8U * i)) & 0xFFU);
}
std::vector<std::uint8_t> validFile() {
    std::vector<std::uint8_t> file(36, 0);
    const std::array<std::uint8_t, 8> magic{'X','Z','X','E','X','E','1',0};
    for (std::size_t i = 0; i < magic.size(); ++i) file[i] = magic[i];
    put(file, 8, 1, 2); put(file, 10, 32, 2); put(file, 12, 1, 2); put(file, 14, 1, 2);
    put(file, 16, 32, 8); put(file, 24, 4, 4);
    file[32] = 0x13; file[33] = 0x05; file[34] = 0x00; file[35] = 0x00;
    return file;
}
bool check(bool condition, const char* label) {
    if (!condition) std::cerr << "FAIL: " << label << '\n';
    return condition;
}
}

int main(int argc, char** argv) {
    using openxzuff::kernel::XexeValidationError;
    using openxzuff::kernel::XexeView;
    using openxzuff::kernel::validate_xexe;
    bool ok = true;
    auto file = validFile();
    std::int32_t expectedReturn = 42;
    if (argc >= 3) {
        try { expectedReturn = static_cast<std::int32_t>(std::stoi(argv[2])); }
        catch (...) { std::cerr << "FAIL: expected return value must be an integer" << std::endl; return 2; }
    }
    if (argc == 2 || argc == 3 || argc == 4) {
        std::ifstream input(argv[1], std::ios::binary);
        if (!input) {
            std::cerr << "FAIL: cannot open .xexe input file\n";
            return 1;
        }
        file.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    } else if (argc != 1) {
        std::cerr << "Usage: xexe-loader-test [program.xexe [expected-return [expression]]]\n";
        return 2;
    }
    XexeView view{};
    ok &= check(validate_xexe(file, view) == XexeValidationError::None, "valid image accepted");
    ok &= check(!view.code.empty() && view.entry_offset == 32, "code view and entry offset");
    if (argc == 2 || argc == 3 || argc == 4) {
        std::vector<std::uint8_t> expectedCode;
        const bool expressionCode = argc == 4 && std::string(argv[3]) == "expression";
        if (argc == 4 && !expressionCode) {
            std::cerr << "FAIL: fourth argument must be 'expression'\n";
            return 2;
        }
        const bool divisionCode = argc == 4 && std::string(argv[3]) == "division";
        if (argc == 4 && !expressionCode && !divisionCode) {
            std::cerr << "FAIL: fourth argument must be 'expression' or 'division'\\n";
            return 2;
        }
        if (divisionCode && expectedReturn == 42) {
            expectedCode = {
                0x93, 0x02, 0x40, 0x05, // addi t0, zero, 84
                0x13, 0x03, 0x20, 0x00, // addi t1, zero, 2
                0xB3, 0xC3, 0x62, 0x02, // div t2, t0, t1
                0x13, 0x85, 0x03, 0x00, // addi a0, t2, 0
                0x93, 0x08, 0x00, 0x00, // addi a7, zero, 0
                0x73, 0x00, 0x00, 0x00  // ecall
            };
        } else if (expressionCode && expectedReturn == -42) {
            expectedCode = {
                0x93, 0x02, 0xA0, 0x02, // addi t0, zero, 42
                0x33, 0x03, 0x50, 0x40, // sub t1, zero, t0
                0x13, 0x05, 0x03, 0x00, // addi a0, t1, 0
                0x93, 0x08, 0x00, 0x00, // addi a7, zero, 0
                0x73, 0x00, 0x00, 0x00  // ecall
            };
        } else if (expressionCode && expectedReturn == 42) {
            expectedCode = {
                0x93, 0x02, 0x20, 0x00, // addi t0, zero, 2
                0x13, 0x03, 0x50, 0x00, // addi t1, zero, 5
                0x93, 0x03, 0x80, 0x00, // addi t2, zero, 8
                0x33, 0x04, 0x73, 0x02, // mul s0, t1, t2
                0xB3, 0x84, 0x82, 0x00, // add s1, t0, s0
                0x13, 0x85, 0x02, 0x00, // addi a0, s1, 0
                0x93, 0x08, 0x00, 0x00, // addi a7, zero, 0
                0x73, 0x00, 0x00, 0x00  // ecall
            };
        } else if (expectedReturn == 0) {
            expectedCode = {0x13, 0x05, 0x00, 0x00, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
        } else if (expectedReturn == 42) {
            expectedCode = {0x13, 0x05, 0xA0, 0x02, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
        } else if (expectedReturn == -42) {
            expectedCode = {0x13, 0x05, 0x60, 0xFD, 0x93, 0x08, 0x00, 0x00, 0x73, 0x00, 0x00, 0x00};
        } else {
            std::cerr << "FAIL: no machine-code fixture for expected return " << expectedReturn << std::endl;
            return 2;
        }
        ok &= check(view.code.size() == expectedCode.size(), "expected RV64 machine-code size");
        if (view.code.size() == expectedCode.size()) {
            for (std::size_t i = 0; i < expectedCode.size(); ++i) {
                ok &= check(view.code[i] == expectedCode[i], "RV64 instruction bytes");
            }
        }
        if (ok) std::cout << "Compiler-produced .exl validation and machine-code test: PASS\\n";
        return ok ? 0 : 1;
    }
    auto shortFile = std::vector<std::uint8_t>(10, 0);
    ok &= check(validate_xexe(shortFile, view) == XexeValidationError::TooSmall, "truncated header rejected");
    auto badMagic = file; badMagic[0] = 'Q';
    ok &= check(validate_xexe(badMagic, view) == XexeValidationError::BadMagic, "bad magic rejected");
    auto wrongAbi = file; put(wrongAbi, 14, 2, 2);
    ok &= check(validate_xexe(wrongAbi, view) == XexeValidationError::WrongAbi, "wrong ABI rejected");
    auto badEntry = file; put(badEntry, 16, 36, 8);
    ok &= check(validate_xexe(badEntry, view) == XexeValidationError::EntryOutsideCode, "entry at end rejected");
    auto badSize = file; put(badSize, 24, 8, 4);
    ok &= check(validate_xexe(badSize, view) == XexeValidationError::SizeMismatch, "oversized code rejected");
    auto badFlags = file; put(badFlags, 28, 1, 4);
    ok &= check(validate_xexe(badFlags, view) == XexeValidationError::ReservedFlagsSet, "reserved flags rejected");
    if (ok) std::cout << "Gravity .xexe validation tests: PASS\n";
    return ok ? 0 : 1;
}