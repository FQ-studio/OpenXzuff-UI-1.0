#include "plugin_abi_v1.h"
#include <cstdint>
namespace {
constexpr char pluginName[] = "dynamic-probe";
constexpr char diagnosticCode[] = "DYN001";
constexpr char diagnosticMessage[] = "dynamic plugin lifecycle reached";
std::int32_t onEvent(void*, std::uint32_t event, const VoltPluginHostApiV1* host) {
    if (host == nullptr || host->report == nullptr) return 1;
    if (event == VOLT_PLUGIN_EVENT_AFTER_PARSE) {
        host->report(host->host_context, VOLT_PLUGIN_SEVERITY_NOTE,
            {diagnosticCode, static_cast<std::uint32_t>(sizeof(diagnosticCode) - 1)},
            {diagnosticMessage, static_cast<std::uint32_t>(sizeof(diagnosticMessage) - 1)});
    }
    return 0;
}
const VoltPluginDescriptorV1 descriptor{
    static_cast<std::uint32_t>(sizeof(VoltPluginDescriptorV1)),
    VOLT_PLUGIN_ABI_V1_MAJOR, VOLT_PLUGIN_ABI_V1_MINOR,
    {pluginName, static_cast<std::uint32_t>(sizeof(pluginName) - 1)}, nullptr, &onEvent, nullptr
};
}
extern "C" const VoltPluginDescriptorV1* volt_plugin_entry_v1(
    std::uint16_t hostMajor, std::uint16_t hostMinor) {
    // This probe requires ABI 1.0. The minor baseline is zero, so every
    // non-negative uint16_t host minor version is compatible.
    (void)hostMinor;
    if (hostMajor != VOLT_PLUGIN_ABI_V1_MAJOR) return nullptr;
    return &descriptor;
}
