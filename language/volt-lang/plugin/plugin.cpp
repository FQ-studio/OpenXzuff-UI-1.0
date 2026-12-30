#include "plugin.hpp"
#include <exception>
#include <utility>
namespace volt::plugin {
void Context::report(Severity severity, std::string code, std::string message) {
    diagnostics.push_back(Diagnostic{severity, std::move(code), std::move(message)});
}
bool Context::has_errors() const noexcept {
    for (const auto& diagnostic : diagnostics)
        if (diagnostic.severity == Severity::Error) return true;
    return false;
}
RegistrationResult Registry::register_plugin(Plugin& plugin) {
    const Descriptor info = plugin.descriptor();
    if (info.name.empty()) return RegistrationResult::InvalidName;
    if (info.required_api.major != host_api_version.major ||
        info.required_api.minor > host_api_version.minor)
        return RegistrationResult::IncompatibleApi;
    std::lock_guard lock(mutex_);
    if (frozen_) return RegistrationResult::RegistryFrozen;
    for (const Plugin* registered : plugins_)
        if (registered->descriptor().name == info.name)
            return RegistrationResult::DuplicateName;
    plugins_.push_back(&plugin);
    return RegistrationResult::Registered;
}
RegistrationResult Registry::register_plugin(std::shared_ptr<Plugin> plugin) {
    if (!plugin) return RegistrationResult::InvalidName;
    const Descriptor info = plugin->descriptor();
    if (info.name.empty()) return RegistrationResult::InvalidName;
    if (info.required_api.major != host_api_version.major ||
        info.required_api.minor > host_api_version.minor)
        return RegistrationResult::IncompatibleApi;
    std::lock_guard lock(mutex_);
    if (frozen_) return RegistrationResult::RegistryFrozen;
    for (const Plugin* registered : plugins_)
        if (registered->descriptor().name == info.name)
            return RegistrationResult::DuplicateName;
    plugins_.push_back(plugin.get());
    owned_plugins_.push_back(std::move(plugin));
    return RegistrationResult::Registered;
}
void Registry::freeze() {
    std::lock_guard lock(mutex_);
    frozen_ = true;
}
bool Registry::frozen() const {
    std::lock_guard lock(mutex_);
    return frozen_;
}
std::size_t Registry::size() const {
    std::lock_guard lock(mutex_);
    return plugins_.size();
}
void Registry::dispatch(Event event, Context& context) const {
    std::vector<Plugin*> snapshot;
    {
        std::lock_guard lock(mutex_);
        snapshot = plugins_;
    }
    for (Plugin* plugin : snapshot) {
        try {
            plugin->on_event(event, context);
        } catch (const std::exception& error) {
            const Descriptor info = plugin->descriptor();
            context.report(Severity::Error, "VPLUG001",
                std::string(info.name) + " failed during " +
                std::string(event_name(event)) + ": " + error.what());
        } catch (...) {
            const Descriptor info = plugin->descriptor();
            context.report(Severity::Error, "VPLUG002",
                std::string(info.name) + " failed during " +
                std::string(event_name(event)) + " with a non-standard exception");
        }
    }
}
Registry& Registry::global() {
    static Registry registry;
    return registry;
}
std::string_view event_name(Event event) noexcept {
    switch (event) {
    case Event::AfterParse: return "after-parse";
    case Event::AfterSemanticAnalysis: return "after-semantic-analysis";
    case Event::BeforeLowering: return "before-lowering";
    case Event::AfterLowering: return "after-lowering";
    case Event::BeforeCodeGeneration: return "before-code-generation";
    case Event::AfterCodeGeneration: return "after-code-generation";
    }
    return "unknown";
}
} // namespace volt::plugin
