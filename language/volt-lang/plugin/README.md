# Volt Lang Plugin Host API

The plugin subsystem provides a C++20, standard-library-only host registry and a versioned C-compatible callback boundary.

## Current integration boundary

- Trusted in-process C++ plugins can register as C++ objects.
- The version 1 C ABI adapts a descriptor and callback table into the host registry without exposing C++ object layout, exceptions, RTTI, or standard-library types across the boundary.
- Registration order is dispatch order. Duplicate names, empty names, incompatible API versions, and registrations after freeze are rejected.
- The descriptor and plugin context must remain valid until the adapter is destroyed. The optional shutdown callback is called once when the adapter is destroyed.
- Event callbacks and diagnostic reporting are synchronous. A plugin must not retain the host API pointer or its host context after the callback returns.
- The C ABI is a boundary contract, not a dynamic-library loader. The compiler does not yet load arbitrary shared-library files or sandbox plugins.

No third-party C++ library is required.

## C ABI descriptor

Include `plugin_abi_v1.h` from C or C++. A plugin provides a `VoltPluginDescriptorV1` containing its required host API version, UTF-8 name bytes, opaque plugin context, event callback, and optional shutdown callback. A platform loader can later resolve a `VoltPluginEntryV1` symbol and pass the returned descriptor to `CAbiPlugin`.

The host API contains fixed-width integers, opaque pointers, pointer/length strings, and function pointers. Strings are copied by the host before storage. Callbacks return zero on success; nonzero results become structured host errors.

## Lifecycle events

- `AfterParse`
- `AfterSemanticAnalysis`
- `BeforeLowering`
- `AfterLowering`
- `BeforeCodeGeneration`
- `AfterCodeGeneration`

C++ plugin exceptions are contained by the registry and converted into host diagnostics (`VPLUG001` or `VPLUG002`). C ABI callback failures are reported as `VPLUGABI004`.

## Security and ABI limitations

The C ABI does not provide a sandbox. A plugin executes with the compiler process's privileges. Do not load plugins from untrusted sources. A future dynamic loader still requires platform-specific loading, provenance/signature policy, unload safety, and explicit security controls.
