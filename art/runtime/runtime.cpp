#include "art/runtime.h"

namespace art {
Status Runtime::initialize(const RuntimeOptions& options) noexcept {
    if (initialized_) return Status::AlreadyInitialized;
    if (options.api_level == 0) return Status::InvalidArgument;
    // JNI remains unavailable; DEX execution is enabled only for the verified subset.
    if (options.enable_jni) return Status::Unsupported;
    api_level_ = options.api_level;
    dex_enabled_ = options.enable_dex_execution;
    initialized_ = true;
    return Status::Ok;
}
Status Runtime::shutdown() noexcept {
    if (!initialized_) return Status::NotInitialized;
    initialized_ = false;
    dex_enabled_ = false;
    api_level_ = 0;
    return Status::Ok;
}
dex::MethodExecution Runtime::execute_dex_method(
    const dex::DexFile& file, std::uint32_t class_def_index,
    std::uint32_t method_index, std::span<const std::int32_t> arguments,
    std::size_t step_limit) const noexcept {
    if (!initialized_ || !dex_enabled_) {
        dex::MethodExecution result{};
        result.error = dex::PipelineError::RuntimeNotReady;
        return result;
    }
    return dex::execute_method(file,class_def_index,method_index,arguments,step_limit);
}
} // namespace art
