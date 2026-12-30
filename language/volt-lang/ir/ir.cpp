#include "ir.hpp"

#include <unordered_map>

namespace volt::ir {
namespace {
void report(Verification& out, const char* code, const char* message, std::size_t index) {
    out.diagnostics.push_back({code, message, index});
}
bool integer(Type type) noexcept {
    return type == Type::I1 || type == Type::I8 || type == Type::I16 ||
           type == Type::I32 || type == Type::I64;
}
}

const char* typeName(Type type) noexcept {
    switch (type) {
    case Type::I1: return "i1";
    case Type::I8: return "i8";
    case Type::I16: return "i16";
    case Type::I32: return "i32";
    case Type::I64: return "i64";
    case Type::F32: return "f32";
    case Type::F64: return "f64";
    case Type::Invalid: default: return "<invalid>";
    }
}

Verification verify(const Function& function) {
    Verification out;
    if (function.name.empty()) report(out, "VIR001", "function name cannot be empty", 0);
    if (function.instructions.empty()) {
        report(out, "VIR002", "function has no instructions", 0);
        return out;
    }

    std::unordered_map<std::uint32_t, Type> definitions;
    bool sawReturn = false;
    for (std::size_t i = 0; i < function.instructions.size(); ++i) {
        const Instruction& ins = function.instructions[i];
        if (sawReturn) {
            report(out, "VIR003", "instruction appears after return", i);
            continue;
        }
        const auto lookup = [&](std::uint32_t id, Type expected) {
            const auto found = definitions.find(id);
            if (id == 0 || found == definitions.end()) {
                report(out, "VIR004", "operand is used before its definition", i);
                return false;
            }
            if (found->second != expected) {
                report(out, "VIR005", "operand type does not match instruction type", i);
                return false;
            }
            return true;
        };

        switch (ins.op) {
        case Op::Constant:
            if (ins.result == 0 || !ins.type || ins.type == Type::Invalid) {
                report(out, "VIR006", "constant requires a nonzero result and valid type", i);
            } else if (definitions.contains(ins.result)) {
                report(out, "VIR007", "SSA result is defined more than once", i);
            } else {
                definitions.emplace(ins.result, ins.type);
            }
            break;
        case Op::Add: case Op::Subtract: case Op::Multiply: case Op::Divide:
            if (ins.result == 0 || ins.type == Type::Invalid || !integer(ins.type))
                report(out, "VIR008", "integer arithmetic requires a result and integer type", i);
            lookup(ins.lhs, ins.type);
            lookup(ins.rhs, ins.type);
            if (definitions.contains(ins.result))
                report(out, "VIR007", "SSA result is defined more than once", i);
            else if (ins.result != 0 && ins.type != Type::Invalid && integer(ins.type))
                definitions.emplace(ins.result, ins.type);
            break;
        case Op::Negate:
            if (ins.result == 0 || !integer(ins.type))
                report(out, "VIR009", "negate requires a result and integer type", i);
            lookup(ins.lhs, ins.type);
            if (definitions.contains(ins.result))
                report(out, "VIR007", "SSA result is defined more than once", i);
            else if (ins.result != 0 && integer(ins.type))
                definitions.emplace(ins.result, ins.type);
            break;
        case Op::Return:
            if (ins.result != 0 || ins.rhs != 0)
                report(out, "VIR010", "return cannot define a result or use a second operand", i);
            if (ins.lhs != 0) lookup(ins.lhs, ins.type);
            else if (ins.type != Type::Invalid)
                report(out, "VIR011", "void return must use the invalid type", i);
            sawReturn = true;
            break;
        }
    }
    if (!sawReturn) report(out, "VIR012", "function has no return instruction", function.instructions.size());
    return out;
}

} // namespace volt::ir
