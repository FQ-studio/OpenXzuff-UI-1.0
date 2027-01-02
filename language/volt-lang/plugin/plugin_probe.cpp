#include "plugin.hpp"

namespace {
class CompilerProbe final : public volt::plugin::Plugin {
public:
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {"compiler-integration-probe", volt::plugin::host_api_version};
    }

    void on_event(volt::plugin::Event event, volt::plugin::Context& context) override {
        if (event == volt::plugin::Event::AfterParse) {
            context.report(volt::plugin::Severity::Note,
                           "VPLUGTEST", "PLUGIN-HOOK-OK");
        }
    }
};

CompilerProbe probe;
[[maybe_unused]] const auto registration = volt::plugin::Registry::global().register_plugin(probe);
static_assert(sizeof(registration) == sizeof(volt::plugin::RegistrationResult));
} // namespace
