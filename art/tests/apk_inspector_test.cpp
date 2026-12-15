#include "art/package/apk_inspector.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

std::uint32_t crc32(const Bytes& data) {
    std::uint32_t crc = 0xffffffffu;
    for (const auto byte : data) {
        crc ^= byte;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xffffffffu;
}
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
void put_lp(Bytes& out, const Bytes& value) {
    put32(out, static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}
Bytes make_v2_value(unsigned invalid = 0) {
    Bytes digest_record; put32(digest_record, 0x0103); put_lp(digest_record, Bytes(32, 0x11));
    Bytes digests; put_lp(digests, digest_record);
    if (invalid == 1) put_lp(digests, digest_record);
    Bytes certs; put_lp(certs, invalid == 2 ? Bytes{0x30, 0x02, 0x00} : Bytes{0x30, 0x00});
    Bytes signed_data; put_lp(signed_data, digests); put_lp(signed_data, certs); put_lp(signed_data, Bytes{});
    Bytes signature_record; put32(signature_record, 0x0103); put_lp(signature_record, Bytes{0x22});
    Bytes signatures; put_lp(signatures, signature_record);
    if (invalid == 1) put_lp(signatures, signature_record);
    Bytes signer; put_lp(signer, signed_data); put_lp(signer, signatures);
    put_lp(signer, invalid == 3 ? Bytes{0x30, 0x02, 0x00} : Bytes{0x30, 0x00});
    Bytes signers; put_lp(signers, signer);
    Bytes value; put_lp(value, signers); return value;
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

Bytes make_apk(std::vector<Entry> entries, bool signing_block = true,
               std::uint32_t signing_scheme_id = 0x7109871a, unsigned invalid_signer = 0) {
    Bytes out;
    for (auto& entry : entries) {
        entry.local_offset = static_cast<std::uint32_t>(out.size());
        put32(out, 0x04034b50);
        put16(out, 20); put16(out, entry.flags); put16(out, entry.method);
        put16(out, 0); put16(out, 0); put32(out, crc32(entry.data));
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
        const auto value = signing_scheme_id == 0x7109871a ? make_v2_value(invalid_signer) : Bytes{0x00};
        const auto pair_length = static_cast<std::uint64_t>(4 + value.size());
        const auto block_size = static_cast<std::uint64_t>(8 + pair_length + 8 + 16);
        put64(out, block_size);
        put64(out, pair_length);
        put32(out, signing_scheme_id);
        out.insert(out.end(), value.begin(), value.end());
        put64(out, block_size);
        put_text(out, "APK Sig Block 42");
    }

    const auto cd_offset = static_cast<std::uint32_t>(out.size());
    for (const auto& entry : entries) {
        put32(out, 0x02014b50);
        put16(out, 20); put16(out, 20);
        put16(out, entry.flags); put16(out, entry.method);
        put16(out, 0); put16(out, 0); put32(out, crc32(entry.data));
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

    result = inspect_apk(valid_structure, [](std::span<const std::uint8_t>) { return true; });
    if (!result || result.entries.size() != 2) return 17;
    Bytes extracted;
    if (art::package::extract_apk_entry(valid_structure, result.entries[0], extracted) != ApkError::Ok ||
        extracted != Bytes{0x01}) return 18;
    auto corrupted = valid_structure;
    corrupted[30 + std::string("AndroidManifest.xml").size()] ^= 0x01;
    if (art::package::extract_apk_entry(corrupted, result.entries[0], extracted) !=
        ApkError::ChecksumMismatch) return 19;
    const auto deflated = make_apk({
        {"AndroidManifest.xml", {0x01}, 0, 8, 0},
        {"classes.dex", {0x64}, 0, 0, 0}
    });
    auto deflated_result = inspect_apk(deflated, [](std::span<const std::uint8_t>) { return true; });
    if (!deflated_result || art::package::extract_apk_entry(deflated, deflated_result.entries[0], extracted) !=
        ApkError::UnsupportedCompression) return 20;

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

    for (unsigned malformed = 1; malformed <= 3; ++malformed) {
        const auto bad_signer = make_apk({
            {"AndroidManifest.xml", {0x01}, 0, 0, 0},
            {"classes.dex", {0x64}, 0, 0, 0}
        }, true, 0x7109871a, malformed);
        if (!expect(inspect_apk(bad_signer,
            [](std::span<const std::uint8_t>) { return true; }).error,
            ApkError::MissingSigningBlock)) return 13 + static_cast<int>(malformed);
    }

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
