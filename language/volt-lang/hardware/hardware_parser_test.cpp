#include "hardware_parser.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
volt::hardware::Program parse(const std::string& source, const std::string& name) {
    return volt::hardware::parse(source, name);
}
bool hasCode(const volt::hardware::Validation& validation, const std::string& code) {
    for (const auto& diagnostic : validation.diagnostics)
        if (diagnostic.code == code) return true;
    return false;
}
}
int main() {
    try {
        auto mainUnit = parse(
            "import volt_hardware;\n"
            "include { LPVDR_1.vl FQ_TS.vl }\n"
            "chip FQ_Chip { type: CHIP use LPVDR_1 use FQ_TS }\n",
            "main.vl");
        auto ramUnit = parse(
            "make LPVDR_1 { type: RAM Capacity: 32GB width: 8bit clock: 10GHz }",
            "LPVDR_1.vl");
        auto storageUnit = parse(
            "make FQ_TS { type: STORAGE Capacity: 1TB { 1-bit storage = multiply 8T } }",
            "FQ_TS.vl");
        const auto valid = volt::hardware::validate({mainUnit, ramUnit, storageUnit});
        require(valid.valid(), "preserved multi-file RAM/STORAGE/chip example must validate");

        auto duplicate = parse(
            "make LPVDR_1 { type: RAM Capacity: 32GB width: 8bit clock: 10GHz }",
            "duplicate.vl");
        const auto duplicateResult = volt::hardware::validate(
            {mainUnit, ramUnit, storageUnit, duplicate});
        require(hasCode(duplicateResult, "VHW025"),
                "duplicate component declarations must be rejected");

        auto unresolvedMain = parse(
            "import volt_hardware; chip Broken { type: CHIP use MissingPart }",
            "broken.vl");
        const auto unresolved = volt::hardware::validate({unresolvedMain});
        require(hasCode(unresolved, "VHW030"),
                "unresolved chip component references must be rejected");

        auto missingInclude = parse(
            "import volt_hardware; include { absent.vl } chip Broken { type: CHIP use Part }",
            "missing.vl");
        const auto missing = volt::hardware::validate({missingInclude});
        require(hasCode(missing, "VHW028"),
                "missing included source units must be rejected");

        auto noImport = parse(
            "make Part { type: RAM Capacity: 1GB width: 8bit clock: 1GHz }",
            "no_import.vl");
        const auto noImportResult = volt::hardware::validate({noImport});
        require(hasCode(noImportResult, "VHW027"),
                "Hardware source set without import volt_hardware must be rejected");

        bool malformedRejected = false;
        try {
            (void)parse("make Bad { type: RAM Capacity: 4GB width: 8bit }", "bad.vl");
        } catch (const std::exception&) {
            malformedRejected = true;
        }
        require(malformedRejected, "RAM declaration missing clock must be rejected");
    } catch (const std::exception& error) {
        std::cerr << "Volt Hardware parser failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Volt Hardware parser and cross-file validation: PASS\n";
    return 0;
}
