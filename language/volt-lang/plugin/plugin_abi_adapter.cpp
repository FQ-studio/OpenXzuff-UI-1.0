#include "plugin_abi_adapter.hpp"
#include <limits>
#include <stdexcept>
#include <string>
namespace volt::plugin {
namespace {
struct DispatchContext { Context* context; };
bool validString(VoltPluginStringV1 value) noexcept {
    return value.size == 0 || value.data != nullptr;
}
std::string copyString(VoltPluginStringV1 value) {
    if (!validString(value))
        throw std::invalid_argument("Volt plugin ABI string has a null data pointer");
    return value.size == 0 ? std::string{} : std::string(value.data, value.size);
}
std::uint32_t eventValue(Event event) noexcept {
    switch (event) {
    case Event::AfterParse: return VOLT_PLUGIN_EVENT_AFTER_PARSE;
    case Event::AfterSemanticAnalysis: return VOLT_PLUGIN_EVENT_AFTER_SEMANTIC_ANALYSIS;
    case Event::BeforeLowering: return VOLT_PLUGIN_EVENT_BEFORE_LOWERING;
    case Event::AfterLowering: return VOLT_PLUGIN_EVENT_AFTER_LOWERING;
    case Event::BeforeCodeGeneration: return VOLT_PLUGIN_EVENT_BEFORE_CODE_GENERATION;
    case Event::AfterCodeGeneration: return VOLT_PLUGIN_EVENT_AFTER_CODE_GENERATION;
    }
    return std::numeric_limits<std::uint32_t>::max();
}
} // namespace
CAbiPlugin::CAbiPlugin(const VoltPluginDescriptorV1* descriptor) : descriptor_(descriptor) {
    if (descriptor_ == nullptr)
        throw std::invalid_argument("Volt plugin ABI descriptor is null");
    if (descriptor_->struct_size < sizeof(VoltPluginDescriptorV1))
        throw std::invalid_argument("Volt plugin ABI descriptor is smaller than version 1");
    if (descriptor_->required_api_major != host_api_version.major ||
        descriptor_->required_api_minor > host_api_version.minor)
        throw std::invalid_argument("Volt plugin ABI version is incompatible with this host");
    name_ = copyString(descriptor_->name);
    if (name_.empty())
        throw std::invalid_argument("Volt plugin ABI name cannot be empty");
    if (descriptor_->on_event == nullptr)
        throw std::invalid_argument("Volt plugin ABI requires an event callback");
}
CAbiPlugin::~CAbiPlugin() {
    if (descriptor_ != nullptr && descriptor_->shutdown != nullptr) {
        // A C ABI callback must not throw. Contain violations here because
        // destructors are noexcept and module teardown must not terminate host.
        try {
            descriptor_->shutdown(descriptor_->plugin_context);
        } catch (...) {
            // No Context is available during destruction; teardown is best-effort.
        }
    }
}
Descriptor CAbiPlugin::descriptor() const noexcept {
    return {name_, {descriptor_->required_api_major, descriptor_->required_api_minor}};
}
void CAbiPlugin::report(void* hostContext, std::uint32_t severity,
                        VoltPluginStringV1 code, VoltPluginStringV1 message) noexcept {
    if (hostContext == nullptr) return;
    auto* dispatch = static_cast<DispatchContext*>(hostContext);
    if (dispatch->context == nullptr) return;
    if (!validString(code) || !validString(message)) {
        try {
            dispatch->context->report(Severity::Error, "VPLUGABI001",
                "C ABI plugin reported a string with a null data pointer");
        } catch (...) {}
        return;
    }
    Severity mapped = Severity::Error;
    if (severity == VOLT_PLUGIN_SEVERITY_NOTE) mapped = Severity::Note;
    else if (severity == VOLT_PLUGIN_SEVERITY_WARNING) mapped = Severity::Warning;
    else if (severity != VOLT_PLUGIN_SEVERITY_ERROR) {
        try {
            dispatch->context->report(Severity::Error, "VPLUGABI002",
                "C ABI plugin reported an unknown diagnostic severity");
        } catch (...) {}
        return;
    }
    try {
        dispatch->context->report(mapped, copyString(code), copyString(message));
    } catch (...) {}
}
void CAbiPlugin::on_event(Event event, Context& context) {
    DispatchContext dispatch{&context};
    const VoltPluginHostApiV1 host{
        static_cast<std::uint32_t>(sizeof(VoltPluginHostApiV1)),
        VOLT_PLUGIN_ABI_V1_MAJOR, VOLT_PLUGIN_ABI_V1_MINOR,
        &dispatch, &CAbiPlugin::report
    };
    std::int32_t status = 0;
    try {
        status = descriptor_->on_event(
            descriptor_->plugin_context, eventValue(event), &host);
    } catch (const std::exception& exception) {
        context.report(Severity::Error, "VPLUGABI005",
            name_ + " threw from its C ABI event callback: " + exception.what());
        return;
    } catch (...) {
        context.report(Severity::Error, "VPLUGABI006",
            name_ + " threw a non-standard exception from its C ABI event callback");
        return;
    }
    if (status != 0) {
        context.report(Severity::Error, "VPLUGABI004",
            name_ + " returned failure status " + std::to_string(status) +
            " from its C ABI event callback");
    }
}
} // namespace volt::plugin
