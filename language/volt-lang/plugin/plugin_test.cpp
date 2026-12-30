#include "plugin.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
class RecordingPlugin final : public volt::plugin::Plugin {
public:
    RecordingPlugin(std::string name, std::vector<std::string>& events)
        : name_(std::move(name)), events_(events) {}
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {name_, volt::plugin::host_api_version};
    }
    void on_event(volt::plugin::Event event, volt::plugin::Context&) override {
        events_.push_back(name_ + ":" + std::string(volt::plugin::event_name(event)));
    }
private:
    std::string name_;
    std::vector<std::string>& events_;
};
class RejectingPlugin final : public volt::plugin::Plugin {
public:
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {"rejector", volt::plugin::host_api_version};
    }
    void on_event(volt::plugin::Event, volt::plugin::Context& context) override {
        context.report(volt::plugin::Severity::Error, "TEST001", "source rejected by test plugin");
    }
};
class ThrowingPlugin final : public volt::plugin::Plugin {
public:
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {"thrower", volt::plugin::host_api_version};
    }
    void on_event(volt::plugin::Event, volt::plugin::Context&) override {
        throw std::runtime_error("controlled test failure");
    }
};
class IncompatiblePlugin final : public volt::plugin::Plugin {
public:
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {"future-api", {2, 0}};
    }
    void on_event(volt::plugin::Event, volt::plugin::Context&) override {}
};
class EmptyNamePlugin final : public volt::plugin::Plugin {
public:
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {"", volt::plugin::host_api_version};
    }
    void on_event(volt::plugin::Event, volt::plugin::Context&) override {}
};
int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\\n';
    return 1;
}
} // namespace

int main() {
    using namespace volt::plugin;
    Registry registry;
    std::vector<std::string> events;
    RecordingPlugin first("first", events);
    RecordingPlugin second("second", events);
    RecordingPlugin duplicate("first", events);
    IncompatiblePlugin incompatible;
    EmptyNamePlugin empty_name;
    if (registry.register_plugin(first) != RegistrationResult::Registered)
        return fail("first plugin registration");
    if (registry.register_plugin(second) != RegistrationResult::Registered)
        return fail("second plugin registration");
    if (registry.register_plugin(duplicate) != RegistrationResult::DuplicateName)
        return fail("duplicate plugin names are rejected");
    if (registry.register_plugin(incompatible) != RegistrationResult::IncompatibleApi)
        return fail("incompatible plugin API is rejected");
    if (registry.register_plugin(empty_name) != RegistrationResult::InvalidName)
        return fail("empty plugin names are rejected");
    if (registry.size() != 2) return fail("registry size");
    Context context;
    context.source_path = "sample.xl";
    context.target = "rv64-unknown-gravity";
    registry.dispatch(Event::BeforeLowering, context);
    const std::vector<std::string> expected{
        "first:before-lowering", "second:before-lowering"};
    if (events != expected) return fail("dispatch preserves registration order");
    RejectingPlugin rejecting;
    Registry rejecting_registry;
    if (rejecting_registry.register_plugin(rejecting) != RegistrationResult::Registered)
        return fail("register rejecting plugin");
    rejecting_registry.dispatch(Event::AfterParse, context);
    if (!context.has_errors() || context.diagnostics.back().code != "TEST001")
        return fail("plugin diagnostics are forwarded to context");
    ThrowingPlugin throwing;
    Registry exception_registry;
    if (exception_registry.register_plugin(throwing) != RegistrationResult::Registered)
        return fail("register throwing plugin");
    Context exception_context;
    exception_registry.dispatch(Event::AfterCodeGeneration, exception_context);
    if (!exception_context.has_errors() ||
        exception_context.diagnostics.back().code != "VPLUG001")
        return fail("plugin exceptions become host diagnostics");
    registry.freeze();
    if (!registry.frozen()) return fail("registry freeze state");
    if (registry.register_plugin(rejecting) != RegistrationResult::RegistryFrozen)
        return fail("frozen registry rejects late registration");
    std::cout << "Volt plugin host tests: PASS\\n";
    return 0;
}
