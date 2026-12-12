#include "openxzuff/sys/world_protection.hpp"
#include <utility>

namespace openxzuff::sys::xwp {
bool is_valid_uuid(std::string_view value) noexcept {
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') return false;
            continue;
        }
        const char c = value[i];
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        const bool upper = c >= 'A' && c <= 'F';
        if (!digit && !lower && !upper) return false;
    }
    return true;
}

bool is_valid_manifest(const WorldManifest& manifest) noexcept {
    if (!is_valid_uuid(manifest.world_uuid) ||
        !is_valid_uuid(manifest.creator_uuid) ||
        manifest.signature.empty() || manifest.mode.empty()) return false;
    if (manifest.status == WorldStatus::Copy) {
        return is_valid_uuid(manifest.original_uuid) &&
               manifest.original_uuid != manifest.world_uuid;
    }
    return manifest.status == WorldStatus::Real &&
           (manifest.original_uuid.empty() ||
            manifest.original_uuid == manifest.world_uuid);
}

ImportResult verify_import(const WorldManifest& manifest,
                           std::string_view recipient_device_uuid,
                           const TrustProvider& trust) {
    if (!is_valid_manifest(manifest) || !is_valid_uuid(recipient_device_uuid))
        return ImportResult::InvalidManifest;
    if (!trust.verify_manifest_signature(manifest))
        return ImportResult::InvalidSignature;
    if (!trust.authorize_import(manifest, recipient_device_uuid))
        return ImportResult::Unauthorized;
    return ImportResult::Allowed;
}

bool make_copy_manifest(const WorldManifest& source, std::string new_world_uuid,
                        WorldManifest& destination) {
    if (!is_valid_manifest(source) || !is_valid_uuid(new_world_uuid) ||
        new_world_uuid == source.world_uuid) return false;
    destination = source;
    destination.original_uuid = source.status == WorldStatus::Copy
        ? source.original_uuid : source.world_uuid;
    destination.world_uuid = std::move(new_world_uuid);
    destination.status = WorldStatus::Copy;
    destination.signature.clear();
    return true;
}

bool can_edit_manifest(const WorldManifest& manifest, const TrustProvider& trust) {
    return is_valid_manifest(manifest) &&
           trust.verify_manifest_signature(manifest) &&
           trust.is_authenticated_creator(manifest.creator_uuid);
}

std::string_view status_name(WorldStatus status) noexcept {
    switch (status) {
        case WorldStatus::Real: return "Real";
        case WorldStatus::Copy: return "Copy";
    }
    return "Invalid";
}
} // namespace openxzuff::sys::xwp
