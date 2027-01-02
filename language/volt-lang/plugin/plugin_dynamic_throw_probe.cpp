#include "plugin_abi_v1.h"
#include <cstdint>
#include <stdexcept>

namespace {
constexpr char pluginName[] = "dynamic-throw-probe";
std::int32_t onEvent(void*, std::uint32_t, const VoltPluginHostApiV1*) {
    throw std::runtime_error("intentional dynamic C ABI callback exception");
}
const VoltPluginDescriptorV1 descriptor{
    static_cast<std::uint32_t>(sizeof(VoltPluginDescriptorV1)),
    VOLT_PLUGIN_ABI_V1_MAJOR, VOLT_PLUGIN_ABI_V1_MINOR,
    {pluginName, static_cast<std::uint32_t>(sizeof(pluginName) - 1)},
    nullptr, &onEvent, nullptr
};
}

extern "C" const VoltPluginDescriptorV1* volt_plugin_entry_v1(
    std::uint16_t hostMajor, std::uint16_t hostMinor) {
    (void)hostMinor;
    if (hostMajor != VOLT_PLUGIN_ABI_V1_MAJOR) return nullptr;
    return &descriptor;
}
