#include "rv64_cfg_codegen.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace volt::backend::rv64 {
namespace {
using namespace ir::cfg;
constexpr std::uint32_t kZero = 0;
constexpr std::uint32_t kSp = 2;
constexpr std::uint32_t kT0 = 5;
constexpr std::uint32_t kT1 = 6;
constexpr std::uint32_t kT2 = 7;
constexpr std::uint32_t kA0 = 10;
constexpr std::uint32_t kA7 = 17;

struct Patch {
    std::size_t at = 0;
    BlockId target = 0;
    bool conditional = false;
};

std::uint32_t encodeI(std::int32_t imm, std::uint32_t rs1,
                      std::uint32_t funct3, std::uint32_t rd,
                      std::uint32_t opcode) {
    return ((static_cast<std::uint32_t>(imm) & 0xFFFU) << 20U) |
           (rs1 << 15U) | (funct3 << 12U) | (rd << 7U) | opcode;
}
std::uint32_t encodeR(std::uint32_t funct7, std::uint32_t rs2,
                      std::uint32_t rs1, std::uint32_t funct3,
                      std::uint32_t rd, std::uint32_t opcode) {
    return (funct7 << 25U) | (rs2 << 20U) | (rs1 << 15U) |
           (funct3 << 12U) | (rd << 7U) | opcode;
}
std::uint32_t encodeS(std::int32_t imm, std::uint32_t rs2,
                      std::uint32_t rs1, std::uint32_t funct3,
                      std::uint32_t opcode) {
    const auto value = static_cast<std::uint32_t>(imm) & 0xFFFU;
    return ((value >> 5U) << 25U) | (rs2 << 20U) | (rs1 << 15U) |
           (funct3 << 12U) | ((value & 0x1FU) << 7U) | opcode;
}
std::uint32_t encodeJal(std::int32_t offset, std::uint32_t rd = 0U) {
    const auto value = static_cast<std::uint32_t>(offset);
    return (((value >> 20U) & 1U) << 31U) |
           (((value >> 1U) & 0x3FFU) << 21U) |
           (((value >> 11U) & 1U) << 20U) |
           (((value >> 12U) & 0xFFU) << 12U) | (rd << 7U) | 0x6FU;
}
std::uint32_t encodeBranch(std::int32_t offset, std::uint32_t rs1,
                           std::uint32_t rs2, std::uint32_t funct3) {
    const auto value = static_cast<std::uint32_t>(offset);
    return (((value >> 12U) & 1U) << 31U) |
           (((value >> 5U) & 0x3FU) << 25U) |
           (rs2 << 20U) | (rs1 << 15U) | (funct3 << 12U) |
           (((value >> 1U) & 0xFU) << 8U) |
           (((value >> 11U) & 1U) << 7U) | 0x63U;
}
bool fitsSigned(std::int64_t value, unsigned bits) {
    const std::int64_t minimum = -(std::int64_t{1} << (bits - 1U));
    const std::int64_t maximum = (std::int64_t{1} << (bits - 1U)) - 1;
    return value >= minimum && value <= maximum;
}
} // namespace

CfgCodegenResult emitCfg(const Function& function, bool returnsToCaller) {
    CfgCodegenResult result;
    const auto verified = verify(function);
    if (!verified.valid()) {
        for (const auto& diagnostic : verified.diagnostics)
            result.diagnostics.push_back(diagnostic.code + ": " + diagnostic.message);
        return result;
    }
    for (const auto& block : function.blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.type != ir::Type::I32 && instruction.type != ir::Type::I64 && instruction.type != ir::Type::I1) {
                result.diagnostics.push_back("VRCFG011: RV64 CFG codegen currently supports i32, i64 and i1 values only");
                return result;
            }
            const bool arithmetic = instruction.op == Op::Add || instruction.op == Op::Subtract ||
                instruction.op == Op::Multiply || instruction.op == Op::Divide || instruction.op == Op::Remainder ||
                instruction.op == Op::Negate;
            if (arithmetic && instruction.type != ir::Type::I32 && instruction.type != ir::Type::I64) {
                result.diagnostics.push_back("VRCFG013: RV64 CFG arithmetic requires i32 or i64 values");
                return result;
            }
        }
        if (block.terminator.kind == TerminatorKind::Return &&
            block.terminator.return_type != ir::Type::I32 &&
            block.terminator.return_type != ir::Type::I64) {
            result.diagnostics.push_back("VRCFG012: RV64 CFG returns require an i32 or i64 value");
            return result;
        }
    }

    std::uint32_t maxOutgoingStackArguments = 0;
    bool hasCalls = false;
    for (const auto& block : function.blocks)
        for (const auto& instruction : block.instructions) {
            if (instruction.op != Op::Call) continue;
            hasCalls = true;
            if (instruction.arguments.size() > 8)
                maxOutgoingStackArguments = std::max(maxOutgoingStackArguments,
                    static_cast<std::uint32_t>(instruction.arguments.size() - 8));
        }
    const std::uint32_t outgoingArea =
        (maxOutgoingStackArguments * 8U + 15U) & ~15U;
    std::unordered_map<ValueId, std::uint32_t> slots;
    std::uint32_t nextSlot = 0;
    std::uint32_t maxPhiCopies = 0;
    for (const auto& block : function.blocks) {
        std::uint32_t phiCount = 0;
        for (const auto& instruction : block.instructions) {
            slots.emplace(instruction.result, outgoingArea + nextSlot++ * 8U);
            if (instruction.op == Op::Phi) ++phiCount;
        }
        maxPhiCopies = std::max(maxPhiCopies, phiCount);
    }
    const std::uint32_t scratchBase = outgoingArea + nextSlot * 8U;
    const std::uint32_t raOffset = (scratchBase + maxPhiCopies * 8U + 7U) & ~7U;
    const bool saveReturnAddress = returnsToCaller && hasCalls;
    const std::uint32_t rawFrame = raOffset + (saveReturnAddress ? 8U : 0U);
    const std::uint32_t frame = (rawFrame + 15U) & ~15U;
    if (frame > 2032U) {
        result.diagnostics.push_back("VRCFG001: CFG stack frame exceeds the supported 2032-byte limit");
        return result;
    }
    result.stackFrameBytes = frame;

    std::vector<Patch> patches;
    std::unordered_map<BlockId, std::size_t> blockOffsets;
    std::vector<std::uint32_t>& code = result.instructions;
    const auto emit = [&](std::uint32_t word) { code.push_back(word); };
    const auto emitLoad = [&](std::uint32_t reg, std::uint32_t offset) {
        if (offset > 2047U) throw std::runtime_error("VRCFG002: stack load offset exceeds signed 12-bit range");
        emit(encodeI(static_cast<std::int32_t>(offset), kSp, 3U, reg, 0x03U));
    };
    const auto emitStore = [&](std::uint32_t reg, std::uint32_t offset) {
        if (offset > 2047U) throw std::runtime_error("VRCFG003: stack store offset exceeds signed 12-bit range");
        emit(encodeS(static_cast<std::int32_t>(offset), reg, kSp, 3U, 0x23U));
    };
    const auto emitI32 = [&](std::uint32_t rd, std::int32_t value) {
        if (fitsSigned(value, 12)) {
            emit(encodeI(value, kZero, 0U, rd, 0x13U));
            return;
        }
        const std::int64_t high = (static_cast<std::int64_t>(value) + 0x800LL) >> 12U;
        const std::int64_t low = static_cast<std::int64_t>(value) - (high * 4096LL);
        emit((static_cast<std::uint32_t>(high) & 0xFFFFFU) << 12U | (rd << 7U) | 0x37U);
        emit(encodeI(static_cast<std::int32_t>(low), rd, 0U, rd, 0x1BU)); // addiw: sign-extend the 32-bit result
    };
    const auto emitI64 = [&](auto&& self, std::uint32_t rd, std::int64_t value) -> void {
        if (fitsSigned(value, 32)) {
            emitI32(rd, static_cast<std::int32_t>(value));
            return;
        }
        std::int64_t low = value & 0xFFFLL;
        if (low >= 0x800LL) low -= 0x1000LL;
        const std::int64_t high = (value - low) >> 12U;
        self(self, rd, high);
        emit(encodeI(12, rd, 1U, rd, 0x13U)); // slli rd, rd, 12
        if (low != 0) emit(encodeI(static_cast<std::int32_t>(low), rd, 0U, rd, 0x13U));
    };
    const auto emitJump = [&](BlockId target) {
        patches.push_back({code.size(), target, false});
        emit(0x0000006FU);
    };
    const auto emitPhiCopies = [&](BlockId predecessor, BlockId target) {
        const auto targetBlock = std::find_if(function.blocks.begin(), function.blocks.end(),
            [target](const BasicBlock& item) { return item.id == target; });
        if (targetBlock == function.blocks.end()) throw std::runtime_error("VRCFG004: branch target disappeared");
        std::vector<std::pair<std::uint32_t, std::uint32_t>> copies;
        for (const auto& instruction : targetBlock->instructions) {
            if (instruction.op != Op::Phi) break;
            const auto incoming = std::find_if(instruction.incoming.begin(), instruction.incoming.end(),
                [predecessor](const PhiIncoming& item) { return item.predecessor == predecessor; });
            if (incoming == instruction.incoming.end())
                throw std::runtime_error("VRCFG005: phi has no value for an incoming edge");
            copies.emplace_back(slots.at(incoming->value), slots.at(instruction.result));
        }
        for (std::size_t i = 0; i < copies.size(); ++i) {
            emitLoad(kT0, copies[i].first);
            emitStore(kT0, scratchBase + static_cast<std::uint32_t>(i) * 8U);
        }
        for (std::size_t i = 0; i < copies.size(); ++i) {
            emitLoad(kT0, scratchBase + static_cast<std::uint32_t>(i) * 8U);
            emitStore(kT0, copies[i].second);
        }
    };

    if (frame != 0) emit(encodeI(-static_cast<std::int32_t>(frame), kSp, 0U, kSp, 0x13U));
    if (saveReturnAddress) emit(encodeS(static_cast<std::int32_t>(raOffset), 1U, kSp, 3U, 0x23U));

    try {
        for (const auto& block : function.blocks) {
            blockOffsets.emplace(block.id, code.size());
            for (const auto& instruction : block.instructions) {
                if (instruction.op == Op::Phi) continue;
                switch (instruction.op) {
                case Op::Constant:
                    if (instruction.type == ir::Type::I64)
                        emitI64(emitI64, kT0, instruction.immediate);
                    else
                        emitI32(kT0, static_cast<std::int32_t>(instruction.immediate));
                    emitStore(kT0, slots.at(instruction.result));
                    break;
                case Op::Parameter: {
                    const auto index = static_cast<std::uint32_t>(instruction.immediate);
                    if (index < 8U) {
                        emitStore(kA0 + index, slots.at(instruction.result));
                    } else {
                        const std::uint64_t incomingOffset =
                            static_cast<std::uint64_t>(frame) + static_cast<std::uint64_t>(index - 8U) * 8U;
                        if (incomingOffset > 2047U)
                            throw std::runtime_error("VRCFG019: stack-passed parameter exceeds RV64 load-immediate range");
                        emitLoad(kT0, static_cast<std::uint32_t>(incomingOffset));
                        emitStore(kT0, slots.at(instruction.result));
                    }
                    break;
                }
                case Op::Call:
                    for (std::size_t i = 0; i < instruction.arguments.size(); ++i) {
                        if (i < 8U) {
                            emitLoad(kA0 + static_cast<std::uint32_t>(i), slots.at(instruction.arguments[i]));
                        } else {
                            emitLoad(kT0, slots.at(instruction.arguments[i]));
                            emitStore(kT0, static_cast<std::uint32_t>(i - 8U) * 8U);
                        }
                    }
                    result.callRelocations.push_back({code.size(), instruction.callee});
                    emit(encodeJal(0, 1U));
                    emitStore(kA0, slots.at(instruction.result));
                    break;
                case Op::Negate:
                    emitLoad(kT0, slots.at(instruction.lhs));
                    emit(encodeR(0x20U, kT0, kZero, 0U, kT1,
                        instruction.type == ir::Type::I64 ? 0x33U : 0x3BU));
                    emitStore(kT1, slots.at(instruction.result));
                    break;
                case Op::Add: case Op::Subtract: case Op::Multiply: case Op::Divide: case Op::Remainder: {
                    emitLoad(kT0, slots.at(instruction.lhs));
                    emitLoad(kT1, slots.at(instruction.rhs));
                    const std::uint32_t opcode = instruction.type == ir::Type::I64 ? 0x33U : 0x3BU;
                    if (instruction.op == Op::Add) emit(encodeR(0U, kT1, kT0, 0U, kT2, opcode));
                    if (instruction.op == Op::Subtract) emit(encodeR(0x20U, kT1, kT0, 0U, kT2, opcode));
                    if (instruction.op == Op::Multiply) emit(encodeR(1U, kT1, kT0, 0U, kT2, opcode));
                    if (instruction.op == Op::Divide) emit(encodeR(1U, kT1, kT0, 4U, kT2, opcode));
                    if (instruction.op == Op::Remainder) emit(encodeR(1U, kT1, kT0, 6U, kT2, opcode));
                    emitStore(kT2, slots.at(instruction.result));
                    break;
                }
                case Op::CompareEqual: case Op::CompareNotEqual:
                    emitLoad(kT0, slots.at(instruction.lhs));
                    emitLoad(kT1, slots.at(instruction.rhs));
                    emit(encodeR(0U, kT1, kT0, 4U, kT2, 0x33U)); // xor
                    if (instruction.op == Op::CompareEqual)
                        emit(encodeI(1, kT2, 3U, kT2, 0x13U)); // sltiu t2, t2, 1
                    else
                        emit(encodeR(0U, kT2, kZero, 3U, kT2, 0x33U)); // sltu t2, zero, t2
                    emitStore(kT2, slots.at(instruction.result));
                    break;
                case Op::CompareLess: case Op::CompareLessEqual:
                    emitLoad(kT0, slots.at(instruction.lhs));
                    emitLoad(kT1, slots.at(instruction.rhs));
                    if (instruction.op == Op::CompareLess)
                        emit(encodeR(0U, kT1, kT0, 2U, kT2, 0x33U)); // slt t2, lhs, rhs
                    else {
                        emit(encodeR(0U, kT0, kT1, 2U, kT2, 0x33U)); // slt t2, rhs, lhs
                        emit(encodeI(1, kT2, 4U, kT2, 0x13U)); // xori t2, t2, 1
                    }
                    emitStore(kT2, slots.at(instruction.result));
                    break;
                case Op::Phi:
                    break;
                }
            }

            const auto& term = block.terminator;
            if (term.kind == TerminatorKind::Branch) {
                emitPhiCopies(block.id, term.true_target);
                emitJump(term.true_target);
            } else if (term.kind == TerminatorKind::ConditionalBranch) {
                emitLoad(kT0, slots.at(term.condition));
                const std::size_t branchAt = code.size();
                emit(0x00000063U);
                emitPhiCopies(block.id, term.false_target);
                emitJump(term.false_target);
                const std::size_t trueStub = code.size();
                patches.push_back({branchAt, static_cast<BlockId>(trueStub), true});
                emitPhiCopies(block.id, term.true_target);
                emitJump(term.true_target);
            } else if (term.kind == TerminatorKind::Return) {
                emitLoad(kA0, slots.at(term.return_value));
                if (saveReturnAddress) emit(encodeI(static_cast<std::int32_t>(raOffset), kSp, 3U, 1U, 0x03U));
                if (frame != 0) emit(encodeI(static_cast<std::int32_t>(frame), kSp, 0U, kSp, 0x13U));
                if (returnsToCaller) emit(encodeI(0, 1U, 0U, kZero, 0x67U));
                else { emit(encodeI(0, kZero, 0U, kA7, 0x13U)); emit(0x00000073U); }
            } else {
                throw std::runtime_error("VRCFG006: only value-returning integer CFG functions are supported");
            }
        }

        for (const auto& patch : patches) {
            std::size_t targetOffset = 0;
            if (patch.conditional) targetOffset = patch.target;
            else {
                const auto target = blockOffsets.find(patch.target);
                if (target == blockOffsets.end())
                    throw std::runtime_error("VRCFG007: branch target has no emitted block");
                targetOffset = target->second;
            }
            const std::int64_t deltaBytes =
                (static_cast<std::int64_t>(targetOffset) - static_cast<std::int64_t>(patch.at)) * 4;
            if ((deltaBytes & 1LL) != 0)
                throw std::runtime_error("VRCFG008: branch target is not instruction aligned");
            if (patch.conditional) {
                if (!fitsSigned(deltaBytes, 13))
                    throw std::runtime_error("VRCFG009: conditional branch target exceeds B-type range");
                code[patch.at] = encodeBranch(static_cast<std::int32_t>(deltaBytes), kT0, kZero, 1U);
            } else {
                if (!fitsSigned(deltaBytes, 21))
                    throw std::runtime_error("VRCFG010: jump target exceeds J-type range");
                code[patch.at] = encodeJal(static_cast<std::int32_t>(deltaBytes));
            }
        }
    } catch (const std::exception& error) {
        result.instructions.clear();
        result.diagnostics.push_back(error.what());
    }
    return result;
}


CfgCodegenResult emitModule(const std::vector<Function>& functions, const std::string& entryName) {
    CfgCodegenResult result;
    if (functions.empty()) {
        result.diagnostics.push_back("VRCFG014: module must contain at least one function");
        return result;
    }
    std::unordered_map<std::string, std::size_t> symbols;
    for (std::size_t i = 0; i < functions.size(); ++i) {
        if (functions[i].name.empty() || !symbols.emplace(functions[i].name, i).second) {
            result.diagnostics.push_back("VRCFG015: module function names must be non-empty and unique");
            return result;
        }
    }
    if (!symbols.contains(entryName)) {
        result.diagnostics.push_back("VRCFG016: module entry function was not found");
        return result;
    }
    std::vector<std::size_t> order{symbols.at(entryName)};
    for (std::size_t i = 0; i < functions.size(); ++i)
        if (i != order.front()) order.push_back(i);
    std::unordered_map<std::string, std::size_t> offsets;
    for (std::size_t index : order) {
        const Function& function = functions[index];
        offsets.emplace(function.name, result.instructions.size());
        auto emitted = emitCfg(function, function.name != entryName);
        if (!emitted.valid()) {
            result.diagnostics.insert(result.diagnostics.end(), emitted.diagnostics.begin(), emitted.diagnostics.end());
            result.instructions.clear();
            result.callRelocations.clear();
            return result;
        }
        const std::size_t base = result.instructions.size();
        result.instructions.insert(result.instructions.end(), emitted.instructions.begin(), emitted.instructions.end());
        result.stackFrameBytes = std::max(result.stackFrameBytes, emitted.stackFrameBytes);
        for (auto relocation : emitted.callRelocations) {
            relocation.instruction += base;
            result.callRelocations.push_back(std::move(relocation));
        }
    }
    for (const auto& relocation : result.callRelocations) {
        const auto target = offsets.find(relocation.symbol);
        if (target == offsets.end()) {
            result.diagnostics.push_back("VRCFG017: unresolved function symbol '" + relocation.symbol + "'");
            result.instructions.clear();
            return result;
        }
        const std::int64_t deltaBytes =
            (static_cast<std::int64_t>(target->second) - static_cast<std::int64_t>(relocation.instruction)) * 4;
        if (!fitsSigned(deltaBytes, 21)) {
            result.diagnostics.push_back("VRCFG018: function call target exceeds RV64 JAL range");
            result.instructions.clear();
            return result;
        }
        result.instructions[relocation.instruction] = encodeJal(static_cast<std::int32_t>(deltaBytes), 1U);
    }
    result.callRelocations.clear();
    return result;
}

} // namespace volt::backend::rv64
