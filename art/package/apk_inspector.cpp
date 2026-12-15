#include "art/package/apk_inspector.h"
#include "apk_signature_block.h"

#include <algorithm>
#include <utility>

namespace art::package {
namespace {
constexpr std::uint32_t kEocd = 0x06054b50;
constexpr std::uint32_t kCentral = 0x02014b50;
constexpr std::uint32_t kLocal = 0x04034b50;
constexpr std::uint32_t kMaxComment = 65535;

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
    std::vector<std::pair<std::size_t, std::size_t>> local_ranges;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!range_ok(cursor, 46, eocd) || u32(bytes, cursor) != kCentral) {
            out.error = ApkError::InvalidEntry; return out;
        }
        const auto flags = u16(bytes, cursor + 8);
        const auto method = u16(bytes, cursor + 10);
        const auto crc = u32(bytes, cursor + 16);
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
        std::size_t local_end = data_offset + compressed;
        if ((flags & 0x0008u) != 0) {
            std::size_t descriptor = local_end;
            if (range_ok(descriptor, 4, cd_offset) && u32(bytes, descriptor) == 0x08074b50u)
                descriptor += 4;
            if (!range_ok(descriptor, 12, cd_offset) ||
                u32(bytes, descriptor) != crc ||
                u32(bytes, descriptor + 4) != compressed ||
                u32(bytes, descriptor + 8) != uncompressed) {
                out.error = ApkError::InvalidEntry; return out;
            }
            local_end = descriptor + 12;
        }
        local_ranges.emplace_back(local_offset, local_end);
        if (std::any_of(out.entries.begin(), out.entries.end(),
                        [&](const ApkEntry& e) { return e.name == name; })) {
            out.error = ApkError::DuplicateEntry; return out;
        }
        if (name == "AndroidManifest.xml") out.has_manifest = true;
        if (name == "classes.dex") out.has_dex = true;
        out.entries.push_back({std::move(name), method, crc, compressed, uncompressed, local_offset});
        cursor += record_size;
    }
    std::sort(local_ranges.begin(), local_ranges.end());
    for (std::size_t i = 1; i < local_ranges.size(); ++i) {
        if (local_ranges[i - 1].second > local_ranges[i].first) {
            out.error = ApkError::InvalidEntry; return out;
        }
    }
    if (cursor != static_cast<std::size_t>(cd_offset) + cd_size) {
        out.error = ApkError::InvalidDirectory; return out;
    }
    if (!out.has_manifest) { out.error = ApkError::MissingManifest; return out; }
    if (!out.has_dex) { out.error = ApkError::MissingDex; return out; }
    out.has_v2_v3_signing_block = detail::validate_apk_signing_block(bytes, cd_offset);
    if (!out.has_v2_v3_signing_block) { out.error = ApkError::MissingSigningBlock; return out; }
    if (!verify_signature) { out.error = ApkError::SignatureVerifierUnavailable; return out; }
    if (!verify_signature(bytes)) { out.error = ApkError::SignatureRejected; return out; }
    out.signature_verified = true;
    out.error = ApkError::Ok;
    return out;
}


ApkError extract_apk_entry(std::span<const std::uint8_t> apk, const ApkEntry& entry,
                           std::vector<std::uint8_t>& output) noexcept {
    try {
        output.clear();
        if (entry.compression_method != 0) return ApkError::UnsupportedCompression;
        const auto offset = static_cast<std::size_t>(entry.local_header_offset);
        if (!range_ok(offset, 30, apk.size()) || u32(apk, offset) != kLocal)
            return ApkError::InvalidEntry;
        const auto local_flags = u16(apk, offset + 6);
        const auto local_method = u16(apk, offset + 8);
        const auto name_len = u16(apk, offset + 26);
        const auto extra_len = u16(apk, offset + 28);
        const auto data_offset = offset + 30u + name_len + extra_len;
        if ((local_flags & 0x0041u) != 0) return ApkError::EncryptedEntry;
        if (local_method != entry.compression_method ||
            !range_ok(data_offset, entry.compressed_size, apk.size()) ||
            entry.compressed_size != entry.uncompressed_size)
            return ApkError::InvalidEntry;
        if ((local_flags & 0x0008u) == 0 &&
            (u32(apk, offset + 14) != entry.crc32 ||
             u32(apk, offset + 18) != entry.compressed_size ||
             u32(apk, offset + 22) != entry.uncompressed_size))
            return ApkError::InvalidEntry;
        if (name_len != entry.name.size() ||
            !std::equal(entry.name.begin(), entry.name.end(),
                        reinterpret_cast<const char*>(apk.data() + offset + 30)))
            return ApkError::InvalidEntry;
        const auto data = apk.subspan(data_offset, entry.compressed_size);
        std::uint32_t crc = 0xffffffffu;
        for (const auto byte : data) {
            crc ^= byte;
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
        crc ^= 0xffffffffu;
        if (crc != entry.crc32) return ApkError::ChecksumMismatch;
        output.assign(data.begin(), data.end());
        return ApkError::Ok;
    } catch (...) {
        output.clear();
        return ApkError::InvalidEntry;
    }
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
    case ApkError::UnsupportedCompression: return "unsupported_compression";
    case ApkError::ChecksumMismatch: return "checksum_mismatch";
    }
    return "unknown";
}
} // namespace art::package
