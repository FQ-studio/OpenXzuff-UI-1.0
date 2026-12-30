#include "plugin_loader.hpp"
#include <iostream>
#include <string>
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: volt-plugin-dynamic-test <plugin-module>\n"; return 2; }
    volt::plugin::Registry registry;
    std::string error;
    if (!volt::plugin::load_dynamic_plugin(registry, argv[1], error)) {
        std::cerr << "FAIL: " << error << '\n'; return 1;
    }
    if (registry.size() != 1) { std::cerr << "FAIL: dynamic plugin was not registered\n"; return 1; }
    registry.freeze();
    volt::plugin::Context context;
    registry.dispatch(volt::plugin::Event::AfterParse, context);
    if (context.diagnostics.size() != 1 ||
        context.diagnostics.front().code != "DYN001" ||
        context.diagnostics.front().severity != volt::plugin::Severity::Note) {
        std::cerr << "FAIL: dynamic plugin lifecycle diagnostic missing\n"; return 1;
    }
    std::cout << "Volt dynamic plugin loader tests: PASS\n";
    return 0;
}
