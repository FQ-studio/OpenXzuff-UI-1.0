#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>
namespace volt::plugin {
struct ApiVersion { std::uint16_t major; std::uint16_t minor; };
inline constexpr ApiVersion host_api_version{1, 0};
enum class Event : std::uint8_t { AfterParse, AfterSemanticAnalysis, BeforeLowering, AfterLowering, BeforeCodeGeneration, AfterCodeGeneration };
enum class Severity : std::uint8_t { Note, Warning, Error };
struct Diagnostic { Severity severity; std::string code; std::string message; };
struct Context {
    std::string source_path;
    std::string target;
    std::vector<Diagnostic> diagnostics;
    void report(Severity severity, std::string code, std::string message);
    [[nodiscard]] bool has_errors() const noexcept;
};
struct Descriptor { std::string_view name; ApiVersion required_api; };
class Plugin {
public:
    virtual ~Plugin() = default;
    [[nodiscard]] virtual Descriptor descriptor() const noexcept = 0;
    virtual void on_event(Event event, Context& context) = 0;
};
enum class RegistrationResult : std::uint8_t { Registered, InvalidName, IncompatibleApi, DuplicateName, RegistryFrozen };
class Registry final {
public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;
    RegistrationResult register_plugin(Plugin& plugin);
    RegistrationResult register_plugin(std::shared_ptr<Plugin> plugin);
    void freeze();
    [[nodiscard]] bool frozen() const;
    [[nodiscard]] std::size_t size() const;
    void dispatch(Event event, Context& context) const;
    static Registry& global();
private:
    mutable std::mutex mutex_;
    std::vector<Plugin*> plugins_;
    std::vector<std::shared_ptr<Plugin>> owned_plugins_;
    bool frozen_ = false;
};
[[nodiscard]] std::string_view event_name(Event event) noexcept;
} // namespace volt::plugin
