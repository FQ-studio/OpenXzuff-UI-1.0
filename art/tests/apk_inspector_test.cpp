#include "art/package/apk_inspector.h"
#include <array>

int main() {
    using art::package::ApkError;
    using art::package::inspect_apk;
    const std::array<std::uint8_t, 4> invalid{0, 1, 2, 3};
    auto result = inspect_apk(invalid, [](std::span<const std::uint8_t>) { return true; });
    if (result.error != ApkError::TooSmall) return 1;

    const std::array<std::uint8_t, 22> empty_zip{
        0x50,0x4b,0x05,0x06, 0,0, 0,0, 0,0, 0,0, 0,0,0,0, 0,0,0,0, 0,0
    };
    result = inspect_apk(empty_zip, [](std::span<const std::uint8_t>) { return true; });
    if (result.error != ApkError::MissingManifest) return 2;

    result = inspect_apk(empty_zip, {});
    if (result.error != ApkError::MissingManifest) return 3;
    return 0;
}
