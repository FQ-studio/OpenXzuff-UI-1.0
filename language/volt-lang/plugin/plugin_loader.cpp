#include "plugin_loader.hpp"
#include "plugin_abi_adapter.hpp"
#include <memory>
#include <stdexcept>
#include <string>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace volt::plugin {
namespace {
class DynamicLibrary final {
public:
#if defined(_WIN32)
    using Handle = HMODULE;
#else
    using Handle = void*;
#endif
    explicit DynamicLibrary(Handle handle) : handle_(handle) {}
    ~DynamicLibrary() {
#if defined(_WIN32)
        if (handle_ != nullptr) FreeLibrary(handle_);
#else
        if (handle_ != nullptr) dlclose(handle_);
#endif
    }
    DynamicLibrary(const DynamicLibrary&) = delete;
    DynamicLibrary& operator=(const DynamicLibrary&) = delete;
    static std::shared_ptr<DynamicLibrary> open(const std::string& path, std::string& error) {
#if defined(_WIN32)
        HMODULE handle = LoadLibraryA(path.c_str());
        if (handle == nullptr) {
            error = "LoadLibrary failed with error " + std::to_string(GetLastError());
            return {};
        }
#else
        dlerror();
        void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (handle == nullptr) {
            const char* detail = dlerror();
            error = detail != nullptr ? detail : "dlopen failed";
            return {};
        }
#endif
        return std::make_shared<DynamicLibrary>(handle);
    }
    void* symbol(const char* name, std::string& error) const {
#if defined(_WIN32)
        FARPROC address = GetProcAddress(handle_, name);
        if (address == nullptr) {
            error = "GetProcAddress failed with error " + std::to_string(GetLastError());
            return nullptr;
        }
        return reinterpret_cast<void*>(address);
#else
        dlerror();
        void* address = dlsym(handle_, name);
        const char* detail = dlerror();
        if (detail != nullptr) {
            error = detail;
            return nullptr;
        }
        return address;
#endif
    }
private:
    Handle handle_ = nullptr;
};
class DynamicPlugin final : public Plugin {
public:
    DynamicPlugin(std::shared_ptr<DynamicLibrary> library,
                  const VoltPluginDescriptorV1* descriptor)
        : library_(std::move(library)), adapter_(descriptor) {}
    Descriptor descriptor() const noexcept override { return adapter_.descriptor(); }
    void on_event(Event event, Context& context) override { adapter_.on_event(event, context); }
private:
    std::shared_ptr<DynamicLibrary> library_;
    CAbiPlugin adapter_;
};
} // namespace
bool load_dynamic_plugin(Registry& registry, const std::string& path, std::string& error) {
    error.clear();
    if (path.empty()) { error = "plugin path cannot be empty"; return false; }
    auto library = DynamicLibrary::open(path, error);
    if (!library) return false;
    void* address = library->symbol("volt_plugin_entry_v1", error);
    if (address == nullptr) return false;
    const auto entry = reinterpret_cast<VoltPluginEntryV1>(address);
    const VoltPluginDescriptorV1* descriptor = nullptr;
    try { descriptor = entry(host_api_version.major, host_api_version.minor); }
    catch (...) { error = "plugin entry point threw across the C ABI"; return false; }
    if (descriptor == nullptr) { error = "plugin entry point returned a null descriptor"; return false; }
    try {
        auto plugin = std::make_shared<DynamicPlugin>(std::move(library), descriptor);
        const RegistrationResult result = registry.register_plugin(std::move(plugin));
        if (result == RegistrationResult::Registered) return true;
        switch (result) {
        case RegistrationResult::InvalidName: error = "plugin descriptor has an invalid name"; break;
        case RegistrationResult::IncompatibleApi: error = "plugin requires an incompatible host API"; break;
        case RegistrationResult::DuplicateName: error = "a plugin with this name is already registered"; break;
        case RegistrationResult::RegistryFrozen: error = "plugin registry is already frozen"; break;
        case RegistrationResult::Registered: break;
        }
        return false;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}
} // namespace volt::plugin
