#pragma once
#include "art/package/apk_inspector.h"
#include <cstdint>
#include <span>
#include <string>
namespace art::package {
enum class ManifestError : std::uint8_t {
    Ok, TooSmall, InvalidHeader, InvalidChunk, MissingStringPool,
    InvalidStringPool, InvalidString, InvalidElement, MissingPackage,
    DuplicateAttribute, UnsupportedValue, SignatureNotVerified, ArchiveEntryFailure
};
struct AndroidManifestInfo {
    ManifestError error{ManifestError::Ok};
    std::string package_name;
    std::string version_name;
    std::uint32_t version_code{};
    std::uint32_t min_sdk{};
    std::uint32_t target_sdk{};
    bool has_version_code{false};
    bool has_min_sdk{false};
    bool has_target_sdk{false};
    explicit operator bool() const noexcept { return error == ManifestError::Ok; }
};
AndroidManifestInfo parse_binary_android_manifest(std::span<const std::uint8_t>) noexcept;
AndroidManifestInfo parse_apk_manifest(std::span<const std::uint8_t>, const SignatureVerifier&) noexcept;
const char* manifest_error_name(ManifestError) noexcept;
}
