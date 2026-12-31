# Volt Lang Plugin Host API

The plugin subsystem provides a C++20, standard-library-only host registry and a versioned C-compatible callback boundary.

## Current integration boundary

- Trusted in-process C++ plugins can register as C++ objects.
- The version 1 C ABI adapts a descriptor and callback table into the host registry without exposing C++ object layout, exceptions, RTTI, or standard-library types across the boundary.
- Registration order is dispatch order. Duplicate names, empty names, incompatible API versions, and registrations after freeze are rejected.
- The descriptor and plugin context must remain valid until the adapter is destroyed. The optional shutdown callback is called once when the adapter is destroyed.
- Event callbacks and diagnostic reporting are synchronous. A plugin must not retain the host API pointer or its host context after the callback returns.
- The compiler can load trusted native modules that export `volt_plugin_entry_v1`; module ownership is retained by the registry until process teardown. This is not a sandbox.

No third-party C++ library is required.

## C ABI descriptor

Include `plugin_abi_v1.h` from C or C++. A plugin provides a `VoltPluginDescriptorV1` containing its required host API version, UTF-8 name bytes, opaque plugin context, event callback, and optional shutdown callback. The native loader resolves the `volt_plugin_entry_v1` symbol and adapts the returned descriptor to `CAbiPlugin`.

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

The C ABI and native loader do not provide a sandbox. A plugin executes with the compiler process's privileges. Do not load plugins from untrusted sources. Module lifetime is retained by registry ownership; signature/provenance verification and sandboxing remain unimplemented.


## Loading a native plugin

Build a shared module that exports `volt_plugin_entry_v1` with C linkage and returns a static `VoltPluginDescriptorV1`. The compiler accepts repeatable `--plugin <module-path>` options; Coder Checker accepts the same option. Plugins load before the registry is frozen and receive the normal lifecycle events.

The registry owns dynamically loaded adapters and keeps their native modules mapped until registry destruction. The adapter invokes the plugin shutdown callback before the module is unloaded. Callbacks are synchronous; they must not retain the host API pointer or host context after returning. C ABI callbacks must not throw exceptions; the host defensively contains callback exceptions and reports an error, while shutdown exceptions are swallowed during noexcept teardown.

Example:

```sh
volt-compiler --plugin ./audit-plugin.so --check program.xl
volt-check --plugin ./audit-plugin.so program.xl
```
