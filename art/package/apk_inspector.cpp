#include "art/package/apk_inspector.h"

#include <algorithm>
#include <utility>

namespace art::package {
namespace {
constexpr std::uint32_t kEocd = 0x06054b50;
constexpr std::uint32_t kCentral = 0x02014b50;
constexpr std::uint32_t kLocal = 0x04034b50;
constexpr std::uint32_t kMaxComment = 65535;
constexpr char kSigningMagic[] = "APK Sig Block 42";

bool range_ok(std::size_t offset, std::size_t length, std::size_t total) noexcept {
    return offset <= total && length <= total - offset;
}
std::uint16_t u16(std::span<const std::uint8_t> b, std::size_t p) noexcept {
    return static_cast<std::uint16_t>(b[p]) |
           static_cast<std::uint16_t>(b[p + 1] << 8);
}
std::uint32_t u32(std::span<const std::uint8_t> b, std::size_t p) noexcept {
    return static_cast<std::uint32_t>(b[p]) |
           (static_cast<std::uint32_t>(b[p + 1]) << 8) |
           (static_cast<std::uint32_t>(b[p + 2]) << 16) |
           (static_cast<std::uint32_t>(b[p + 3]) << 24);
}
bool safe_name(const std::string& name) {
    if (name.empty() || name.front() == '/' || name.front() == '\\') return false;
    if (name.find('\\') != std::string::npos || name.find('\0') != std::string::npos ||
        name.find(':') != std::string::npos) return false;
    for (unsigned char ch : name) {
        if (ch < 0x20u || ch == 0x7fu) return false;
    }
    std::size_t start = 0;
    while (start <= name.size()) {
        const auto end = name.find('/', start);
        const auto part = name.substr(start, end == std::string::npos ? end : end - start);
        if (part == ".." || part == ".") return false;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return true;
}
bool has_signing_block(std::span<const std::uint8_t> b, std::size_t cd) noexcept {
    constexpr std::uint32_t kV2BlockId = 0x7109871a;
    constexpr std::uint32_t kV3BlockId = 0xf05368c0;
    if (cd < 32 || !range_ok(cd - 24, 24, b.size())) return false;
    const auto magic = cd - 16;
    if (!std::equal(kSigningMagic, kSigningMagic + 16,
                    reinterpret_cast<const char*>(b.data() + magic))) return false;

    const auto read64 = [&](std::size_t p) noexcept -> std::uint64_t {
        return static_cast<std::uint64_t>(u32(b, p)) |
               (static_cast<std::uint64_t>(u32(b, p + 4)) << 32);
    };
    const std::uint64_t trailing_size = read64(cd - 24);
    if (trailing_size < 32 || trailing_size > cd - 8) return false;
    const std::size_t start = cd - static_cast<std::size_t>(trailing_size) - 8;
    if (read64(start) != trailing_size) return false;

    const std::size_t pairs_begin = start + 8;
    const std::size_t pairs_end = cd - 24;
    if (pairs_begin > pairs_end) return false;
    std::size_t cursor = pairs_begin;
    bool has_supported_scheme = false;
    while (cursor < pairs_end) {
        if (!range_ok(cursor, 8, pairs_end)) return false;
        const std::uint64_t pair_length = read64(cursor);
        cursor += 8;
        if (pair_length < 4 || pair_length > pairs_end - cursor) return false;
        const auto id = u32(b, cursor);
        const auto value_size = static_cast<std::size_t>(pair_length - 4);
        if ((id == kV2BlockId || id == kV3BlockId) && value_size != 0)
            has_supported_scheme = true;
        cursor += static_cast<std::size_t>(pair_length);
    }
    return cursor == pairs_end && has_supported_scheme;
}
} // namespace

ApkInspection inspect_apk(std::span<const std::uint8_t> bytes,
                          const SignatureVerifier& verify_signature) {
    ApkInspection out{};
    if (bytes.size() < 22) { out.error = ApkError::TooSmall; return out; }

    const std::size_t lower = bytes.size() > 22 + kMaxComment
        ? bytes.size() - (22 + kMaxComment) : 0;
    std::size_t eocd = bytes.size();
    for (std::size_t p = bytes.size() - 22;; --p) {
        if (u32(bytes, p) == kEocd && range_ok(p, 22, bytes.size()) &&
            p + 22u + u16(bytes, p + 20) == bytes.size()) { eocd = p; break; }
        if (p == lower) break;
    }
    if (eocd == bytes.size()) { out.error = ApkError::MissingEndRecord; return out; }
    if (u16(bytes, eocd + 4) != 0 || u16(bytes, eocd + 6) != 0 ||
        u16(bytes, eocd + 8) != u16(bytes, eocd + 10)) {
        out.error = ApkError::MultiDiskArchive; return out;
    }
    const auto count = u16(bytes, eocd + 10);
    const auto cd_size = u32(bytes, eocd + 12);
    const auto cd_offset = u32(bytes, eocd + 16);
    if (count == 0xffff || cd_size == 0xffffffffu || cd_offset == 0xffffffffu) {
        out.error = ApkError::Zip64Unsupported; return out;
    }
    if (!range_ok(cd_offset, cd_size, eocd) ||
        static_cast<std::size_t>(cd_offset) + cd_size != eocd) {
        out.error = ApkError::InvalidDirectory; return out;
    }
    out.central_directory_offset = cd_offset;
    out.central_directory_size = cd_size;
    out.entries.reserve(count);
    std::size_t cursor = cd_offset;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!range_ok(cursor, 46, eocd) || u32(bytes, cursor) != kCentral) {
            out.error = ApkError::InvalidEntry; return out;
        }
        const auto flags = u16(bytes, cursor + 8);
        const auto method = u16(bytes, cursor + 10);
        const auto compressed = u32(bytes, cursor + 20);
        const auto uncompressed = u32(bytes, cursor + 24);
        const auto name_len = u16(bytes, cursor + 28);
        const auto extra_len = u16(bytes, cursor + 30);
        const auto comment_len = u16(bytes, cursor + 32);
        const auto local_offset = u32(bytes, cursor + 42);
        const std::size_t record_size = 46u + name_len + extra_len + comment_len;
        if (!range_ok(cursor, record_size, eocd) || name_len == 0 ||
            compressed == 0xffffffffu || uncompressed == 0xffffffffu ||
            local_offset == 0xffffffffu) {
            out.error = ApkError::InvalidEntry; return out;
        }
        if ((flags & 0x0041u) != 0) { out.error = ApkError::EncryptedEntry; return out; }
        if (method != 0 && method != 8) { out.error = ApkError::InvalidEntry; return out; }
        std::string name(reinterpret_cast<const char*>(bytes.data() + cursor + 46), name_len);
        if (!safe_name(name)) { out.error = ApkError::UnsafePath; return out; }
        if (!range_ok(local_offset, 30, cd_offset) || u32(bytes, local_offset) != kLocal) {
            out.error = ApkError::InvalidEntry; return out;
        }
        const auto local_flags = u16(bytes, local_offset + 6);
        const auto local_method = u16(bytes, local_offset + 8);
        const auto local_name = u16(bytes, local_offset + 26);
        const auto local_extra = u16(bytes, local_offset + 28);
        const std::size_t data_offset = static_cast<std::size_t>(local_offset) + 30u +
                                        local_name + local_extra;
        if (!range_ok(data_offset, compressed, cd_offset) ||
            local_name != name_len || local_method != method ||
            ((local_flags ^ flags) & 0x0849u) != 0 ||
            !std::equal(name.begin(), name.end(),
                        reinterpret_cast<const char*>(bytes.data() + local_offset + 30))) {
            out.error = ApkError::InvalidEntry; return out;
        }
        if (std::any_of(out.entries.begin(), out.entries.end(),
                        [&](const ApkEntry& e) { return e.name == name; })) {
            out.error = ApkError::DuplicateEntry; return out;
        }
        if (name == "AndroidManifest.xml") out.has_manifest = true;
        if (name == "classes.dex") out.has_dex = true;
        out.entries.push_back({std::move(name), method, compressed, uncompressed, local_offset});
        cursor += record_size;
    }
    if (cursor != static_cast<std::size_t>(cd_offset) + cd_size) {
        out.error = ApkError::InvalidDirectory; return out;
    }
    if (!out.has_manifest) { out.error = ApkError::MissingManifest; return out; }
    if (!out.has_dex) { out.error = ApkError::MissingDex; return out; }
    out.has_v2_v3_signing_block = has_signing_block(bytes, cd_offset);
    if (!out.has_v2_v3_signing_block) { out.error = ApkError::MissingSigningBlock; return out; }
    if (!verify_signature) { out.error = ApkError::SignatureVerifierUnavailable; return out; }
    if (!verify_signature(bytes)) { out.error = ApkError::SignatureRejected; return out; }
    out.signature_verified = true;
    out.error = ApkError::Ok;
    return out;
}

const char* apk_error_name(ApkError e) noexcept {
    switch (e) {
    case ApkError::Ok: return "ok";
    case ApkError::TooSmall: return "too_small";
    case ApkError::MissingEndRecord: return "missing_end_record";
    case ApkError::MultiDiskArchive: return "multi_disk_archive";
    case ApkError::Zip64Unsupported: return "zip64_unsupported";
    case ApkError::InvalidDirectory: return "invalid_directory";
    case ApkError::InvalidEntry: return "invalid_entry";
    case ApkError::EncryptedEntry: return "encrypted_entry";
    case ApkError::UnsafePath: return "unsafe_path";
    case ApkError::DuplicateEntry: return "duplicate_entry";
    case ApkError::MissingManifest: return "missing_manifest";
    case ApkError::MissingDex: return "missing_dex";
    case ApkError::MissingSigningBlock: return "missing_signing_block";
    case ApkError::SignatureRejected: return "signature_rejected";
    case ApkError::SignatureVerifierUnavailable: return "signature_verifier_unavailable";
    }
    return "unknown";
}
} // namespace art::package
