#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace art::package {

enum class ApkError {
    Ok, TooSmall, MissingEndRecord, MultiDiskArchive, Zip64Unsupported,
    InvalidDirectory, InvalidEntry, EncryptedEntry, UnsafePath,
    DuplicateEntry, MissingManifest, MissingDex, MissingSigningBlock,
    SignatureRejected, SignatureVerifierUnavailable, UnsupportedCompression, ChecksumMismatch
};

struct ApkEntry {
    std::string name;
    std::uint16_t compression_method{};
    std::uint32_t crc32{};
    std::uint32_t compressed_size{};
    std::uint32_t uncompressed_size{};
    std::uint32_t local_header_offset{};
};

struct ApkInspection {
    ApkError error{ApkError::Ok};
    std::uint32_t central_directory_offset{};
    std::uint32_t central_directory_size{};
    std::vector<ApkEntry> entries;
    bool has_manifest{false};
    bool has_dex{false};
    bool has_v2_v3_signing_block{false};
    bool signature_verified{false};
    explicit operator bool() const noexcept { return error == ApkError::Ok; }
};

// The verifier must perform real APK Signature Scheme verification (v2/v3)
// against the original APK bytes. Merely finding the signing block is not trust.
using SignatureVerifier = std::function<bool(std::span<const std::uint8_t>)>;

ApkInspection inspect_apk(std::span<const std::uint8_t> bytes,
                          const SignatureVerifier& verify_signature);

ApkError extract_apk_entry(std::span<const std::uint8_t> apk, const ApkEntry& entry,\n                           std::vector<std::uint8_t>& output) noexcept;\n\nconst char* apk_error_name(ApkError error) noexcept;

} // namespace art::package
