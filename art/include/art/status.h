#pragma once

namespace art {

enum class Status {
    Ok = 0,
    InvalidArgument,
    NotInitialized,
    AlreadyInitialized,
    Unsupported,
    NotFound,
    OutOfMemory,
    InternalError
};

constexpr const char* status_name(Status status) noexcept {
    switch (status) {
        case Status::Ok: return "ok";
        case Status::InvalidArgument: return "invalid_argument";
        case Status::NotInitialized: return "not_initialized";
        case Status::AlreadyInitialized: return "already_initialized";
        case Status::Unsupported: return "unsupported";
        case Status::NotFound: return "not_found";
        case Status::OutOfMemory: return "out_of_memory";
        case Status::InternalError: return "internal_error";
    }
    return "unknown";
}

} // namespace art
