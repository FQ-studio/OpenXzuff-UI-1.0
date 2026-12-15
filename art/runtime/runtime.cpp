#include "art/runtime.h"

namespace art {

Status Runtime::initialize(const RuntimeOptions& options) noexcept {
    if (initialized_) {
        return Status::AlreadyInitialized;
    }
    if (options.api_level == 0) {
        return Status::InvalidArgument;
    }

    // DEX and JNI remain disabled until their implementations are integrated.
    if (options.enable_dex_execution || options.enable_jni) {
        return Status::Unsupported;
    }

    api_level_ = options.api_level;
    initialized_ = true;
    return Status::Ok;
}

Status Runtime::shutdown() noexcept {
    if (!initialized_) {
        return Status::NotInitialized;
    }

    initialized_ = false;
    api_level_ = 0;
    return Status::Ok;
}

} // namespace art
