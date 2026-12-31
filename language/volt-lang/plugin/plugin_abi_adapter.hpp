#pragma once
#include "plugin.hpp"
#include "plugin_abi_v1.h"
#include <string>
namespace volt::plugin {
// Adapts a C-compatible descriptor into the trusted in-process C++ registry.
// The descriptor and plugin context must outlive this adapter.
class CAbiPlugin final : public Plugin {
public:
    explicit CAbiPlugin(const VoltPluginDescriptorV1* descriptor);
    ~CAbiPlugin() override;
    CAbiPlugin(const CAbiPlugin&) = delete;
    CAbiPlugin& operator=(const CAbiPlugin&) = delete;
    CAbiPlugin(CAbiPlugin&&) = delete;
    CAbiPlugin& operator=(CAbiPlugin&&) = delete;
    [[nodiscard]] Descriptor descriptor() const noexcept override;
    void on_event(Event event, Context& context) override;
private:
    static void report(void* hostContext, std::uint32_t severity,
                       VoltPluginStringV1 code, VoltPluginStringV1 message) noexcept;
    const VoltPluginDescriptorV1* descriptor_ = nullptr;
    std::string name_;
};
} // namespace volt::plugin
