#include "cfg_lowering.hpp"

#include "../frontend/ast_validation.hpp"
#include "../sema/basic_semantic.hpp"
#include "../module/module_resolver.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace volt::ir::cfg {
namespace {
using frontend::AstKind;
using frontend::AstNode;
struct Binding { ValueId value = 0; Type type = Type::Invalid; bool mutableValue = true; };
using Environment = std::unordered_map<std::string, Binding>;

constexpr Type kI32 = Type::I32;
constexpr Type kI64 = Type::I64;

std::vector<std::string> sortedNames(const Environment& values) {
    std::vector<std::string> names;
    names.reserve(values.size());
    for (const auto& item : values) names.push_back(item.first);
    std::sort(names.begin(), names.end());
    return names;
}

std::int64_t integerLiteral(const AstNode& node) {
    std::int64_t value = 0;
    const auto parsed = std::from_chars(node.value.data(),
        node.value.data() + node.value.size(), value, 10);
    if (node.value.empty() || parsed.ec != std::errc{} ||
        parsed.ptr != node.value.data() + node.value.size())
        throw std::invalid_argument("VCFGLOW001: invalid signed integer literal");
    return value;
}

struct FunctionSignature {
    std::vector<Type> parameterTypes;
    Type resultType = kI32;
};

struct EdgeState {
    BlockId predecessor = 0;
    Environment values;
};

struct LoopState {
    BlockId header = 0;
    BlockId exit = 0;
    std::unordered_map<std::string, ValueId> headerValues;
    std::vector<EdgeState> backedges;
    std::vector<EdgeState> breaks;
};

class AstCfgLowerer final {
public:
    AstCfgLowerer(std::string name,
                  std::unordered_map<std::string, const AstNode*> functions,
                  std::unordered_map<std::string, std::string> importedSymbols = {},
                  std::unordered_map<std::string, FunctionSignature> importedSignatures = {})
        : builder_(std::move(name)), functions_(std::move(functions)),
          importedSymbols_(std::move(importedSymbols)),
          importedSignatures_(std::move(importedSignatures)) {
        current_ = builder_.createBlock();
    }

    Function lower(const AstNode& body, const AstNode* declaration = nullptr) {
        Environment values;
        returnType_ = kI32;
        if (declaration != nullptr) {
            std::uint32_t parameterIndex = 0;
            for (const auto& child : declaration->children) {
                if (child->kind == AstKind::TypeExpr)
                    returnType_ = child->value == "i64" ? kI64 : kI32;
                if (child->kind != AstKind::ParameterDecl) continue;
                if (child->children.size() != 1 || child->children.front()->kind != AstKind::TypeExpr)
                    throw std::invalid_argument("VCFGLOW041: function parameter requires a scalar type");
                const Type parameterType = child->children.front()->value == "i64" ? kI64 :
                    child->children.front()->value == "i32" ? kI32 : Type::Invalid;
                if (parameterType == Type::Invalid)
                    throw std::invalid_argument("VCFGLOW041: RV64 function ABI currently supports i32 and i64 parameters only");
                const ValueId value = builder_.parameter(parameterType, parameterIndex++);
                values.emplace(child->value, Binding{value, parameterType, false});
            }
        }
        lowerBlock(body, values, true);
        if (!terminated_)
            throw std::invalid_argument("VCFGLOW002: every reachable function path must return");
        return builder_.finish();
    }

private:
    void setBlock(BlockId block) {
        builder_.setInsertPoint(block);
        current_ = block;
        terminated_ = false;
    }

    void branch(BlockId target) {
        builder_.branch(target);
        terminated_ = true;
    }

    void returnValue(ValueId value) {
        if (builder_.valueType(value) != returnType_)
            throw std::invalid_argument("VCFGLOW045: return value does not match the function result type");
        builder_.returnValue(returnType_, value);
        terminated_ = true;
    }

    ValueId expression(const AstNode& node, const Environment& values) {
        if (node.kind == AstKind::LiteralExpr) {
            if (node.value == "true" || node.value == "false")
                return builder_.constant(Type::I1, node.value == "true" ? 1 : 0);
            const std::int64_t literal = integerLiteral(node);
            const Type literalType = literal < std::numeric_limits<std::int32_t>::min() ||
                literal > std::numeric_limits<std::int32_t>::max() ? kI64 : kI32;
            return builder_.constant(literalType, literal);
        }
        if (node.kind == AstKind::IdentifierExpr) {
            const auto found = values.find(node.value);
            if (found == values.end())
                throw std::invalid_argument("VCFGLOW003: local value is unavailable: '" + node.value + "'");
            return found->second.value;
        }
        if (node.kind == AstKind::UnaryExpr) {
            if (node.children.size() != 1)
                throw std::invalid_argument("VCFGLOW004: malformed unary expression");
            if (node.value == "-" && node.children.front()->kind == AstKind::LiteralExpr &&
                node.children.front()->value == "2147483648")
                return builder_.constant(kI32, std::numeric_limits<std::int32_t>::min());
            if (node.value == "-" && node.children.front()->kind == AstKind::LiteralExpr &&
                node.children.front()->value == "9223372036854775808")
                return builder_.constant(kI64, std::numeric_limits<std::int64_t>::min());
            const ValueId operand = expression(*node.children.front(), values);
            if (node.value == "+") return operand;
            if (node.value == "-") return builder_.negate(builder_.valueType(operand), operand);
            if (node.value == "not") {
                if (builder_.valueType(operand) != Type::I1)
                    throw std::invalid_argument("VCFGLOW030: 'not' requires a bool operand");
                const ValueId falseValue = builder_.constant(Type::I1, 0);
                return builder_.compare(Op::CompareEqual, operand, falseValue);
            }
            throw std::invalid_argument("VCFGLOW005: unsupported unary operator '" + node.value + "'");
        }
        if (node.kind == AstKind::CallExpr) {
            if (node.children.empty())
                throw std::invalid_argument("VCFGLOW032: call expression has no callee");
            std::string symbol;
            const AstNode& callee = *node.children.front();
            if (callee.kind == AstKind::IdentifierExpr) {
                const auto found = functions_.find(callee.value);
                if (found == functions_.end())
                    throw std::invalid_argument("VCFGLOW033: unknown function '" + callee.value + "' during CFG lowering");
                symbol = callee.value;
            } else if (callee.kind == AstKind::MemberExpr && !callee.children.empty() &&
                       callee.children.front()->kind == AstKind::IdentifierExpr) {
                const std::string key = callee.children.front()->value + "." + callee.value;
                const auto found = importedSymbols_.find(key);
                if (found == importedSymbols_.end())
                    throw std::invalid_argument("VCFGLOW044: unresolved imported function '" + key + "' during CFG lowering");
                symbol = found->second;
            } else {
                throw std::invalid_argument("VCFGLOW032: unsupported call target during CFG lowering");
            }
            const AstNode* targetDeclaration = nullptr;
            const FunctionSignature* importedSignature = nullptr;
            if (callee.kind == AstKind::IdentifierExpr) {
                targetDeclaration = functions_.at(callee.value);
            } else if (callee.kind == AstKind::MemberExpr && !callee.children.empty() &&
                       callee.children.front()->kind == AstKind::IdentifierExpr) {
                const std::string key = callee.children.front()->value + "." + callee.value;
                const auto found = importedSignatures_.find(key);
                if (found != importedSignatures_.end()) importedSignature = &found->second;
            }
            std::vector<Type> parameterTypes;
            Type resultType = kI32;
            if (importedSignature != nullptr) {
                parameterTypes = importedSignature->parameterTypes;
                resultType = importedSignature->resultType;
            }
            if (targetDeclaration != nullptr) {
                for (const auto& child : targetDeclaration->children) {
                    if (child->kind == AstKind::ParameterDecl) {
                        if (child->children.size() != 1)
                            throw std::invalid_argument("VCFGLOW047: malformed callee parameter type");
                        const auto& typeName = child->children.front()->value;
                        parameterTypes.push_back(typeName == "i64" ? kI64 :
                            typeName == "i32" ? kI32 : Type::Invalid);
                    } else if (child->kind == AstKind::TypeExpr) {
                        resultType = child->value == "i64" ? kI64 : kI32;
                    }
                }
            }
            const bool hasSignature = targetDeclaration != nullptr || importedSignature != nullptr;
            if (hasSignature && parameterTypes.size() != node.children.size() - 1)
                throw std::invalid_argument("VCFGLOW048: call argument count does not match callee signature");
            std::vector<ValueId> arguments;
            arguments.reserve(node.children.size() - 1);
            for (std::size_t i = 1; i < node.children.size(); ++i) {
                const ValueId argument = expression(*node.children[i], values);
                const Type argumentType = builder_.valueType(argument);
                if (argumentType != kI32 && argumentType != kI64)
                    throw std::invalid_argument("VCFGLOW039: RV64 ABI supports i32 and i64 arguments only");
                const Type parameterType = hasSignature ? parameterTypes[i - 1] : Type::Invalid;
                const bool validArgumentType = !hasSignature || argumentType == parameterType ||
                    (argumentType == kI32 && parameterType == kI64);
                if (!validArgumentType)
                    throw std::invalid_argument("VCFGLOW049: call argument type does not match callee parameter");
                arguments.push_back(argument);
            }
            return builder_.call(resultType, std::move(symbol), std::move(arguments));
        }
        if (node.kind == AstKind::BinaryExpr) {
            if (node.children.size() != 2)
                throw std::invalid_argument("VCFGLOW006: malformed binary expression");
            if (node.value == "and" || node.value == "or")
                return logicalValue(node, values);
            const ValueId lhs = expression(*node.children[0], values);
            const ValueId rhs = expression(*node.children[1], values);
            const Type operandType = builder_.valueType(lhs);
            if (builder_.valueType(rhs) != operandType)
                throw std::invalid_argument("VCFGLOW046: arithmetic operands must have matching integer types");
            if (node.value == "+") return builder_.binary(Op::Add, operandType, lhs, rhs);
            if (node.value == "-") return builder_.binary(Op::Subtract, operandType, lhs, rhs);
            if (node.value == "*") return builder_.binary(Op::Multiply, operandType, lhs, rhs);
            if (node.value == "/") return builder_.binary(Op::Divide, operandType, lhs, rhs);
            if (node.value == "%") return builder_.binary(Op::Remainder, operandType, lhs, rhs);
            if (node.value == "==") return builder_.compare(Op::CompareEqual, lhs, rhs);
            if (node.value == "!=") return builder_.compare(Op::CompareNotEqual, lhs, rhs);
            if (node.value == "<") return builder_.compare(Op::CompareLess, lhs, rhs);
            if (node.value == "<=") return builder_.compare(Op::CompareLessEqual, lhs, rhs);
            if (node.value == ">") return builder_.compare(Op::CompareLess, rhs, lhs);
            if (node.value == ">=") return builder_.compare(Op::CompareLessEqual, rhs, lhs);
            throw std::invalid_argument("VCFGLOW007: unsupported binary operator '" + node.value + "'");
        }
        throw std::invalid_argument("VCFGLOW008: unsupported expression node '" +
            std::string(frontend::astKindName(node.kind)) + "'");
    }

    ValueId logicalValue(const AstNode& node, const Environment& values) {
        const BlockId trueBlock = builder_.createBlock();
        const BlockId falseBlock = builder_.createBlock();
        const BlockId mergeBlock = builder_.createBlock();
        branchCondition(node, values, trueBlock, falseBlock);

        setBlock(trueBlock);
        const BlockId truePredecessor = current_;
        const ValueId trueValue = builder_.constant(Type::I1, 1);
        branch(mergeBlock);

        setBlock(falseBlock);
        const BlockId falsePredecessor = current_;
        const ValueId falseValue = builder_.constant(Type::I1, 0);
        branch(mergeBlock);

        setBlock(mergeBlock);
        return builder_.phi(Type::I1, {
            {truePredecessor, trueValue},
            {falsePredecessor, falseValue}
        });
    }

    ValueId condition(const AstNode& node, const Environment& values) {
        const ValueId test = expression(node, values);
        if (builder_.valueType(test) != Type::I1)
            throw std::invalid_argument("VCFGLOW009: condition expression must have bool type");
        return test;
    }

    void branchCondition(const AstNode& node, const Environment& values,
                         BlockId trueTarget, BlockId falseTarget,
                         std::vector<BlockId>* truePredecessors = nullptr,
                         std::vector<BlockId>* falsePredecessors = nullptr) {
        if (node.kind == AstKind::UnaryExpr && node.value == "not" && node.children.size() == 1) {
            branchCondition(*node.children.front(), values, falseTarget, trueTarget,
                            falsePredecessors, truePredecessors);
            return;
        }
        if (node.kind == AstKind::BinaryExpr && node.children.size() == 2 &&
            node.value == "and") {
            const BlockId rhs = builder_.createBlock();
            branchCondition(*node.children[0], values, rhs, falseTarget,
                            nullptr, falsePredecessors);
            setBlock(rhs);
            branchCondition(*node.children[1], values, trueTarget, falseTarget,
                            truePredecessors, falsePredecessors);
            return;
        }
        if (node.kind == AstKind::BinaryExpr && node.children.size() == 2 &&
            node.value == "or") {
            const BlockId rhs = builder_.createBlock();
            branchCondition(*node.children[0], values, trueTarget, rhs,
                            truePredecessors, nullptr);
            setBlock(rhs);
            branchCondition(*node.children[1], values, trueTarget, falseTarget,
                            truePredecessors, falsePredecessors);
            return;
        }
        const ValueId test = condition(node, values);
        const BlockId predecessor = current_;
        builder_.conditionalBranch(test, trueTarget, falseTarget);
        terminated_ = true;
        if (truePredecessors) truePredecessors->push_back(predecessor);
        if (falsePredecessors) falsePredecessors->push_back(predecessor);
    }

    void declaration(const AstNode& node, Environment& values, bool mutableValue) {
        if (scopeDeclarations_.empty())
            throw std::logic_error("VCFGLOW027: declaration emitted outside a lexical scope");
        if (scopeDeclarations_.back().contains(node.value))
            throw std::invalid_argument("VCFGLOW010: duplicate local in the current lowered scope: '" + node.value + "'");
        scopeDeclarations_.back().insert(node.value);
        const AstNode* initializer = nullptr;
        Type declaredType = Type::Invalid;
        for (const auto& child : node.children) {
            if (child->kind == AstKind::TypeExpr) {
                if (child->value == "i32") declaredType = Type::I32;
                else if (child->value == "i64") declaredType = Type::I64;
                else if (child->value == "bool") declaredType = Type::I1;
                else throw std::invalid_argument("VCFGLOW011: CFG lowering currently supports i32 and bool locals only");
            } else initializer = child.get();
        }
        if (!initializer)
            throw std::invalid_argument("VCFGLOW012: local requires an initializer for CFG lowering");
        const ValueId initialValue = expression(*initializer, values);
        const Type initialType = builder_.valueType(initialValue);
        if (declaredType == Type::Invalid) declaredType = initialType;
        if (initialType != declaredType)
            throw std::invalid_argument("VCFGLOW028: local initializer type does not match its declaration");
        values.insert_or_assign(node.value, Binding{initialValue, declaredType, mutableValue});
    }

    void restoreShadowedBindings(Environment& current, const Environment& outer,
                                 const std::unordered_set<std::string>& declared) {
        for (const auto& name : declared) {
            const auto previous = outer.find(name);
            if (previous == outer.end()) current.erase(name);
            else current.insert_or_assign(name, previous->second);
        }
    }

    Environment mergeEnvironments(BlockId merge, const std::vector<EdgeState>& edges,
                                  const Environment& visible) {
        Environment result = visible;
        if (edges.empty()) return result;
        setBlock(merge);
        for (const auto& name : sortedNames(visible)) {
            std::vector<PhiIncoming> incoming;
            ValueId first = 0;
            bool differs = false;
            for (const auto& edge : edges) {
                const auto found = edge.values.find(name);
                if (found == edge.values.end())
                    throw std::invalid_argument("VCFGLOW013: control-flow edge lost a visible local");
                incoming.push_back({edge.predecessor, found->second.value});
                if (first == 0) first = found->second.value;
                else if (first != found->second.value) differs = true;
            }
            result[name].value = differs
                ? builder_.phi(visible.at(name).type, std::move(incoming))
                : first;
        }
        return result;
    }

    void lowerIf(const AstNode& node, Environment& values) {
        if (node.children.size() < 2 || node.children.size() > 3)
            throw std::invalid_argument("VCFGLOW014: malformed if statement");
        const BlockId thenBlock = builder_.createBlock();
        const BlockId elseBlock = builder_.createBlock();
        branchCondition(*node.children[0], values, thenBlock, elseBlock);

        setBlock(thenBlock);
        Environment thenValues = values;
        lowerBlock(*node.children[1], thenValues, false);
        const bool thenFallsThrough = !terminated_;
        const BlockId thenPred = current_;
        if (thenFallsThrough) {
            // The merge block is created after both arms are lowered.
        }

        setBlock(elseBlock);
        Environment elseValues = values;
        if (node.children.size() == 3)
            lowerStatement(*node.children[2], elseValues);
        const bool elseFallsThrough = !terminated_;
        const BlockId elsePred = current_;

        if (!thenFallsThrough && !elseFallsThrough) {
            terminated_ = true;
            return;
        }

        const BlockId merge = builder_.createBlock();
        std::vector<EdgeState> edges;
        if (thenFallsThrough) {
            setBlock(thenPred);
            branch(merge);
            edges.push_back({thenPred, std::move(thenValues)});
        }
        if (elseFallsThrough) {
            setBlock(elsePred);
            branch(merge);
            edges.push_back({elsePred, std::move(elseValues)});
        }
        values = mergeEnvironments(merge, edges, values);
    }

    void lowerWhile(const AstNode& node, Environment& values) {
        if (node.children.size() != 2)
            throw std::invalid_argument("VCFGLOW015: malformed while statement");
        const BlockId preheader = current_;
        const Environment initial = values;
        const BlockId header = builder_.createBlock();
        const BlockId body = builder_.createBlock();
        const BlockId exit = builder_.createBlock();
        branch(header);

        setBlock(header);
        LoopState loop;
        loop.header = header;
        loop.exit = exit;
        Environment loopValues = initial;
        for (const auto& name : sortedNames(initial)) {
            const ValueId phi = builder_.phi(initial.at(name).type, {});
            loop.headerValues.emplace(name, phi);
            loopValues[name].value = phi;
        }
        std::vector<BlockId> conditionExitPredecessors;
        branchCondition(*node.children[0], loopValues, body, exit,
                        nullptr, &conditionExitPredecessors);

        setBlock(body);
        loops_.push_back(&loop);
        Environment bodyValues = loopValues;
        lowerBlock(*node.children[1], bodyValues, false);
        if (!terminated_) {
            const BlockId predecessor = current_;
            branch(header);
            loop.backedges.push_back({predecessor, std::move(bodyValues)});
        }
        loops_.pop_back();

        for (const auto& [name, phi] : loop.headerValues) {
            std::vector<PhiIncoming> incoming{{preheader, initial.at(name).value}};
            for (const auto& edge : loop.backedges)
                incoming.push_back({edge.predecessor, edge.values.at(name).value});
            builder_.setPhiIncoming(phi, std::move(incoming));
        }

        std::vector<EdgeState> exits;
        for (const BlockId predecessor : conditionExitPredecessors)
            exits.push_back({predecessor, loopValues});
        for (auto& edge : loop.breaks) exits.push_back(std::move(edge));
        values = mergeEnvironments(exit, exits, initial);
    }

    void lowerStatement(const AstNode& node, Environment& values) {
        if (terminated_) return;
        switch (node.kind) {
        case AstKind::BlockStmt: {
            Environment nested = values;
            lowerBlock(node, nested, false);
            if (!terminated_)
                for (auto& [name, value] : values) value = nested.at(name);
            break;
        }
        case AstKind::VariableDecl:
            declaration(node, values, true);
            break;
        case AstKind::ConstantDecl:
            declaration(node, values, false);
            break;
        case AstKind::AssignmentStmt: {
            if (node.children.size() != 2 || node.children[0]->kind != AstKind::IdentifierExpr)
                throw std::invalid_argument("VCFGLOW016: assignment target must be a local identifier");
            const auto found = values.find(node.children[0]->value);
            if (found == values.end())
                throw std::invalid_argument("VCFGLOW017: assignment target is not a lowered local");
            if (!found->second.mutableValue)
                throw std::invalid_argument("VCFGLOW031: cannot assign to immutable constant '" +
                    node.children[0]->value + "'");
            const ValueId assigned = expression(*node.children[1], values);
            if (builder_.valueType(assigned) != found->second.type)
                throw std::invalid_argument("VCFGLOW029: assignment value type does not match its local");
            found->second.value = assigned;
            break;
        }
        case AstKind::IfStmt:
            lowerIf(node, values);
            break;
        case AstKind::WhileStmt:
            lowerWhile(node, values);
            break;
        case AstKind::BreakStmt:
        case AstKind::ContinueStmt: {
            if (loops_.empty())
                throw std::invalid_argument("VCFGLOW018: loop-control statement is outside a loop");
            LoopState& loop = *loops_.back();
            const BlockId predecessor = current_;
            if (node.kind == AstKind::BreakStmt) {
                loop.breaks.push_back({predecessor, values});
                branch(loop.exit);
            } else {
                loop.backedges.push_back({predecessor, values});
                branch(loop.header);
            }
            break;
        }
        case AstKind::ReturnStmt:
            if (node.children.size() != 1)
                throw std::invalid_argument("VCFGLOW019: @main return requires exactly one i32 expression");
            returnValue(expression(*node.children.front(), values));
            break;
        case AstKind::ExprStmt:
            throw std::invalid_argument("VCFGLOW020: expression statements are not yet supported by CFG lowering");
        default:
            throw std::invalid_argument("VCFGLOW021: unsupported statement node '" +
                std::string(frontend::astKindName(node.kind)) + "'");
        }
    }

    void lowerBlock(const AstNode& block, Environment& values, bool entry) {
        if (block.kind != AstKind::BlockStmt)
            throw std::invalid_argument("VCFGLOW022: expected a block statement");

        const Environment outerValues = values;
        std::vector<std::pair<LoopState*, std::pair<std::size_t, std::size_t>>> edgeStarts;
        edgeStarts.reserve(loops_.size());
        for (LoopState* loop : loops_)
            edgeStarts.push_back({loop, {loop->breaks.size(), loop->backedges.size()}});
        scopeDeclarations_.emplace_back();

        for (const auto& statement : block.children) {
            if (terminated_) break;
            lowerStatement(*statement, values);
        }

        const auto declared = std::move(scopeDeclarations_.back());
        scopeDeclarations_.pop_back();
        restoreShadowedBindings(values, outerValues, declared);
        for (const auto& snapshot : edgeStarts) {
            LoopState& loop = *snapshot.first;
            const auto [breakStart, backedgeStart] = snapshot.second;
            for (std::size_t i = breakStart; i < loop.breaks.size(); ++i)
                restoreShadowedBindings(loop.breaks[i].values, outerValues, declared);
            for (std::size_t i = backedgeStart; i < loop.backedges.size(); ++i)
                restoreShadowedBindings(loop.backedges[i].values, outerValues, declared);
        }

        if (entry && !terminated_)
            throw std::invalid_argument("VCFGLOW023: @main must terminate with return");
    }

    Builder builder_;
    std::unordered_map<std::string, const AstNode*> functions_;
    std::unordered_map<std::string, std::string> importedSymbols_;
    std::unordered_map<std::string, FunctionSignature> importedSignatures_;
    std::unordered_set<std::string> callStack_;
    BlockId current_ = 0;
    bool terminated_ = false;
    std::vector<LoopState*> loops_;
    std::vector<std::unordered_set<std::string>> scopeDeclarations_;
    Type returnType_ = kI32;
};
} // namespace

namespace {
std::string moduleFunctionSymbol(const std::string& moduleName, const std::string& functionName) {
    std::string symbol = "__volt_mod_";
    for (const unsigned char ch : moduleName)
        symbol.push_back((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                         (ch >= '0' && ch <= '9') ? static_cast<char>(ch) : '_');
    symbol += "__" + functionName;
    return symbol;
}

std::string importQualifier(const AstNode& import) {
    if (!import.children.empty()) return import.children.front()->value;
    const auto separator = import.value.find_last_of('.');
    return import.value.substr(separator == std::string::npos ? 0 : separator + 1);
}

std::unordered_map<std::string, std::string> importedSymbolsFor(
    const frontend::AstProgram& source, const module::Resolution* resolution) {
    std::unordered_map<std::string, std::string> symbols;
    if (resolution == nullptr || source.root == nullptr) return symbols;
    for (const auto& child : source.root->children) {
        if (child->kind != AstKind::ImportDecl) continue;
        const auto imported = std::find_if(resolution->modules.begin(), resolution->modules.end(),
            [&](const auto& candidate) { return candidate.name == child->value; });
        if (imported == resolution->modules.end()) continue;
        const std::string qualifier = importQualifier(*child);
        for (const auto& function : imported->functions)
            symbols.emplace(qualifier + "." + function.name,
                            moduleFunctionSymbol(imported->name, function.name));
    }
    return symbols;
}

Type importedType(const std::string& name) {
    if (name == "i32") return kI32;
    if (name == "i64") return kI64;
    return Type::Invalid;
}

std::unordered_map<std::string, FunctionSignature> importedSignaturesFor(
    const frontend::AstProgram& source, const module::Resolution* resolution) {
    std::unordered_map<std::string, FunctionSignature> signatures;
    if (resolution == nullptr || source.root == nullptr) return signatures;
    for (const auto& child : source.root->children) {
        if (child->kind != AstKind::ImportDecl) continue;
        const auto imported = std::find_if(resolution->modules.begin(), resolution->modules.end(),
            [&](const auto& candidate) { return candidate.name == child->value; });
        if (imported == resolution->modules.end()) continue;
        const std::string qualifier = importQualifier(*child);
        for (const auto& function : imported->functions) {
            FunctionSignature signature;
            for (const auto& parameter : function.parameter_types)
                signature.parameterTypes.push_back(importedType(parameter));
            signature.resultType = importedType(function.result_type);
            signatures.emplace(qualifier + "." + function.name, std::move(signature));
        }
    }
    return signatures;
}
} // namespace

std::vector<Function> lowerAstModuleToCfg(const frontend::AstProgram& program,
                                          std::string entryName,
                                          const module::Resolution* resolution) {
    if (program.root == nullptr || program.root->kind != AstKind::Program)
        throw std::invalid_argument("VCFGLOW025: expected a Program AST root");
    sema::BasicSemanticOptions entryOptions{true, {}};
    if (resolution != nullptr)
        entryOptions.importedFunctions = sema::collectImportedFunctionInterfaces(program, *resolution);
    sema::BasicSemanticAnalyzer semanticAnalyzer;
    const auto semantic = semanticAnalyzer.analyze(program, std::move(entryOptions));
    for (const auto& diagnostic : semantic.diagnostics) {
        if (diagnostic.severity == sema::Diagnostic::Severity::Error)
            throw std::invalid_argument(diagnostic.code + ": " + diagnostic.message);
    }

    const AstNode* main = nullptr;
    std::unordered_map<std::string, const AstNode*> entryFunctions;
    std::vector<const AstNode*> entryDeclarations;
    for (const auto& child : program.root->children) {
        if (child->kind == AstKind::MainDecl) {
            if (main != nullptr)
                throw std::invalid_argument("VCFGLOW026: exactly one @main declaration is required");
            main = child.get();
        } else if (child->kind == AstKind::FunctionDecl) {
            if (!entryFunctions.emplace(child->value, child.get()).second)
                throw std::invalid_argument("VCFGLOW042: duplicate function declaration in CFG module");
            entryDeclarations.push_back(child.get());
        } else if (child->kind != AstKind::ImportDecl && child->kind != AstKind::ModuleDecl) {
            throw std::invalid_argument("VCFGLOW026: unsupported top-level declaration in CFG module");
        }
    }
    if (main == nullptr || main->children.size() != 1)
        throw std::invalid_argument("VCFGLOW026: expected one @main block and optional function declarations");

    std::vector<Function> moduleFunctions;
    AstCfgLowerer mainLowerer(entryName, entryFunctions, importedSymbolsFor(program, resolution),
        importedSignaturesFor(program, resolution));
    moduleFunctions.push_back(mainLowerer.lower(*main->children.front()));

    const auto lowerDeclaration = [&](const AstNode& declaration, const std::string& symbol,
                                      const frontend::AstProgram& source,
                                      const std::unordered_map<std::string, const AstNode*>& localFunctions) {
        const AstNode* body = nullptr;
        Type resultType = Type::Invalid;
        for (const auto& child : declaration.children) {
            if (child->kind == AstKind::TypeExpr)
                resultType = child->value == "i64" ? kI64 : child->value == "i32" ? kI32 : Type::Invalid;
            else if (child->kind == AstKind::BlockStmt)
                body = child.get();
        }
        if ((resultType != kI32 && resultType != kI64) || body == nullptr)
            throw std::invalid_argument("VCFGLOW043: RV64 function ABI currently requires an i32/i64 result and a body");
        AstCfgLowerer functionLowerer(symbol, localFunctions, importedSymbolsFor(source, resolution),
            importedSignaturesFor(source, resolution));
        moduleFunctions.push_back(functionLowerer.lower(*body, &declaration));
    };

    for (const AstNode* declaration : entryDeclarations)
        lowerDeclaration(*declaration, declaration->value, program, entryFunctions);

    if (resolution != nullptr) {
        for (const auto& resolved : resolution->modules) {
            if (!resolved.ast || resolved.ast->root == nullptr) continue;
            const auto& source = *resolved.ast;
            sema::BasicSemanticOptions moduleOptions{false, resolved.path.generic_string()};
            moduleOptions.importedFunctions = sema::collectImportedFunctionInterfaces(source, *resolution);
            sema::BasicSemanticAnalyzer moduleAnalyzer;
            const auto moduleSemantic = moduleAnalyzer.analyze(source, std::move(moduleOptions));
            for (const auto& diagnostic : moduleSemantic.diagnostics) {
                if (diagnostic.severity == sema::Diagnostic::Severity::Error)
                    throw std::invalid_argument(diagnostic.code + ": " + diagnostic.message);
            }
            std::unordered_map<std::string, const AstNode*> localFunctions;
            std::vector<const AstNode*> declarations;
            for (const auto& child : source.root->children) {
                if (child->kind != AstKind::FunctionDecl) continue;
                if (!localFunctions.emplace(child->value, child.get()).second)
                    throw std::invalid_argument("VCFGLOW042: duplicate function declaration in imported module");
                declarations.push_back(child.get());
            }
            for (const AstNode* declaration : declarations)
                lowerDeclaration(*declaration, moduleFunctionSymbol(resolved.name, declaration->value),
                                 source, localFunctions);
        }
    }
    return moduleFunctions;
}

Function lowerAstToCfg(const frontend::AstProgram& program, std::string functionName) {
    auto module = lowerAstModuleToCfg(program, std::move(functionName));
    return std::move(module.front());
}

} // namespace volt::ir::cfg