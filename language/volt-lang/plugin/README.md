# Volt Lang Plugin Host API

The plugin subsystem is a C++20, standard-library-only host API. It provides a versioned plugin contract, deterministic registration order, lifecycle events, structured diagnostics, exception containment, and a registry freeze point.

## Current integration boundary

This milestone provides an in-process plugin SDK and registry. Plugins are registered by the host as C++ objects with process-lifetime ownership. It does not load arbitrary shared libraries, download plugins, execute untrusted code, or promise a stable cross-compiler binary ABI. Those capabilities require a separately specified platform loader and security model; they are not silently implied by this API.

No third-party C++ library is required.

## Plugin implementation

```cpp
#include "plugin.hpp"

class AuditPlugin final : public volt::plugin::Plugin {
public:
    volt::plugin::Descriptor descriptor() const noexcept override {
        return {"audit", volt::plugin::host_api_version};
    }

    void on_event(volt::plugin::Event event,
                  volt::plugin::Context& context) override {
        if (event == volt::plugin::Event::BeforeCodeGeneration) {
            context.report(volt::plugin::Severity::Note,
                           "AUDIT001", "code generation entered");
        }
    }
};
```

The host registers the object before compilation begins:

```cpp
AuditPlugin audit;
auto& plugins = volt::plugin::Registry::global();
const auto result = plugins.register_plugin(audit);
if (result != volt::plugin::RegistrationResult::Registered) {
    // Reject startup when the plugin contract is not satisfied.
}
plugins.freeze();
```

The plugin object must outlive every dispatch that can call it. Registration order is dispatch order. Duplicate names, empty names, incompatible API versions, and registrations after freeze are rejected.

## API compatibility

The host currently exposes API version 1.0. A plugin must request the same major version and a minor version no newer than the host. A major mismatch or a newer required minor version is rejected before registration.

## Lifecycle events

- `AfterParse`
- `AfterSemanticAnalysis`
- `BeforeLowering`
- `AfterLowering`
- `BeforeCodeGeneration`
- `AfterCodeGeneration`

The compiler and checker dispatch these events at their supported pipeline boundaries. The host context carries the source path, target triple, and structured diagnostics. Plugin exceptions are contained by the registry and converted into host error diagnostics (`VPLUG001` or `VPLUG002`).

## Build and tests

The root CMake project builds `volt-plugin` and `volt-plugin-test`. The test suite verifies registration, duplicate rejection, API compatibility, stable dispatch order, diagnostics, exception containment, and registry freezing.

## Security and ABI limitations

This API is for trusted, statically linked, in-process extensions. It is not a sandbox. A plugin executes with the compiler process's privileges and can access process memory and operating-system resources available to that process. Do not load plugins from untrusted sources.

C++ object layout, exceptions, RTTI, and standard-library types are not a portable dynamic-library ABI. If dynamic plugins are added later, define a versioned C-compatible boundary using opaque handles and fixed-width fields, then add signature/provenance validation and OS-specific loading behind an explicit platform abstraction.
