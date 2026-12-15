#include "art/package/apk_inspector.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void put16(Bytes& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}
void put32(Bytes& out, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}
void put64(Bytes& out, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}
void put_text(Bytes& out, const std::string& value) {
    out.insert(out.end(), value.begin(), value.end());
}

struct Entry {
    std::string name;
    Bytes data;
    std::uint16_t flags{};
    std::uint16_t method{};
    std::uint32_t local_offset{};
};

Bytes make_apk(std::vector<Entry> entries, bool signing_block = true,\n               std::uint32_t signing_scheme_id = 0x7109871a) {
    Bytes out;
    for (auto& entry : entries) {
        entry.local_offset = static_cast<std::uint32_t>(out.size());
        put32(out, 0x04034b50);
        put16(out, 20); put16(out, entry.flags); put16(out, entry.method);
        put16(out, 0); put16(out, 0); put32(out, 0);
        put32(out, static_cast<std::uint32_t>(entry.data.size()));
        put32(out, static_cast<std::uint32_t>(entry.data.size()));
        put16(out, static_cast<std::uint16_t>(entry.name.size()));
        put16(out, 0);
        put_text(out, entry.name);
        out.insert(out.end(), entry.data.begin(), entry.data.end());
    }

    if (signing_block) {
        // Structural v2 pair fixture. Cryptographic validity is tested only
        // by a real verifier; this payload deliberately is not a real signature.
        put64(out, 37);
        put64(out, 5);
        put32(out, signing_scheme_id);
        out.push_back(0x00);
        put64(out, 37);
        put_text(out, "APK Sig Block 42");
    }

    const auto cd_offset = static_cast<std::uint32_t>(out.size());
    for (const auto& entry : entries) {
        put32(out, 0x02014b50);
        put16(out, 20); put16(out, 20);
        put16(out, entry.flags); put16(out, entry.method);
        put16(out, 0); put16(out, 0); put32(out, 0);
        put32(out, static_cast<std::uint32_t>(entry.data.size()));
        put32(out, static_cast<std::uint32_t>(entry.data.size()));
        put16(out, static_cast<std::uint16_t>(entry.name.size()));
        put16(out, 0); put16(out, 0);
        put16(out, 0); put16(out, 0); put32(out, 0);
        put32(out, entry.local_offset);
        put_text(out, entry.name);
    }
    const auto cd_size = static_cast<std::uint32_t>(out.size()) - cd_offset;
    put32(out, 0x06054b50);
    put16(out, 0); put16(out, 0);
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put32(out, cd_size); put32(out, cd_offset);
    put16(out, 0);
    return out;
}

bool expect(art::package::ApkError actual, art::package::ApkError expected) {
    return actual == expected;
}
} // namespace

int main() {
    using art::package::ApkError;
    using art::package::inspect_apk;

    const Bytes too_small{0, 1, 2, 3};
    if (!expect(inspect_apk(too_small, {}).error, ApkError::TooSmall)) return 1;

    const Bytes no_entries{
        0x50,0x4b,0x05,0x06, 0,0, 0,0, 0,0, 0,0, 0,0,0,0, 0,0,0,0, 0,0
    };
    if (!expect(inspect_apk(no_entries, {}).error, ApkError::MissingManifest)) return 2;

    const auto valid_structure = make_apk({
        {"AndroidManifest.xml", {0x01}, 0, 0, 0},
        {"classes.dex", {0x64, 0x65, 0x78}, 0, 0, 0}
    });
    auto result = inspect_apk(valid_structure, {});
    if (!expect(result.error, ApkError::SignatureVerifierUnavailable)) return 3;
    if (!result.has_manifest || !result.has_dex || !result.has_v2_v3_signing_block ||
        result.signature_verified) return 4;

    bool verifier_called = false;
    result = inspect_apk(valid_structure, [&](std::span<const std::uint8_t> apk) {
        verifier_called = apk.size() == valid_structure.size();
        return false;
    });
    if (!verifier_called || !expect(result.error, ApkError::SignatureRejected)) return 5;
    if (result.signature_verified) return 6;

    result = inspect_apk(valid_structure, [](std::span<const std::uint8_t>) { return true; });
    if (!result || !result.signature_verified) return 7;

    const auto no_signing_block = make_apk({
        {"AndroidManifest.xml", {0x01}, 0, 0, 0},
        {"classes.dex", {0x64}, 0, 0, 0}
    }, false);
    if (!expect(inspect_apk(no_signing_block,
        [](std::span<const std::uint8_t>) { return true; }).error,
        ApkError::MissingSigningBlock)) return 8;

    const auto unknown_signing_pair = make_apk({
        {"AndroidManifest.xml", {0x01}, 0, 0, 0},
        {"classes.dex", {0x64}, 0, 0, 0}
    }, true, 0x12345678);
    if (!expect(inspect_apk(unknown_signing_pair,
        [](std::span<const std::uint8_t>) { return true; }).error,
        ApkError::MissingSigningBlock)) return 12;

    const auto unsafe_path = make_apk({
        {"../AndroidManifest.xml", {0x01}, 0, 0, 0},
        {"classes.dex", {0x64}, 0, 0, 0}
    });
    if (!expect(inspect_apk(unsafe_path,
        [](std::span<const std::uint8_t>) { return true; }).error,
        ApkError::UnsafePath)) return 9;

    const auto duplicate = make_apk({
        {"AndroidManifest.xml", {0x01}, 0, 0, 0},
        {"AndroidManifest.xml", {0x02}, 0, 0, 0},
        {"classes.dex", {0x64}, 0, 0, 0}
    });
    if (!expect(inspect_apk(duplicate,
        [](std::span<const std::uint8_t>) { return true; }).error,
        ApkError::DuplicateEntry)) return 10;

    const auto encrypted = make_apk({
        {"AndroidManifest.xml", {0x01}, 0x0001, 0, 0},
        {"classes.dex", {0x64}, 0, 0, 0}
    });
    if (!expect(inspect_apk(encrypted,
        [](std::span<const std::uint8_t>) { return true; }).error,
        ApkError::EncryptedEntry)) return 11;

    return 0;
}
