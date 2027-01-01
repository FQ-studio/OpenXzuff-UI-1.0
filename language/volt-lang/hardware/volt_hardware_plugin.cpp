#include "../plugin/plugin_abi_v1.h"

#include <cstdint>

namespace {
constexpr char plugin_name[] = "volt.hardware";
constexpr char loaded_code[] = "VHW001";
constexpr char loaded_message[] =
    "volt.hardware plugin loaded through Volt Plugin C ABI v1";
constexpr char semantic_code[] = "VHW002";
constexpr char semantic_message[] =
    "volt.hardware received the post-semantic-analysis lifecycle event; hardware AST access remains outside ABI v1";

VoltPluginStringV1 view(const char* value) {
    std::uint32_t size = 0;
    while (value[size] != '\0') ++size;
    return {value, size};
}

std::int32_t on_event(void*, std::uint32_t event,
                      const VoltPluginHostApiV1* host) {
    if (host == nullptr || host->report == nullptr) return 1;
    if (event == VOLT_PLUGIN_EVENT_AFTER_PARSE) {
        host->report(host->host_context, VOLT_PLUGIN_SEVERITY_NOTE,
                     view(loaded_code), view(loaded_message));
    } else if (event == VOLT_PLUGIN_EVENT_AFTER_SEMANTIC_ANALYSIS) {
        host->report(host->host_context, VOLT_PLUGIN_SEVERITY_NOTE,
                     view(semantic_code), view(semantic_message));
    }
    return 0;
}

const VoltPluginDescriptorV1 descriptor{
    sizeof(VoltPluginDescriptorV1),
    VOLT_PLUGIN_ABI_V1_MAJOR,
    VOLT_PLUGIN_ABI_V1_MINOR,
    {plugin_name, sizeof(plugin_name) - 1},
    nullptr,
    on_event,
    nullptr
};
} // namespace

extern "C" const VoltPluginDescriptorV1*
volt_plugin_entry_v1(std::uint16_t host_api_major, std::uint16_t host_api_minor) {
    (void)host_api_minor;
    if (host_api_major != VOLT_PLUGIN_ABI_V1_MAJOR) {
        return nullptr;
    }
    return &descriptor;
}
