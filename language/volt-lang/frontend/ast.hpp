#pragma once

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace volt::frontend {

struct SourceSpan {
    std::size_t beginOffset = 0;
    std::size_t endOffset = 0;
    std::size_t beginLine = 1;
    std::size_t beginColumn = 1;
    std::size_t endLine = 1;
    std::size_t endColumn = 1;
};

enum class AstKind {
    Program,
    ModuleDecl,
    ImportDecl,
    MainDecl,
    GameDecl,
    SceneDecl,
    NodeDecl,
    PropertyDecl,
    FunctionDecl,
    ParameterDecl,
    BlockStmt,
    ReturnStmt,
    ConstantDecl,
    VariableDecl,
    AssignmentStmt,
    IfStmt,
    WhileStmt,
    BreakStmt,
    ContinueStmt,
    LetStmt,
    ExprStmt,
    IdentifierExpr,
    TypeExpr,
    LiteralExpr,
    UnaryExpr,
    BinaryExpr,
    CallExpr,
    MemberExpr,
    IndexExpr,
    ArrayExpr,
    ObjectExpr,
    Error
};

struct AstNode {
    AstKind kind;
    SourceSpan span;
    std::string value;
    std::vector<std::unique_ptr<AstNode>> children;

    explicit AstNode(AstKind nodeKind, SourceSpan sourceSpan = {}, std::string nodeValue = {})
        : kind(nodeKind), span(sourceSpan), value(std::move(nodeValue)) {}

    AstNode& append(std::unique_ptr<AstNode> child) {
        if (!child) throw std::invalid_argument("AST child cannot be null");
        children.push_back(std::move(child));
        return *children.back();
    }
};

class AstArena {
public:
    AstNode& make(AstKind kind, SourceSpan span = {}, std::string value = {}) {
        auto node = std::make_unique<AstNode>(kind, span, std::move(value));
        AstNode& reference = *node;
        nodes_.push_back(std::move(node));
        return reference;
    }
    std::size_t size() const noexcept { return nodes_.size(); }
    void clear() noexcept { nodes_.clear(); }
private:
    std::vector<std::unique_ptr<AstNode>> nodes_;
};

struct AstProgram {
    AstArena arena;
    AstNode* root = nullptr;

    AstNode& createRoot(SourceSpan span = {}) {
        if (root) throw std::logic_error("AST program root already exists");
        root = &arena.make(AstKind::Program, span);
        return *root;
    }
};

inline const char* astKindName(AstKind kind) noexcept {
    switch (kind) {
    case AstKind::Program: return "Program";
    case AstKind::ModuleDecl: return "ModuleDecl";
    case AstKind::ImportDecl: return "ImportDecl";
    case AstKind::MainDecl: return "MainDecl";
    case AstKind::GameDecl: return "GameDecl";
    case AstKind::SceneDecl: return "SceneDecl";
    case AstKind::NodeDecl: return "NodeDecl";
    case AstKind::PropertyDecl: return "PropertyDecl";
    case AstKind::FunctionDecl: return "FunctionDecl";
    case AstKind::ParameterDecl: return "ParameterDecl";
    case AstKind::BlockStmt: return "BlockStmt";
    case AstKind::ReturnStmt: return "ReturnStmt";
    case AstKind::ConstantDecl: return "ConstantDecl";
    case AstKind::VariableDecl: return "VariableDecl";
    case AstKind::AssignmentStmt: return "AssignmentStmt";
    case AstKind::IfStmt: return "IfStmt";
    case AstKind::WhileStmt: return "WhileStmt";
    case AstKind::BreakStmt: return "BreakStmt";
    case AstKind::ContinueStmt: return "ContinueStmt";
    case AstKind::LetStmt: return "LetStmt";
    case AstKind::ExprStmt: return "ExprStmt";
    case AstKind::IdentifierExpr: return "IdentifierExpr";
    case AstKind::TypeExpr: return "TypeExpr";
    case AstKind::LiteralExpr: return "LiteralExpr";
    case AstKind::UnaryExpr: return "UnaryExpr";
    case AstKind::BinaryExpr: return "BinaryExpr";
    case AstKind::CallExpr: return "CallExpr";
    case AstKind::MemberExpr: return "MemberExpr";
    case AstKind::IndexExpr: return "IndexExpr";
    case AstKind::ArrayExpr: return "ArrayExpr";
    case AstKind::ObjectExpr: return "ObjectExpr";
    case AstKind::Error: return "Error";
    }
    return "Unknown";
}

} // namespace volt::frontend
