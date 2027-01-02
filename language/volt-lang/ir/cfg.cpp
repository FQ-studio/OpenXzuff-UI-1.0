#include "cfg.hpp"

#include <algorithm>
#include <deque>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace volt::ir::cfg {
namespace {
bool integer(Type type) noexcept {
    return type == Type::I1 || type == Type::I8 || type == Type::I16 ||
           type == Type::I32 || type == Type::I64;
}
bool fitsIntegerConstant(Type type, std::int64_t value) noexcept {
    switch (type) {
    case Type::I1: return value >= 0 && value <= 1;
    case Type::I8: return value >= std::numeric_limits<std::int8_t>::min() &&
                         value <= std::numeric_limits<std::int8_t>::max();
    case Type::I16: return value >= std::numeric_limits<std::int16_t>::min() &&
                          value <= std::numeric_limits<std::int16_t>::max();
    case Type::I32: return value >= std::numeric_limits<std::int32_t>::min() &&
                          value <= std::numeric_limits<std::int32_t>::max();
    case Type::I64: return true;
    default: return false;
    }
}
void report(Verification& out, const char* code, const char* message,
            BlockId block, std::size_t instruction = 0) {
    out.diagnostics.push_back({code, message, block, instruction});
}

void report(Verification& out, const char* code, std::string message,
            BlockId block, std::size_t instruction = 0) {
    out.diagnostics.push_back({code, std::move(message), block, instruction});
}
const char* opName(Op op) noexcept {
    switch (op) {
    case Op::Constant: return "const";
    case Op::Add: return "add";
    case Op::Subtract: return "sub";
    case Op::Multiply: return "mul";
    case Op::Divide: return "div";
    case Op::Remainder: return "rem";
    case Op::Negate: return "neg";
    case Op::CompareEqual: return "icmp.eq";
    case Op::CompareNotEqual: return "icmp.ne";
    case Op::CompareLess: return "icmp.lt";
    case Op::CompareLessEqual: return "icmp.le";
    case Op::Phi: return "phi";
    case Op::Argument: return "arg";
    case Op::Call: return "call";
    }
    return "invalid";
}
}

Verification verify(const Function& function) {
    Verification out;
    if (function.name.empty()) report(out, "VCFG001", "function name cannot be empty", 0);
    if (function.blocks.empty()) {
        report(out, "VCFG002", "function must contain at least one basic block", 0);
        return out;
    }

    std::unordered_map<BlockId, const BasicBlock*> blocks;
    for (const auto& block : function.blocks) {
        if (block.id == 0 || !blocks.emplace(block.id, &block).second)
            report(out, "VCFG003", "basic block IDs must be unique and nonzero", block.id);
    }
    if (!blocks.contains(function.entry))
        report(out, "VCFG004", "entry block does not exist", function.entry);

    std::unordered_map<BlockId, std::set<BlockId>> predecessors;
    for (const auto& block : function.blocks) {
        if (block.terminator.kind == TerminatorKind::None) {
            report(out, "VCFG005", "basic block has no terminator", block.id);
            continue;
        }
        const auto addTarget = [&](BlockId target) {
            if (!blocks.contains(target)) {
                report(out, "VCFG006", "branch target does not exist", block.id);
            } else {
                predecessors[target].insert(block.id);
            }
        };
        const auto& term = block.terminator;
        switch (term.kind) {
        case TerminatorKind::None:
            break;
        case TerminatorKind::Branch:
            if (term.true_target == 0 || term.condition != 0 || term.false_target != 0 ||
                term.return_value != 0 || term.return_type != Type::Invalid)
                report(out, "VCFG026", "branch terminator contains missing or unexpected fields", block.id);
            addTarget(term.true_target);
            break;
        case TerminatorKind::ConditionalBranch:
            if (term.condition == 0 || term.true_target == 0 || term.false_target == 0 ||
                term.return_value != 0 || term.return_type != Type::Invalid)
                report(out, "VCFG026", "conditional branch terminator contains missing or unexpected fields", block.id);
            addTarget(term.true_target);
            addTarget(term.false_target);
            break;
        case TerminatorKind::Return:
            if (term.condition != 0 || term.true_target != 0 || term.false_target != 0)
                report(out, "VCFG026", "return terminator contains unexpected control-flow fields", block.id);
            break;
        case TerminatorKind::ReturnVoid:
            if (term.condition != 0 || term.true_target != 0 || term.false_target != 0 ||
                term.return_value != 0 || term.return_type != Type::Invalid)
                report(out, "VCFG026", "void return terminator contains unexpected fields", block.id);
            break;
        default:
            report(out, "VCFG026", "basic block has an unknown terminator kind", block.id);
            break;
        }
    }

    std::unordered_set<BlockId> reachable;
    if (blocks.contains(function.entry)) {
        std::deque<BlockId> pending{function.entry};
        while (!pending.empty()) {
            const BlockId id = pending.front();
            pending.pop_front();
            if (!reachable.insert(id).second) continue;
            const auto found = blocks.find(id);
            if (found == blocks.end()) continue;
            const auto& term = found->second->terminator;
            if (term.kind == TerminatorKind::Branch) pending.push_back(term.true_target);
            if (term.kind == TerminatorKind::ConditionalBranch) {
                pending.push_back(term.true_target);
                pending.push_back(term.false_target);
            }
        }
    }
    for (const auto& block : function.blocks) {
        if (!reachable.contains(block.id))
            report(out, "VCFG007", "basic block is unreachable from the entry", block.id);
    }

    struct Definition { Type type; BlockId block; std::size_t position; };
    std::unordered_map<ValueId, Definition> definitions;
    for (const auto& block : function.blocks) {
        bool sawNonPhi = false;
        for (std::size_t i = 0; i < block.instructions.size(); ++i) {
            const auto& ins = block.instructions[i];
            if (ins.op == Op::Phi && sawNonPhi)
                report(out, "VCFG008", "phi instructions must precede non-phi instructions", block.id, i);
            if (ins.op != Op::Phi) sawNonPhi = true;
            if (ins.result == 0 || ins.type == Type::Invalid) {
                report(out, "VCFG009", "instruction requires a nonzero result and valid type", block.id, i);
            } else if (!definitions.emplace(ins.result, Definition{ins.type, block.id, i}).second) {
                report(out, "VCFG010", "SSA value is defined more than once", block.id, i);
            }
            switch (ins.op) {
            case Op::Constant:
                if (!ins.incoming.empty() || ins.lhs != 0 || ins.rhs != 0)
                    report(out, "VCFG011", "constant has unexpected operands", block.id, i);
                if (!fitsIntegerConstant(ins.type, ins.immediate))
                    report(out, "VCFG025", "constant value is invalid or outside its integer type range", block.id, i);
                break;
            case Op::Negate:
                if (!integer(ins.type) || ins.lhs == 0 || ins.rhs != 0 || !ins.incoming.empty())
                    report(out, "VCFG012", "negate requires one integer operand", block.id, i);
                break;
            case Op::Add: case Op::Subtract: case Op::Multiply: case Op::Divide: case Op::Remainder:
                if (!integer(ins.type) || ins.lhs == 0 || ins.rhs == 0 || !ins.incoming.empty())
                    report(out, "VCFG013", "arithmetic requires two integer operands", block.id, i);
                break;
            case Op::CompareEqual: case Op::CompareNotEqual: case Op::CompareLess: case Op::CompareLessEqual:
                if (ins.type != Type::I1 || ins.lhs == 0 || ins.rhs == 0 || !ins.incoming.empty())
                    report(out, "VCFG014", "comparison requires two operands and an i1 result", block.id, i);
                break;
            case Op::Phi:
                if (!ins.incoming.empty() && (ins.lhs != 0 || ins.rhs != 0 || !ins.arguments.empty() || !ins.callee.empty()))
                    report(out, "VCFG015", "phi cannot also use ordinary operands", block.id, i);
                if (ins.incoming.empty())
                    report(out, "VCFG016", "phi requires at least one incoming value", block.id, i);
                break;
            case Op::Argument:
                if (ins.lhs != 0 || ins.rhs != 0 || !ins.incoming.empty() ||
                    !ins.arguments.empty() || !ins.callee.empty() || ins.immediate < 0 ||
                    static_cast<std::size_t>(ins.immediate) >= function.parameterTypes.size() ||
                    function.parameterTypes[static_cast<std::size_t>(ins.immediate)] != ins.type)
                    report(out, "VCFG028", "argument instruction does not match the function signature", block.id, i);
                break;
            case Op::Call:
                if (ins.type != Type::I32 || ins.callee.empty() || ins.lhs != 0 || ins.rhs != 0 ||
                    !ins.incoming.empty() || ins.arguments.size() > 8)
                    report(out, "VCFG029", "call requires a named i32 function and at most eight arguments", block.id, i);
                break;
            default:
                report(out, "VCFG027", "instruction has an unknown opcode", block.id, i);
                break;
            }
        }
    }

    const std::set<BlockId> reachableOrdered(reachable.begin(), reachable.end());
    std::unordered_map<BlockId, std::set<BlockId>> dominators;
    for (BlockId id : reachable) {
        dominators[id] = id == function.entry ? std::set<BlockId>{id} : reachableOrdered;
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (BlockId id : reachable) {
            if (id == function.entry) continue;
            std::set<BlockId> next = reachableOrdered;
            const auto predIt = predecessors.find(id);
            if (predIt == predecessors.end() || predIt->second.empty()) next.clear();
            else {
                bool first = true;
                for (BlockId pred : predIt->second) {
                    if (!reachable.contains(pred)) continue;
                    if (first) { next = dominators[pred]; first = false; }
                    else {
                        std::set<BlockId> intersection;
                        std::set_intersection(next.begin(), next.end(),
                            dominators[pred].begin(), dominators[pred].end(),
                            std::inserter(intersection, intersection.begin()));
                        next = std::move(intersection);
                    }
                }
                if (first) next.clear();
            }
            next.insert(id);
            if (next != dominators[id]) { dominators[id] = std::move(next); changed = true; }
        }
    }

    const auto checkUse = [&](ValueId value, Type expected, BlockId useBlock,
                              std::size_t usePosition, bool edgeUse) {
        const auto def = definitions.find(value);
        if (value == 0 || def == definitions.end()) {
            report(out, "VCFG017", "operand is not defined", useBlock, usePosition);
            return;
        }
        if (def->second.type != expected)
            report(out, "VCFG018", "operand type does not match its use", useBlock, usePosition);
        const BlockId dominanceTarget = edgeUse ? useBlock : useBlock;
        if (def->second.block == dominanceTarget) {
            if (!edgeUse && def->second.position >= usePosition)
                report(out, "VCFG019", "value is used before its definition", useBlock, usePosition);
        } else if (!dominators[dominanceTarget].contains(def->second.block)) {
            report(out, "VCFG020", "definition does not dominate its use", useBlock, usePosition);
        }
    };

    for (const auto& block : function.blocks) {
        for (std::size_t i = 0; i < block.instructions.size(); ++i) {
            const auto& ins = block.instructions[i];
            if (ins.op == Op::Phi) {
                std::set<BlockId> incomingBlocks;
                for (const auto& incoming : ins.incoming) {
                    if (!incomingBlocks.insert(incoming.predecessor).second)
                        report(out, "VCFG021", "phi has duplicate predecessor entries", block.id, i);
                    checkUse(incoming.value, ins.type, incoming.predecessor,
                             blocks.contains(incoming.predecessor)
                                 ? blocks.at(incoming.predecessor)->instructions.size() : 0, true);
                }
                if (incomingBlocks != predecessors[block.id])
                    report(out, "VCFG022", "phi incoming blocks must exactly match CFG predecessors", block.id, i);
            } else if (ins.op == Op::Call) {
                for (const ValueId argument : ins.arguments)
                    checkUse(argument, Type::I32, block.id, i, false);
            } else if (ins.op == Op::Argument) {
                if (block.id != function.entry)
                    report(out, "VCFG030", "function arguments must be defined in the entry block", block.id, i);
            } else if (ins.op == Op::CompareEqual || ins.op == Op::CompareNotEqual ||
                       ins.op == Op::CompareLess || ins.op == Op::CompareLessEqual) {
                const auto lhs = definitions.find(ins.lhs);
                const Type operandType = lhs == definitions.end() ? Type::Invalid : lhs->second.type;
                checkUse(ins.lhs, operandType, block.id, i, false);
                checkUse(ins.rhs, operandType, block.id, i, false);
            } else {
                if (ins.op != Op::Constant) checkUse(ins.lhs, ins.type, block.id, i, false);
                if (ins.op == Op::Add || ins.op == Op::Subtract ||
                    ins.op == Op::Multiply || ins.op == Op::Divide || ins.op == Op::Remainder)
                    checkUse(ins.rhs, ins.type, block.id, i, false);
            }
        }
        const auto& term = block.terminator;
        if (term.kind == TerminatorKind::ConditionalBranch)
            checkUse(term.condition, Type::I1, block.id, block.instructions.size(), false);
        if (term.kind == TerminatorKind::Return) {
            if (term.return_value == 0 || term.return_type == Type::Invalid)
                report(out, "VCFG023", "value return requires a value and valid type", block.id);
            else checkUse(term.return_value, term.return_type, block.id, block.instructions.size(), false);
        } else if (term.kind == TerminatorKind::ReturnVoid) {
            if (term.return_value != 0 || term.return_type != Type::Invalid)
                report(out, "VCFG024", "void return cannot carry a value or type", block.id);
        }
    }
    return out;
}


Verification verify(const Module& module) {
    Verification out;
    if (module.entry.empty()) {
        report(out, "VCFG031", "module entry function cannot be empty", 0);
        return out;
    }
    std::unordered_map<std::string, const Function*> functions;
    for (const auto& function : module.functions) {
        if (!functions.emplace(function.name, &function).second)
            report(out, "VCFG032", "module contains duplicate function names", 0);
        const auto checked = verify(function);
        out.diagnostics.insert(out.diagnostics.end(), checked.diagnostics.begin(), checked.diagnostics.end());
        for (const auto& block : function.blocks) {
            const auto& term = block.terminator;
            if (term.kind == TerminatorKind::Return && term.return_type != function.returnType)
                report(out, "VCFG039", "return type does not match function signature for '" + function.name + "'", block.id);
            if (term.kind == TerminatorKind::ReturnVoid && function.returnType != Type::Invalid)
                report(out, "VCFG040", "void return does not match function signature for '" + function.name + "'", block.id);
        }
    }
    const auto entry = functions.find(module.entry);
    if (entry == functions.end())
        report(out, "VCFG033", "module entry function does not exist", 0);
    else if (!entry->second->entryPoint || !entry->second->parameterTypes.empty())
        report(out, "VCFG034", "module entry must be an entry-point function without parameters", 0);

    for (const auto& function : module.functions) {
        for (const auto& block : function.blocks) {
            for (const auto& instruction : block.instructions) {
                if (instruction.op != Op::Call) continue;
                const auto target = functions.find(instruction.callee);
                if (target == functions.end()) {
                    report(out, "VCFG035", "call references an unknown function '" + instruction.callee + "'", block.id);
                    continue;
                }
                if (instruction.arguments.size() != target->second->parameterTypes.size()) {
                    report(out, "VCFG036", "call argument count does not match function '" + instruction.callee + "'", block.id);
                    continue;
                }
                if (instruction.type != target->second->returnType)
                    report(out, "VCFG037", "call result type does not match function '" + instruction.callee + "'", block.id);
                for (std::size_t i = 0; i < instruction.arguments.size(); ++i) {
                    const ValueId value = instruction.arguments[i];
                    const auto def = std::find_if(function.blocks.begin(), function.blocks.end(),
                        [value](const BasicBlock& candidate) {
                            return std::any_of(candidate.instructions.begin(), candidate.instructions.end(),
                                [value](const Instruction& item) { return item.result == value; });
                        });
                    if (def == function.blocks.end()) continue;
                    const auto valueDef = std::find_if(def->instructions.begin(), def->instructions.end(),
                        [value](const Instruction& item) { return item.result == value; });
                    if (valueDef != def->instructions.end() && valueDef->type != target->second->parameterTypes[i])
                        report(out, "VCFG038", "call argument type does not match function '" + instruction.callee + "'", block.id);
                }
            }
        }
    }
    return out;
}

std::string format(const Module& module) {
    std::string out = "module entry @" + module.entry + "\\n";
    for (const auto& function : module.functions) out += format(function);
    return out;
}

std::string format(const Function& function) {
    std::string out = "function @" + function.name + " entry bb" + std::to_string(function.entry) + "\n";
    for (const auto& block : function.blocks) {
        out += "bb" + std::to_string(block.id) + ":\n";
        for (const auto& ins : block.instructions) {
            out += "  %" + std::to_string(ins.result) + " = ";
            if (ins.op == Op::Constant) out += "const " + std::string(typeName(ins.type)) + " " + std::to_string(ins.immediate);
            else if (ins.op == Op::Argument) out += "arg " + std::string(typeName(ins.type)) + " " + std::to_string(ins.immediate);
            else if (ins.op == Op::Call) {
                out += "call " + std::string(typeName(ins.type)) + " @" + ins.callee + "(";
                for (std::size_t i = 0; i < ins.arguments.size(); ++i) {
                    if (i != 0) out += ", ";
                    out += "%" + std::to_string(ins.arguments[i]);
                }
                out += ")";
            } else if (ins.op == Op::Phi) {
                out += "phi " + std::string(typeName(ins.type)) + " ";
                for (std::size_t i = 0; i < ins.incoming.size(); ++i) {
                    if (i != 0) out += ", ";
                    out += "[bb" + std::to_string(ins.incoming[i].predecessor) +
                           ":%" + std::to_string(ins.incoming[i].value) + "]";
                }
            } else {
                out += std::string(opName(ins.op)) + " " + std::string(typeName(ins.type)) +
                       " %" + std::to_string(ins.lhs);
                if (ins.rhs != 0) out += ", %" + std::to_string(ins.rhs);
            }
            out += "\n";
        }
        const auto& term = block.terminator;
        if (term.kind == TerminatorKind::Branch)
            out += "  branch bb" + std::to_string(term.true_target) + "\n";
        else if (term.kind == TerminatorKind::ConditionalBranch)
            out += "  cond_branch %" + std::to_string(term.condition) + ", bb" +
                   std::to_string(term.true_target) + ", bb" + std::to_string(term.false_target) + "\n";
        else if (term.kind == TerminatorKind::Return)
            out += "  return " + std::string(typeName(term.return_type)) + " %" +
                   std::to_string(term.return_value) + "\n";
        else if (term.kind == TerminatorKind::ReturnVoid) out += "  return void\n";
        else out += "  <unterminated>\n";
    }
    return out;
}

Builder::Builder(std::string name) { function_.name = std::move(name); }
Builder::Builder(std::string name, std::vector<Type> parameterTypes, Type returnType, bool entryPoint) {
    function_.name = std::move(name);
    function_.parameterTypes = std::move(parameterTypes);
    function_.returnType = returnType;
    function_.entryPoint = entryPoint;
}
BlockId Builder::createBlock() {
    const BlockId id = nextBlock_++;
    function_.blocks.push_back(BasicBlock{id, {}, {}});
    if (function_.entry == 0) function_.entry = id;
    if (insertBlock_ == 0) insertBlock_ = id;
    return id;
}
void Builder::setInsertPoint(BlockId block) {
    if (std::none_of(function_.blocks.begin(), function_.blocks.end(),
        [block](const BasicBlock& item) { return item.id == block; }))
        throw std::invalid_argument("CFG builder: insertion block does not exist");
    insertBlock_ = block;
}
BasicBlock& Builder::currentBlock() {
    const auto found = std::find_if(function_.blocks.begin(), function_.blocks.end(),
        [this](const BasicBlock& item) { return item.id == insertBlock_; });
    if (found == function_.blocks.end()) throw std::logic_error("CFG builder: no insertion block");
    return *found;
}
void Builder::requireOpen() const {
    const auto found = std::find_if(function_.blocks.begin(), function_.blocks.end(),
        [this](const BasicBlock& item) { return item.id == insertBlock_; });
    if (found == function_.blocks.end()) throw std::logic_error("CFG builder: no insertion block");
    if (found->terminator.kind != TerminatorKind::None)
        throw std::logic_error("CFG builder: cannot append after a terminator");
}
void Builder::requireValue(ValueId value, Type type) const {
    const auto found = values_.find(value);
    if (value == 0 || found == values_.end() || found->second != type)
        throw std::invalid_argument("CFG builder: operand is undefined or has the wrong type");
}
ValueId Builder::define(Instruction instruction) {
    requireOpen();
    instruction.result = nextValue_++;
    const ValueId id = instruction.result;
    values_.emplace(id, instruction.type);
    currentBlock().instructions.push_back(std::move(instruction));
    return id;
}
ValueId Builder::argument(Type type, std::uint32_t index) {
    if (index >= function_.parameterTypes.size() || function_.parameterTypes[index] != type)
        throw std::invalid_argument("CFG builder: argument does not match the function signature");
    Instruction ins; ins.op = Op::Argument; ins.type = type; ins.immediate = index;
    return define(std::move(ins));
}
ValueId Builder::call(Type type, std::string callee, std::vector<ValueId> arguments) {
    if (type != Type::I32 || callee.empty() || arguments.size() > 8)
        throw std::invalid_argument("CFG builder: call currently requires a named i32 function and at most eight arguments");
    for (const ValueId argument : arguments) requireValue(argument, Type::I32);
    Instruction ins; ins.op = Op::Call; ins.type = type;
    ins.callee = std::move(callee); ins.arguments = std::move(arguments);
    return define(std::move(ins));
}
ValueId Builder::constant(Type type, std::int64_t value) {
    if (!fitsIntegerConstant(type, value))
        throw std::invalid_argument("CFG builder: constant value is invalid or outside its integer type range");
    Instruction ins; ins.op = Op::Constant; ins.type = type; ins.immediate = value;
    return define(std::move(ins));
}
ValueId Builder::negate(Type type, ValueId operand) {
    if (!integer(type)) throw std::invalid_argument("CFG builder: negate requires an integer type");
    requireValue(operand, type);
    Instruction ins; ins.op = Op::Negate; ins.type = type; ins.lhs = operand;
    return define(std::move(ins));
}
ValueId Builder::binary(Op op, Type type, ValueId lhs, ValueId rhs) {
    if (op != Op::Add && op != Op::Subtract && op != Op::Multiply && op != Op::Divide && op != Op::Remainder)
        throw std::invalid_argument("CFG builder: invalid arithmetic opcode");
    if (!integer(type)) throw std::invalid_argument("CFG builder: arithmetic requires an integer type");
    requireValue(lhs, type); requireValue(rhs, type);
    Instruction ins; ins.op = op; ins.type = type; ins.lhs = lhs; ins.rhs = rhs;
    return define(std::move(ins));
}
ValueId Builder::compare(Op op, ValueId lhs, ValueId rhs) {
    if (op != Op::CompareEqual && op != Op::CompareNotEqual &&
        op != Op::CompareLess && op != Op::CompareLessEqual)
        throw std::invalid_argument("CFG builder: invalid comparison opcode");
    const auto found = values_.find(lhs);
    if (found == values_.end() || !integer(found->second))
        throw std::invalid_argument("CFG builder: comparison left operand is invalid");
    requireValue(rhs, found->second);
    Instruction ins; ins.op = op; ins.type = Type::I1; ins.lhs = lhs; ins.rhs = rhs;
    return define(std::move(ins));
}
ValueId Builder::phi(Type type, std::vector<PhiIncoming> incoming) {
    if (type == Type::Invalid) throw std::invalid_argument("CFG builder: phi type is invalid");
    for (const auto& item : incoming) requireValue(item.value, type);
    Instruction ins; ins.op = Op::Phi; ins.type = type; ins.incoming = std::move(incoming);
    return define(std::move(ins));
}
Type Builder::valueType(ValueId value) const {
    const auto found = values_.find(value);
    if (value == 0 || found == values_.end())
        throw std::invalid_argument("CFG builder: requested type for an undefined value");
    return found->second;
}
void Builder::setPhiIncoming(ValueId result, std::vector<PhiIncoming> incoming) {
    const auto value = values_.find(result);
    if (value == values_.end()) throw std::invalid_argument("CFG builder: phi result is undefined");
    for (const auto& item : incoming) requireValue(item.value, value->second);
    for (auto& block : function_.blocks) {
        for (auto& instruction : block.instructions) {
            if (instruction.result != result) continue;
            if (instruction.op != Op::Phi) throw std::invalid_argument("CFG builder: result is not a phi instruction");
            instruction.incoming = std::move(incoming);
            return;
        }
    }
    throw std::invalid_argument("CFG builder: phi instruction was not found");
}
void Builder::branch(BlockId target) {
    requireOpen(); currentBlock().terminator = {TerminatorKind::Branch, 0, target, 0, 0, Type::Invalid};
}
void Builder::conditionalBranch(ValueId condition, BlockId ifTrue, BlockId ifFalse) {
    requireValue(condition, Type::I1); requireOpen();
    currentBlock().terminator = {TerminatorKind::ConditionalBranch, condition, ifTrue, ifFalse, 0, Type::Invalid};
}
void Builder::returnValue(Type type, ValueId value) {
    requireValue(value, type); requireOpen();
    currentBlock().terminator = {TerminatorKind::Return, 0, 0, 0, value, type};
}
void Builder::returnVoid() {
    requireOpen(); currentBlock().terminator = {TerminatorKind::ReturnVoid, 0, 0, 0, 0, Type::Invalid};
}
Function Builder::finish() const {
    const Verification result = verify(function_);
    if (!result.valid()) throw std::invalid_argument(
        result.diagnostics.front().code + ": " + result.diagnostics.front().message);
    return function_;
}
} // namespace volt::ir::cfg
