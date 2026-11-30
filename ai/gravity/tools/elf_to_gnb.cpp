#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
constexpr std::uint64_t GNB_HEADER_SIZE = 56;
constexpr std::uint64_t GNB_SEGMENT_SIZE = 48;
constexpr std::uint32_t MAX_SEGMENTS = 64;
constexpr std::uint32_t PT_LOAD = 1;
constexpr std::uint32_t PT_DYNAMIC = 2;
constexpr std::uint32_t PT_INTERP = 3;
constexpr std::uint32_t PF_X = 1;
constexpr std::uint32_t PF_W = 2;
constexpr std::uint32_t PF_R = 4;

std::uint16_t read16(const Bytes& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 2)
        throw std::runtime_error("truncated ELF/GNB field");
    return std::uint16_t(bytes[offset]) |
           (std::uint16_t(bytes[offset + 1]) << 8);
}

std::uint32_t read32(const Bytes& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4)
        throw std::runtime_error("truncated ELF/GNB field");
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= std::uint32_t(bytes[offset + i]) << (8 * i);
    return value;
}

std::uint64_t read64(const Bytes& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 8)
        throw std::runtime_error("truncated ELF/GNB field");
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i)
        value |= std::uint64_t(bytes[offset + i]) << (8 * i);
    return value;
}

void append_le(Bytes& bytes, std::uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void store64(Bytes& bytes, std::size_t offset, std::uint64_t value) {
    if (offset > bytes.size() || bytes.size() - offset < 8)
        throw std::runtime_error("internal GNB header offset error");
    for (unsigned i = 0; i < 8; ++i)
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

bool checked_add(std::uint64_t left, std::uint64_t right, std::uint64_t& result) {
    if (right > std::numeric_limits<std::uint64_t>::max() - left)
        return false;
    result = left + right;
    return true;
}

bool valid_segment_flags(std::uint32_t flags) {
    if (flags == 0 || (flags & ~(PF_R | PF_W | PF_X)) != 0)
        return false;
    // RISC-V PTEs do not permit a write-only leaf; W^X is rejected by policy.
    if ((flags & PF_W) != 0 && ((flags & PF_R) == 0 || (flags & PF_X) != 0))
        return false;
    return true;
}

bool align_payload_offset(std::uint64_t cursor, std::uint64_t alignment,
                          std::uint64_t virtual_address, std::uint64_t& result) {
    if (alignment <= 1) {
        result = cursor;
        return true;
    }
    if ((alignment & (alignment - 1)) != 0)
        return false;
    const auto current_remainder = cursor % alignment;
    const auto desired_remainder = virtual_address % alignment;
    const auto padding = desired_remainder >= current_remainder
        ? desired_remainder - current_remainder
        : alignment - (current_remainder - desired_remainder);
    return checked_add(cursor, padding, result);
}

std::uint64_t fnv1a64(const Bytes& bytes, std::size_t start) {
    std::uint64_t value = 14695981039346656037ull;
    for (std::size_t i = start; i < bytes.size(); ++i) {
        value ^= bytes[i];
        value *= 1099511628211ull;
    }
    return value;
}

Bytes read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw std::runtime_error("cannot open input");
    return Bytes(std::istreambuf_iterator<char>(input), {});
}

void write_file(const std::filesystem::path& path, const Bytes& bytes) {
    if (bytes.size() > static_cast<std::size_t>(
            std::numeric_limits<std::streamsize>::max()))
        throw std::runtime_error("output is too large for stream writer");
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
        throw std::runtime_error("cannot create output");
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    if (!output)
        throw std::runtime_error("write failed");
}

struct Segment {
    std::uint64_t virtual_address{};
    std::uint64_t memory_size{};
    std::uint64_t file_size{};
    std::uint64_t input_offset{};
    std::uint64_t payload_offset{};
    std::uint64_t alignment{};
    std::uint32_t flags{};
};

Bytes convert_elf(const Bytes& elf) {
    if (elf.size() < 64 || elf[0] != 0x7f || elf[1] != 'E' ||
        elf[2] != 'L' || elf[3] != 'F')
        throw std::runtime_error("input is not ELF");
    if (elf[4] != 2 || elf[5] != 1 || elf[6] != 1)
        throw std::runtime_error("requires ELF64 little-endian version 1");
    if (read16(elf, 16) != 2)
        throw std::runtime_error("requires static ET_EXEC ELF");
    if (read16(elf, 18) != 243)
        throw std::runtime_error("ELF machine is not RISC-V");
    if (read32(elf, 20) != 1 || read16(elf, 52) != 64 ||
        read16(elf, 54) != 56)
        throw std::runtime_error("invalid ELF64 header version or sizes");

    const auto entry = read64(elf, 24);
    const auto program_header_offset = read64(elf, 32);
    const auto program_header_count = read16(elf, 56);
    const auto program_header_bytes =
        std::uint64_t(program_header_count) * std::uint64_t(56);
    if (program_header_count == 0 || program_header_offset < 64 ||
        program_header_offset > elf.size() ||
        program_header_bytes > elf.size() - program_header_offset)
        throw std::runtime_error("invalid program-header table");

    std::vector<Segment> segments;
    for (std::uint16_t index = 0; index < program_header_count; ++index) {
        const auto offset = static_cast<std::size_t>(
            program_header_offset + std::uint64_t(index) * 56);
        const auto type = read32(elf, offset);
        if (type == PT_DYNAMIC || type == PT_INTERP)
            throw std::runtime_error("dynamic or interpreted ELF is unsupported");
        if (type != PT_LOAD)
            continue;

        const auto flags = read32(elf, offset + 4);
        const auto file_offset = read64(elf, offset + 8);
        const auto virtual_address = read64(elf, offset + 16);
        const auto file_size = read64(elf, offset + 32);
        const auto memory_size = read64(elf, offset + 40);
        const auto alignment = read64(elf, offset + 48);

        if (file_size > memory_size || file_offset > elf.size() ||
            file_size > elf.size() - file_offset)
            throw std::runtime_error("invalid PT_LOAD file bounds");
        if (memory_size == 0)
            continue;
        std::uint64_t memory_end = 0;
        if (!checked_add(virtual_address, memory_size, memory_end))
            throw std::runtime_error("PT_LOAD virtual range overflows");
        if (!valid_segment_flags(flags))
            throw std::runtime_error("PT_LOAD has unsupported or W^X flags");
        if (alignment > 1 &&
            (((alignment & (alignment - 1)) != 0) ||
             (virtual_address % alignment) != (file_offset % alignment)))
            throw std::runtime_error("invalid PT_LOAD alignment");

        segments.push_back({virtual_address, memory_size, file_size,
                            file_offset, 0, alignment, flags});
        if (segments.size() > MAX_SEGMENTS)
            throw std::runtime_error("requires 1..64 PT_LOAD segments");
    }

    if (segments.empty())
        throw std::runtime_error("requires 1..64 PT_LOAD segments");
    if ((entry & 1U) != 0)
        throw std::runtime_error("RISC-V entry point is not 2-byte aligned");

    std::sort(segments.begin(), segments.end(),
              [](const Segment& left, const Segment& right) {
                  return left.virtual_address < right.virtual_address;
              });

    bool entry_is_executable = false;
    std::uint64_t previous_memory_end = 0;
    bool first_segment = true;
    for (const auto& segment : segments) {
        std::uint64_t memory_end = 0;
        if (!checked_add(segment.virtual_address, segment.memory_size, memory_end))
            throw std::runtime_error("PT_LOAD virtual range overflows");
        if (!first_segment && segment.virtual_address < previous_memory_end)
            throw std::runtime_error("overlapping PT_LOAD virtual ranges");
        previous_memory_end = memory_end;
        first_segment = false;

        std::uint64_t file_backed_end = 0;
        if (!checked_add(segment.virtual_address, segment.file_size, file_backed_end))
            throw std::runtime_error("PT_LOAD file-backed range overflows");
        if ((segment.flags & PF_X) != 0 && entry >= segment.virtual_address &&
            entry < file_backed_end)
            entry_is_executable = true;
    }
    if (!entry_is_executable)
        throw std::runtime_error("ELF entry point is outside executable file-backed PT_LOAD");

    const auto table_bytes = std::uint64_t(segments.size()) * GNB_SEGMENT_SIZE;
    const auto payload_start = GNB_HEADER_SIZE + table_bytes;
    std::uint64_t payload_cursor = payload_start;
    for (auto& segment : segments) {
        if (!align_payload_offset(payload_cursor, segment.alignment,
                                  segment.virtual_address, segment.payload_offset))
            throw std::runtime_error("GNB payload alignment overflows");
        if (!checked_add(segment.payload_offset, segment.file_size, payload_cursor))
            throw std::runtime_error("GNB payload size overflows");
    }
    if (payload_cursor > std::numeric_limits<std::size_t>::max())
        throw std::runtime_error("GNB output is too large");

    Bytes output;
    output.reserve(static_cast<std::size_t>(payload_cursor));
    output.insert(output.end(), {'G', 'N', 'B', '1'});
    append_le(output, 1, 2);
    append_le(output, GNB_HEADER_SIZE, 2);
    append_le(output, 1, 4); // Architecture: RV64.
    append_le(output, 0, 4); // Flags reserved in v1.
    append_le(output, entry, 8);
    append_le(output, segments.size(), 4);
    append_le(output, 0, 4); // Reserved.
    append_le(output, GNB_HEADER_SIZE, 8);
    append_le(output, payload_start, 8);
    append_le(output, 0, 8); // Checksum written after the payload.

    for (const auto& segment : segments) {
        append_le(output, segment.virtual_address, 8);
        append_le(output, segment.memory_size, 8);
        append_le(output, segment.file_size, 8);
        append_le(output, segment.payload_offset, 8);
        append_le(output, segment.alignment, 8);
        append_le(output, segment.flags, 4);
        append_le(output, 0, 4); // Segment reserved.
    }

    for (const auto& segment : segments) {
        if (segment.payload_offset > output.size())
            output.resize(static_cast<std::size_t>(segment.payload_offset), 0);
        if (segment.payload_offset != output.size())
            throw std::runtime_error("internal GNB payload overlap");
        if (segment.file_size != 0) {
            const auto begin = static_cast<std::size_t>(segment.input_offset);
            const auto count = static_cast<std::size_t>(segment.file_size);
            output.insert(output.end(), elf.begin() + static_cast<std::ptrdiff_t>(begin),
                          elf.begin() + static_cast<std::ptrdiff_t>(begin + count));
        }
    }

    if (output.size() != payload_cursor)
        throw std::runtime_error("internal GNB payload size mismatch");
    store64(output, 48, fnv1a64(output, static_cast<std::size_t>(GNB_HEADER_SIZE)));
    return output;
}

bool verify_gnb(const Bytes& image) {
    if (image.size() < GNB_HEADER_SIZE || image[0] != 'G' ||
        image[1] != 'N' || image[2] != 'B' || image[3] != '1' ||
        read16(image, 4) != 1 || read16(image, 6) != GNB_HEADER_SIZE ||
        read32(image, 8) != 1 || read32(image, 12) != 0 ||
        read32(image, 28) != 0)
        return false;

    const auto entry = read64(image, 16);
    const auto count = read32(image, 24);
    const auto table_offset = read64(image, 32);
    const auto payload_start = read64(image, 40);
    if (count == 0 || count > MAX_SEGMENTS || table_offset != GNB_HEADER_SIZE ||
        payload_start != GNB_HEADER_SIZE + std::uint64_t(count) * GNB_SEGMENT_SIZE ||
        payload_start > image.size() || (entry & 1U) != 0)
        return false;
    if (fnv1a64(image, static_cast<std::size_t>(GNB_HEADER_SIZE)) !=
        read64(image, 48))
        return false;

    std::uint64_t previous_payload_end = payload_start;
    std::uint64_t previous_memory_end = 0;
    bool first_segment = true;
    bool entry_is_executable = false;

    for (std::uint32_t index = 0; index < count; ++index) {
        const auto offset = static_cast<std::size_t>(
            GNB_HEADER_SIZE + std::uint64_t(index) * GNB_SEGMENT_SIZE);
        const auto virtual_address = read64(image, offset);
        const auto memory_size = read64(image, offset + 8);
        const auto file_size = read64(image, offset + 16);
        const auto payload_offset = read64(image, offset + 24);
        const auto alignment = read64(image, offset + 32);
        const auto flags = read32(image, offset + 40);
        const auto reserved = read32(image, offset + 44);

        if (memory_size == 0 || file_size > memory_size || reserved != 0 ||
            !valid_segment_flags(flags))
            return false;

        std::uint64_t memory_end = 0;
        std::uint64_t payload_end = 0;
        std::uint64_t file_backed_end = 0;
        if (!checked_add(virtual_address, memory_size, memory_end) ||
            !checked_add(payload_offset, file_size, payload_end) ||
            !checked_add(virtual_address, file_size, file_backed_end))
            return false;
        if (payload_offset < previous_payload_end || payload_offset > image.size() ||
            file_size > image.size() - payload_offset)
            return false;
        if (alignment > 1 &&
            (((alignment & (alignment - 1)) != 0) ||
             (payload_offset % alignment) != (virtual_address % alignment)))
            return false;
        if (!first_segment &&
            (virtual_address < previous_memory_end ||
             virtual_address < read64(image, offset - GNB_SEGMENT_SIZE)))
            return false;

        for (std::uint64_t padding = previous_payload_end;
             padding < payload_offset; ++padding) {
            if (image[static_cast<std::size_t>(padding)] != 0)
                return false;
        }

        if ((flags & PF_X) != 0 && entry >= virtual_address &&
            entry < file_backed_end)
            entry_is_executable = true;

        previous_payload_end = payload_end;
        previous_memory_end = memory_end;
        first_segment = false;
    }

    return entry_is_executable && previous_payload_end == image.size();
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--verify") {
            const auto image = read_file(argv[2]);
            if (!verify_gnb(image)) {
                std::cerr << "GNB verification failed\n";
                return 1;
            }
            std::cout << "GNB v1 verified: RV64 checksum and segment contract OK\n";
            return 0;
        }
        if (argc != 3) {
            std::cerr << "usage: gravity-elf-to-gnb input.elf output.gnb | --verify image.gnb\n";
            return 2;
        }
        const auto image = convert_elf(read_file(argv[1]));
        write_file(argv[2], image);
        std::cout << "Converted RV64 ELF to GNB v1 (" << image.size() << " bytes)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "GNB: " << error.what() << "\n";
        return 1;
    }
}
