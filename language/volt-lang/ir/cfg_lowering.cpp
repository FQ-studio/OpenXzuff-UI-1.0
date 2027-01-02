#include "cfg_lowering.hpp"

#include "../frontend/ast_validation.hpp"
#include "../sema/basic_semantic.hpp"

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
        parsed.ptr != node.value.data() + node.value.size() ||
        value < std::numeric_limits<std::int32_t>::min() ||
        value > std::numeric_limits<std::int32_t>::max())
        throw std::invalid_argument("VCFGLOW001: invalid i32 literal");
    return value;
}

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
                  std::unordered_map<std::string, const AstNode*> functions)
        : builder_(std::move(name)), functions_(std::move(functions)) {
        current_ = builder_.createBlock();
    }

    AstCfgLowerer(std::string name, std::vector<Type> parameterTypes, Type returnType,
                  bool entryPoint,
                  std::unordered_map<std::string, std::pair<std::vector<Type>, Type>> signatures)
        : builder_(std::move(name), parameterTypes, returnType, entryPoint),
          parameterTypes_(std::move(parameterTypes)), signatures_(std::move(signatures)),
          emitCalls_(true) {
        current_ = builder_.createBlock();
    }

    Function lower(const AstNode& body, const std::vector<const AstNode*>& parameters = {}) {
        Environment values;
        if (emitCalls_) {
            if (parameters.size() != parameterTypes_.size())
                throw std::invalid_argument("VCFGLOW041: function parameter metadata is inconsistent");
            for (std::size_t i = 0; i < parameters.size(); ++i) {
                const ValueId value = builder_.argument(parameterTypes_[i], static_cast<std::uint32_t>(i));
                values.emplace(parameters[i]->value, Binding{value, parameterTypes_[i], true});
            }
        }
        lowerBlock(body, values, true);
        if (!terminated_)
            throw std::invalid_argument("VCFGLOW002: every reachable @main path must return");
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
        builder_.returnValue(kI32, value);
        terminated_ = true;
    }

    ValueId expression(const AstNode& node, const Environment& values) {
        if (node.kind == AstKind::LiteralExpr) {
            if (node.value == "true" || node.value == "false")
                return builder_.constant(Type::I1, node.value == "true" ? 1 : 0);
            return builder_.constant(kI32, integerLiteral(node));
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
            const ValueId operand = expression(*node.children.front(), values);
            if (node.value == "+") return operand;
            if (node.value == "-") return builder_.negate(kI32, operand);
            if (node.value == "not") {
                if (builder_.valueType(operand) != Type::I1)
                    throw std::invalid_argument("VCFGLOW030: 'not' requires a bool operand");
                const ValueId falseValue = builder_.constant(Type::I1, 0);
                return builder_.compare(Op::CompareEqual, operand, falseValue);
            }
            throw std::invalid_argument("VCFGLOW005: unsupported unary operator '" + node.value + "'");
        }
        if (node.kind == AstKind::CallExpr) {
            if (emitCalls_) {
                if (node.children.empty() || node.children.front()->kind != AstKind::IdentifierExpr)
                    throw std::invalid_argument("VCFGLOW042: function call target must be a direct identifier");
                const std::string& name = node.children.front()->value;
                const auto signature = signatures_.find(name);
                if (signature == signatures_.end())
                    throw std::invalid_argument("VCFGLOW043: unknown function '" + name + "' during module lowering");
                if (node.children.size() - 1 != signature->second.first.size())
                    throw std::invalid_argument("VCFGLOW044: function '" + name + "' argument count mismatch");
                std::vector<ValueId> arguments;
                arguments.reserve(node.children.size() - 1);
                for (std::size_t i = 1; i < node.children.size(); ++i) {
                    const ValueId argument = expression(*node.children[i], values);
                    if (builder_.valueType(argument) != signature->second.first[i - 1])
                        throw std::invalid_argument("VCFGLOW045: function argument type mismatch during module lowering");
                    arguments.push_back(argument);
                }
                return builder_.call(signature->second.second, name, std::move(arguments));
            }
            if (node.children.empty() || node.children.front()->kind != AstKind::IdentifierExpr)
                throw std::invalid_argument("VCFGLOW032: only direct calls to local Volt functions can be lowered");
            const std::string& name = node.children.front()->value;
            const auto found = functions_.find(name);
            if (found == functions_.end())
                throw std::invalid_argument("VCFGLOW033: unknown function '" + name + "' during CFG lowering");
            if (callStack_.contains(name))
                throw std::invalid_argument("VCFGLOW034: recursive calls require the RV64 function ABI and are not yet supported by inline CFG lowering");
            if (callStack_.size() >= 64)
                throw std::invalid_argument("VCFGLOW035: nested function expansion exceeds 64 calls");

            const AstNode& declaration = *found->second;
            std::vector<const AstNode*> parameters;
            const AstNode* body = nullptr;
            bool returnsI32 = false;
            bool sawResultType = false;
            for (const auto& child : declaration.children) {
                if (child->kind == AstKind::ParameterDecl) parameters.push_back(child.get());
                else if (child->kind == AstKind::TypeExpr && !sawResultType) {
                    sawResultType = true;
                    returnsI32 = child->value == "i32";
                } else if (child->kind == AstKind::BlockStmt) body = child.get();
            }
            if (!returnsI32 || body == nullptr || body->children.size() != 1 ||
                body->children.front()->kind != AstKind::ReturnStmt ||
                body->children.front()->children.size() != 1)
                throw std::invalid_argument("VCFGLOW036: CFG inline subset requires an i32 function with exactly one return expression");
            if (node.children.size() - 1 != parameters.size())
                throw std::invalid_argument("VCFGLOW037: function '" + name + "' argument count mismatch during CFG lowering");

            Environment local;
            for (std::size_t i = 0; i < parameters.size(); ++i) {
                const AstNode& parameter = *parameters[i];
                if (parameter.children.size() != 1 ||
                    parameter.children.front()->kind != AstKind::TypeExpr ||
                    parameter.children.front()->value != "i32")
                    throw std::invalid_argument("VCFGLOW038: CFG inline subset supports i32 parameters only");
                const ValueId argument = expression(*node.children[i + 1], values);
                if (builder_.valueType(argument) != kI32)
                    throw std::invalid_argument("VCFGLOW039: CFG inline function arguments must be i32");
                local.emplace(parameter.value, Binding{argument, kI32, false});
            }
            callStack_.insert(name);
            const ValueId result = expression(*body->children.front()->children.front(), local);
            callStack_.erase(name);
            if (builder_.valueType(result) != kI32)
                throw std::invalid_argument("VCFGLOW040: CFG inline function must produce i32");
            return result;
        }
        if (node.kind == AstKind::BinaryExpr) {
            if (node.children.size() != 2)
                throw std::invalid_argument("VCFGLOW006: malformed binary expression");
            if (node.value == "and" || node.value == "or")
                return logicalValue(node, values);
            const ValueId lhs = expression(*node.children[0], values);
            const ValueId rhs = expression(*node.children[1], values);
            if (node.value == "+") return builder_.binary(Op::Add, kI32, lhs, rhs);
            if (node.value == "-") return builder_.binary(Op::Subtract, kI32, lhs, rhs);
            if (node.value == "*") return builder_.binary(Op::Multiply, kI32, lhs, rhs);
            if (node.value == "/") return builder_.binary(Op::Divide, kI32, lhs, rhs);
            if (node.value == "%") return builder_.binary(Op::Remainder, kI32, lhs, rhs);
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
    std::unordered_map<std::string, std::pair<std::vector<Type>, Type>> signatures_;
    std::vector<Type> parameterTypes_;
    bool emitCalls_ = false;
    std::unordered_set<std::string> callStack_;
    BlockId current_ = 0;
    bool terminated_ = false;
    std::vector<LoopState*> loops_;
    std::vector<std::unordered_set<std::string>> scopeDeclarations_;
};
} // namespace

Function lowerAstToCfg(const frontend::AstProgram& program, std::string functionName) {
    const auto ast = frontend::validateAst(program);
    if (!ast.valid())
        throw std::invalid_argument(ast.diagnostics.front().code + ": " + ast.diagnostics.front().message);
    if (functionName.empty())
        throw std::invalid_argument("VCFGLOW024: function name cannot be empty");

    sema::BasicSemanticAnalyzer analyzer;
    const auto semantic = analyzer.analyze(program);
    if (!semantic.valid()) {
        const auto found = std::find_if(semantic.diagnostics.begin(), semantic.diagnostics.end(),
            [](const sema::Diagnostic& item) {
                return item.severity == sema::Diagnostic::Severity::Error;
            });
        if (found != semantic.diagnostics.end())
            throw std::invalid_argument(found->code + ": " + found->message);
        throw std::invalid_argument("VCFGLOW025: semantic analysis rejected the source");
    }

    const AstNode& root = *program.root;
    const AstNode* main = nullptr;
    std::unordered_map<std::string, const AstNode*> functions;
    for (const auto& child : root.children) {
        if (child->kind == AstKind::MainDecl) {
            if (main != nullptr)
                throw std::invalid_argument("VCFGLOW026: exactly one @main declaration is required");
            main = child.get();
        } else if (child->kind == AstKind::FunctionDecl) {
            functions.emplace(child->value, child.get());
        } else {
            throw std::invalid_argument("VCFGLOW026: CFG inline subset accepts only function declarations and @main");
        }
    }
    if (main == nullptr || main->children.size() != 1)
        throw std::invalid_argument("VCFGLOW026: expected one @main block and optional function declarations");
    AstCfgLowerer lowerer(std::move(functionName), std::move(functions));
    return lowerer.lower(*main->children.front());
}

Module lowerAstToCfgModule(const frontend::AstProgram& program, std::string entryFunction) {
    const auto ast = frontend::validateAst(program);
    if (!ast.valid())
        throw std::invalid_argument(ast.diagnostics.front().code + ": " + ast.diagnostics.front().message);
    if (entryFunction.empty())
        throw std::invalid_argument("VCFGLOW046: module entry function cannot be empty");

    sema::BasicSemanticAnalyzer analyzer;
    const auto semantic = analyzer.analyze(program);
    if (!semantic.valid()) {
        const auto found = std::find_if(semantic.diagnostics.begin(), semantic.diagnostics.end(),
            [](const sema::Diagnostic& item) {
                return item.severity == sema::Diagnostic::Severity::Error;
            });
        if (found != semantic.diagnostics.end())
            throw std::invalid_argument(found->code + ": " + found->message);
        throw std::invalid_argument("VCFGLOW025: semantic analysis rejected the source");
    }

    const AstNode* main = nullptr;
    std::vector<const AstNode*> declarations;
    std::unordered_map<std::string, std::pair<std::vector<Type>, Type>> signatures;
    for (const auto& child : program.root->children) {
        if (child->kind == AstKind::MainDecl) {
            if (main != nullptr)
                throw std::invalid_argument("VCFGLOW026: exactly one @main declaration is required");
            main = child.get();
        } else if (child->kind == AstKind::FunctionDecl) {
            std::vector<Type> parameters;
            Type result = Type::Invalid;
            for (const auto& part : child->children) {
                if (part->kind == AstKind::ParameterDecl) {
                    if (part->children.size() != 1 || part->children.front()->value != "i32")
                        throw std::invalid_argument("VCFGLOW047: RV64 function ABI currently supports i32 parameters only");
                    parameters.push_back(Type::I32);
                } else if (part->kind == AstKind::TypeExpr) {
                    result = part->value == "i32" ? Type::I32 : Type::Invalid;
                }
            }
            if (result != Type::I32)
                throw std::invalid_argument("VCFGLOW048: RV64 function ABI currently supports i32 results only");
            if (parameters.size() > 8)
                throw std::invalid_argument("VCFGLOW049: RV64 function ABI currently supports at most eight parameters");
            if (!signatures.emplace(child->value, std::make_pair(parameters, result)).second)
                throw std::invalid_argument("VCFGLOW050: duplicate function declaration '" + child->value + "'");
            declarations.push_back(child.get());
        } else {
            throw std::invalid_argument("VCFGLOW051: RV64 function module currently accepts only function declarations and @main");
        }
    }
    if (main == nullptr || main->children.size() != 1)
        throw std::invalid_argument("VCFGLOW026: expected one @main block and function declarations");
    if (entryFunction != "main")
        throw std::invalid_argument("VCFGLOW052: the source @main entry symbol must be named 'main'");

    Module module;
    module.entry = entryFunction;
    {
        AstCfgLowerer lowerer(entryFunction, {}, Type::I32, true, signatures);
        module.functions.push_back(lowerer.lower(*main->children.front()));
    }
    for (const AstNode* declaration : declarations) {
        std::vector<Type> parameters;
        std::vector<const AstNode*> parameterNodes;
        const AstNode* body = nullptr;
        for (const auto& part : declaration->children) {
            if (part->kind == AstKind::ParameterDecl) {
                parameters.push_back(Type::I32);
                parameterNodes.push_back(part.get());
            } else if (part->kind == AstKind::BlockStmt) {
                body = part.get();
            }
        }
        if (body == nullptr)
            throw std::invalid_argument("VCFGLOW053: function '" + declaration->value + "' has no body");
        AstCfgLowerer lowerer(declaration->value, parameters, Type::I32, false, signatures);
        module.functions.push_back(lowerer.lower(*body, parameterNodes));
    }
    const auto verified = verify(module);
    if (!verified.valid())
        throw std::invalid_argument(verified.diagnostics.front().code + ": " + verified.diagnostics.front().message);
    return module;
}

} // namespace volt::ir::cfg
