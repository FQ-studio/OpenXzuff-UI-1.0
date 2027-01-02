#pragma once

#include "ast.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace volt::frontend {

struct AstDiagnostic {
    std::string code;
    std::string message;
    SourceSpan span{};
};

struct AstValidationOptions {
    std::size_t maximumDepth = 1024;
};

struct AstValidationResult {
    std::vector<AstDiagnostic> diagnostics;

    [[nodiscard]] bool valid() const noexcept { return diagnostics.empty(); }
};

inline AstValidationResult validateAst(const AstProgram& program,
                                       AstValidationOptions options = {}) {
    AstValidationResult result;
    if (program.root == nullptr) {
        result.diagnostics.push_back({"VAST001", "AST program has no root", {}});
        return result;
    }
    if (program.root->kind != AstKind::Program) {
        result.diagnostics.push_back({"VAST002", "AST root must be a Program node", program.root->span});
        return result;
    }

    struct PendingNode {
        const AstNode* node;
        std::size_t depth;
    };
    std::vector<PendingNode> pending{{program.root, 0}};
    while (!pending.empty()) {
        const PendingNode current = pending.back();
        pending.pop_back();
        if (current.depth > options.maximumDepth) {
            result.diagnostics.push_back({
                "VAST003", "AST nesting exceeds configured maximum depth", current.node->span
            });
            continue;
        }

        const SourceSpan& span = current.node->span;
        if (span.beginLine == 0 || span.beginColumn == 0 ||
            span.endLine == 0 || span.endColumn == 0 ||
            span.endLine < span.beginLine ||
            (span.endLine == span.beginLine && span.endColumn < span.beginColumn)) {
            result.diagnostics.push_back({
                "VAST004", "AST node contains an invalid source span", span
            });
        }

        for (auto child = current.node->children.rbegin();
             child != current.node->children.rend(); ++child) {
            if (!*child) {
                result.diagnostics.push_back({
                    "VAST005", "AST node contains a null child", span
                });
                continue;
            }
            if ((*child)->kind == AstKind::Program) {
                result.diagnostics.push_back({
                    "VAST006", "nested Program nodes are not allowed", (*child)->span
                });
            }
            pending.push_back({child->get(), current.depth + 1});
        }
    }
    return result;
}

} // namespace volt::frontend
