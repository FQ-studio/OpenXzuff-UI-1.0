#include "plugin_loader.hpp"
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: volt-plugin-dynamic-test <plugin-module> <throwing-plugin-module>\n";
        return 2;
    }
    volt::plugin::Registry registry;
    std::string error;
    for (int i = 1; i < argc; ++i) {
        if (!volt::plugin::load_dynamic_plugin(registry, argv[i], error)) {
            std::cerr << "FAIL: " << error << '\n';
            return 1;
        }
    }
    if (registry.size() != 2) {
        std::cerr << "FAIL: both dynamic plugins must be registered\n";
        return 1;
    }
    registry.freeze();
    volt::plugin::Context context;
    registry.dispatch(volt::plugin::Event::AfterParse, context);
    if (context.diagnostics.size() != 2 ||
        context.diagnostics[0].code != "DYN001" ||
        context.diagnostics[0].severity != volt::plugin::Severity::Note ||
        context.diagnostics[1].code != "VPLUGABI005" ||
        context.diagnostics[1].severity != volt::plugin::Severity::Error) {
        std::cerr << "FAIL: dynamic lifecycle or C ABI exception diagnostic missing\n";
        return 1;
    }
    std::cout << "Volt dynamic plugin loader and exception tests: PASS\n";
    return 0;
}
