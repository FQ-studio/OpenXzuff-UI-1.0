#include "ast.hpp"

#include <iostream>
#include <stdexcept>

int main() {
    try {
        volt::frontend::AstProgram program;
        auto& root = program.createRoot({0, 32, 1, 1, 4, 1});
        auto import = std::make_unique<volt::frontend::AstNode>(
            volt::frontend::AstKind::ImportDecl,
            volt::frontend::SourceSpan{0, 16, 1, 1, 1, 17},
            "volt.game");
        root.append(std::move(import));

        auto game = std::make_unique<volt::frontend::AstNode>(
            volt::frontend::AstKind::GameDecl,
            volt::frontend::SourceSpan{17, 32, 2, 1, 4, 1},
            "Demo");
        auto& gameRef = root.append(std::move(game));
        gameRef.append(std::make_unique<volt::frontend::AstNode>(
            volt::frontend::AstKind::SceneDecl,
            volt::frontend::SourceSpan{22, 31, 3, 1, 3, 10},
            "Start"));

        if (root.kind != volt::frontend::AstKind::Program ||
            root.children.size() != 2 ||
            gameRef.children.size() != 1 ||
            gameRef.children[0]->value != "Start" ||
            std::string(volt::frontend::astKindName(gameRef.kind)) != "GameDecl")
            throw std::runtime_error("AST structure or node names are incorrect");

        bool rejected = false;
        try { (void)program.createRoot(); }
        catch (const std::logic_error&) { rejected = true; }
        if (!rejected) throw std::runtime_error("duplicate AST root was accepted");

        bool nullRejected = false;
        try { root.append(nullptr); }
        catch (const std::invalid_argument&) { nullRejected = true; }
        if (!nullRejected) throw std::runtime_error("null AST child was accepted");

        std::cout << "Volt shared AST tests: PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Volt shared AST tests: FAIL: " << error.what() << '\n';
        return 1;
    }
}
