#include "format.hpp"

#include <sstream>

namespace volt::ir {
namespace {

const char* opName(Op op) noexcept {
    switch (op) {
    case Op::Constant: return "const";
    case Op::Add: return "add";
    case Op::Subtract: return "sub";
    case Op::Multiply: return "mul";
    case Op::Divide: return "div";
    case Op::Negate: return "neg";
    case Op::Return: return "ret";
    }
    return "invalid";
}

} // namespace

std::string format(const Function& function) {
    std::ostringstream out;
    out << "func " << function.name << " {\n";
    for (const Instruction& instruction : function.instructions) {
        out << "  ";
        if (instruction.op == Op::Return) {
            out << "ret ";
            if (instruction.lhs == 0) {
                out << "void";
            } else {
                out << typeName(instruction.type) << " %" << instruction.lhs;
            }
        } else {
            out << "%" << instruction.result << " = " << opName(instruction.op)
                << " " << typeName(instruction.type);
            switch (instruction.op) {
            case Op::Constant:
                out << " " << instruction.immediate;
                break;
            case Op::Negate:
                out << " %" << instruction.lhs;
                break;
            case Op::Add:
            case Op::Subtract:
            case Op::Multiply:
            case Op::Divide:
                out << " %" << instruction.lhs << ", %" << instruction.rhs;
                break;
            case Op::Return:
                break;
            }
        }
        out << '\n';
    }
    out << "}\n";
    return out.str();
}

} // namespace volt::ir
