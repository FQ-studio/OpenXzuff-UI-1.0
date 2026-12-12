#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace openxzuff::sys::xwp {
enum class WorldStatus { Real, Copy };
enum class ImportResult { Allowed, InvalidManifest, InvalidSignature, Unauthorized };

struct WorldCoordinates { std::int32_t x{}; std::int32_t y{}; std::int32_t z{}; };

struct WorldManifest {
    std::string world_uuid;
    std::string creator_uuid;
    std::string original_uuid;
    WorldStatus status{WorldStatus::Real};
    std::string mode{"Creative"};
    WorldCoordinates coordinates{};
    std::string signature;
};

class TrustProvider {
public:
    virtual ~TrustProvider() = default;
    virtual bool verify_manifest_signature(const WorldManifest& manifest) const = 0;
    virtual bool authorize_import(const WorldManifest& manifest,
                                 std::string_view recipient_device_uuid) const = 0;
    virtual bool is_authenticated_creator(std::string_view creator_uuid) const = 0;
};

[[nodiscard]] bool is_valid_uuid(std::string_view value) noexcept;
[[nodiscard]] bool is_valid_manifest(const WorldManifest& manifest) noexcept;
[[nodiscard]] ImportResult verify_import(const WorldManifest& manifest,
                                         std::string_view recipient_device_uuid,
                                         const TrustProvider& trust);
[[nodiscard]] bool make_copy_manifest(const WorldManifest& source,
                                      std::string new_world_uuid,
                                      WorldManifest& destination);
[[nodiscard]] bool can_edit_manifest(const WorldManifest& manifest,
                                     const TrustProvider& trust);
[[nodiscard]] std::string_view status_name(WorldStatus status) noexcept;
} // namespace openxzuff::sys::xwp
