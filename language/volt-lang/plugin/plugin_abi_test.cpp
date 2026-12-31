#include "plugin_abi_adapter.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
struct ProbeState { std::uint32_t calls = 0; std::uint32_t last_event = 99; std::uint32_t shutdowns = 0; };
void report(const VoltPluginHostApiV1* host, std::uint32_t severity,
            const char* code, const char* message) {
    host->report(host->host_context, severity,
        {code, static_cast<std::uint32_t>(std::char_traits<char>::length(code))},
        {message, static_cast<std::uint32_t>(std::char_traits<char>::length(message))});
}
std::int32_t probeEvent(void* opaque, std::uint32_t event, const VoltPluginHostApiV1* host) {
    auto* state = static_cast<ProbeState*>(opaque);
    if (host == nullptr || host->struct_size < sizeof(VoltPluginHostApiV1) ||
        host->abi_major != VOLT_PLUGIN_ABI_V1_MAJOR || host->report == nullptr) return 41;
    ++state->calls;
    state->last_event = event;
    report(host, VOLT_PLUGIN_SEVERITY_WARNING, "ABI100", "C ABI callback reached");
    return 0;
}
std::int32_t failingEvent(void*, std::uint32_t, const VoltPluginHostApiV1*) { return 7; }
std::int32_t throwingEvent(void*, std::uint32_t, const VoltPluginHostApiV1*) {
    throw std::runtime_error("intentional ABI callback exception");
}
void shutdownProbe(void* opaque) { ++static_cast<ProbeState*>(opaque)->shutdowns; }
void throwingShutdown(void*) { throw std::runtime_error("intentional shutdown exception"); }
int fail(const char* message) { std::cerr << "FAIL: " << message << '\n'; return 1; }
VoltPluginDescriptorV1 makeDescriptor(ProbeState& state) {
    return {static_cast<std::uint32_t>(sizeof(VoltPluginDescriptorV1)),
        VOLT_PLUGIN_ABI_V1_MAJOR, VOLT_PLUGIN_ABI_V1_MINOR,
        {"abi-probe", 9}, &state, &probeEvent, &shutdownProbe};
}
}
int main() {
    using namespace volt::plugin;
    ProbeState state;
    auto descriptor = makeDescriptor(state);
    {
        CAbiPlugin adapter(&descriptor);
        const auto info = adapter.descriptor();
        if (info.name != "abi-probe" || info.required_api.major != 1)
            return fail("C ABI descriptor is adapted");
        Registry registry;
        if (registry.register_plugin(adapter) != RegistrationResult::Registered)
            return fail("C ABI adapter registers with host");
        Context context;
        registry.dispatch(Event::BeforeLowering, context);
        if (state.calls != 1 || state.last_event != VOLT_PLUGIN_EVENT_BEFORE_LOWERING)
            return fail("C ABI event dispatch is mapped");
        if (context.diagnostics.size() != 1 ||
            context.diagnostics.front().code != "ABI100" ||
            context.diagnostics.front().severity != Severity::Warning)
            return fail("C ABI diagnostics are forwarded");
    }
    if (state.shutdowns != 1) return fail("shutdown callback runs exactly once");
    ProbeState failingState;
    auto failingDescriptor = makeDescriptor(failingState);
    failingDescriptor.name = {"failing-probe", 13};
    failingDescriptor.on_event = &failingEvent;
    CAbiPlugin failing(&failingDescriptor);
    Context failureContext;
    failing.on_event(Event::AfterParse, failureContext);
    if (!failureContext.has_errors() || failureContext.diagnostics.back().code != "VPLUGABI004")
        return fail("nonzero callback status becomes a host error");
    auto throwing = makeDescriptor(failingState);
    throwing.name = {"throwing-probe", 14};
    throwing.on_event = &throwingEvent;
    CAbiPlugin throwingAdapter(&throwing);
    Context throwingContext;
    throwingAdapter.on_event(Event::AfterParse, throwingContext);
    if (!throwingContext.has_errors() || throwingContext.diagnostics.back().code != "VPLUGABI005")
        return fail("C ABI callback exceptions are contained and diagnosed");
    auto throwingShutdownDescriptor = makeDescriptor(failingState);
    throwingShutdownDescriptor.shutdown = &throwingShutdown;
    { CAbiPlugin shutdownAdapter(&throwingShutdownDescriptor); }
    bool rejected = false;
    auto incompatible = makeDescriptor(state);
    incompatible.required_api_major = 2;
    try { CAbiPlugin invalid(&incompatible); } catch (const std::invalid_argument&) { rejected = true; }
    if (!rejected) return fail("incompatible C ABI version is rejected");
    rejected = false;
    auto empty = makeDescriptor(state);
    empty.name = {nullptr, 0};
    try { CAbiPlugin invalid(&empty); } catch (const std::invalid_argument&) { rejected = true; }
    if (!rejected) return fail("empty C ABI name is rejected");
    std::cout << "Volt C ABI plugin adapter tests: PASS\n";
    return 0;
}
