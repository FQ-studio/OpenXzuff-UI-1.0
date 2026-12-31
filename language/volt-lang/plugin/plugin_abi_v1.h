#ifndef VOLT_PLUGIN_ABI_V1_H
#define VOLT_PLUGIN_ABI_V1_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define VOLT_PLUGIN_ABI_V1_MAJOR 1u
#define VOLT_PLUGIN_ABI_V1_MINOR 0u
typedef struct VoltPluginStringV1 { const char* data; uint32_t size; } VoltPluginStringV1;
typedef struct VoltPluginHostApiV1 VoltPluginHostApiV1;
typedef void (*VoltPluginReportV1)(void* host_context, uint32_t severity,
    VoltPluginStringV1 code, VoltPluginStringV1 message);
struct VoltPluginHostApiV1 {
    uint32_t struct_size;
    uint16_t abi_major;
    uint16_t abi_minor;
    void* host_context;
    VoltPluginReportV1 report;
};
typedef int32_t (*VoltPluginOnEventV1)(void* plugin_context, uint32_t event,
    const VoltPluginHostApiV1* host);
typedef void (*VoltPluginShutdownV1)(void* plugin_context);
typedef struct VoltPluginDescriptorV1 {
    uint32_t struct_size;
    uint16_t required_api_major;
    uint16_t required_api_minor;
    VoltPluginStringV1 name;
    void* plugin_context;
    VoltPluginOnEventV1 on_event;
    VoltPluginShutdownV1 shutdown;
} VoltPluginDescriptorV1;
typedef const VoltPluginDescriptorV1* (*VoltPluginEntryV1)(uint16_t host_api_major,
    uint16_t host_api_minor);
enum VoltPluginEventV1 {
    VOLT_PLUGIN_EVENT_AFTER_PARSE = 0,
    VOLT_PLUGIN_EVENT_AFTER_SEMANTIC_ANALYSIS = 1,
    VOLT_PLUGIN_EVENT_BEFORE_LOWERING = 2,
    VOLT_PLUGIN_EVENT_AFTER_LOWERING = 3,
    VOLT_PLUGIN_EVENT_BEFORE_CODE_GENERATION = 4,
    VOLT_PLUGIN_EVENT_AFTER_CODE_GENERATION = 5
};
enum VoltPluginSeverityV1 {
    VOLT_PLUGIN_SEVERITY_NOTE = 0,
    VOLT_PLUGIN_SEVERITY_WARNING = 1,
    VOLT_PLUGIN_SEVERITY_ERROR = 2
};
#ifdef __cplusplus
}
#endif
#endif
