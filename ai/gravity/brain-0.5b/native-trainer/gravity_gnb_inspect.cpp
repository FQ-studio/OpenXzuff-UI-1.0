// Gravity GNB1 container inspector — hardened host-side validation prototype.
// GNB1 is a new experimental format; this does not reinterpret legacy .gnb files.
// TensorRecord stores rank but not axis dimensions, so shape-product validation is not possible yet.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

#pragma pack(push,1)
struct Header {
  char magic[8];
  uint32_t version;
  uint32_t header_bytes;
  uint64_t manifest_bytes;
  uint64_t tensor_count;
  uint64_t payload_bytes;
  uint64_t payload_fnv1a64;
};
struct TensorRecord {
  uint16_t name_bytes;
  uint16_t dtype;       // 1 = little-endian IEEE-754 FP32
  uint32_t rank;        // 1..4; axis dimensions are not encoded in GNB1 v1
  uint64_t elements;
  uint64_t payload_offset;
  uint64_t payload_bytes;
};
#pragma pack(pop)

struct TensorRange {
  uint64_t begin;
  uint64_t end;
};

static uint64_t fnv1a(const uint8_t* p, size_t n) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
  return h;
}

static bool read_exact(std::ifstream& f, void* p, size_t n) {
  return n == 0 || bool(f.read(static_cast<char*>(p), static_cast<std::streamsize>(n)));
}

static uint32_t read_le_u32(const uint8_t* p) {
  return uint32_t(p[0]) |
         (uint32_t(p[1]) << 8) |
         (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "usage: gravity_gnb_inspect MODEL.gnb\n";
    return 2;
  }

  std::ifstream f(argv[1], std::ios::binary | std::ios::ate);
  if (!f) {
    std::cerr << "GNB_OPEN=FAIL\n";
    return 3;
  }

  const auto end = f.tellg();
  if (end < static_cast<std::streamoff>(sizeof(Header))) {
    std::cerr << "GNB_HEADER=FAIL\n";
    return 4;
  }
  const uint64_t file_bytes = static_cast<uint64_t>(end);
  f.seekg(0);

  Header h{};
  if (!read_exact(f, &h, sizeof(h))) {
    std::cerr << "GNB_HEADER=FAIL\n";
    return 4;
  }
  if (std::memcmp(h.magic, "GRAVGNB1", 8) != 0 ||
      h.version != 1 || h.header_bytes != sizeof(Header)) {
    std::cerr << "GNB_FORMAT=UNSUPPORTED\n";
    return 5;
  }

  if (h.manifest_bytes > 16ull * 1024 * 1024 ||
      h.tensor_count > 100000 ||
      h.manifest_bytes > file_bytes - sizeof(Header) ||
      h.payload_bytes != file_bytes - sizeof(Header) - h.manifest_bytes ||
      h.payload_bytes > static_cast<uint64_t>(std::numeric_limits<size_t>::max())) {
    std::cerr << "GNB_BOUNDS=FAIL\n";
    return 6;
  }

  std::string manifest(static_cast<size_t>(h.manifest_bytes), '\0');
  if (!read_exact(f, manifest.data(), manifest.size())) {
    std::cerr << "GNB_MANIFEST=FAIL\n";
    return 7;
  }

  std::vector<uint8_t> payload(static_cast<size_t>(h.payload_bytes));
  if (!read_exact(f, payload.data(), payload.size())) {
    std::cerr << "GNB_PAYLOAD=FAIL\n";
    return 8;
  }
  if (fnv1a(payload.data(), payload.size()) != h.payload_fnv1a64) {
    std::cerr << "GNB_CHECKSUM=FAIL\n";
    return 9;
  }

  size_t cursor = 0;
  uint64_t total_elements = 0;
  std::set<std::string> names;
  std::vector<TensorRange> ranges;
  ranges.reserve(static_cast<size_t>(h.tensor_count));

  for (uint64_t i = 0; i < h.tensor_count; ++i) {
    if (cursor > payload.size() || sizeof(TensorRecord) > payload.size() - cursor) {
      std::cerr << "GNB_TENSOR_TABLE=FAIL\n";
      return 10;
    }

    TensorRecord r{};
    std::memcpy(&r, payload.data() + cursor, sizeof(r));
    cursor += sizeof(r);

    if (r.name_bytes == 0 || r.name_bytes > 255 ||
        r.rank == 0 || r.rank > 4 || r.dtype != 1 ||
        r.elements == 0 ||
        r.elements > std::numeric_limits<uint64_t>::max() / 4 ||
        r.payload_bytes != r.elements * 4 ||
        r.payload_offset > payload.size() ||
        r.payload_bytes > payload.size() - r.payload_offset ||
        r.name_bytes > payload.size() - cursor) {
      std::cerr << "GNB_TENSOR_RECORD=FAIL index=" << i << "\n";
      return 11;
    }

    const std::string name(
        reinterpret_cast<const char*>(payload.data() + cursor), r.name_bytes);
    if (name.find('\0') != std::string::npos || !names.insert(name).second) {
      std::cerr << "GNB_TENSOR_NAME=FAIL index=" << i << "\n";
      return 12;
    }
    cursor += r.name_bytes;

    if (r.elements > std::numeric_limits<uint64_t>::max() - total_elements) {
      std::cerr << "GNB_ELEMENT_COUNT_OVERFLOW=FAIL\n";
      return 13;
    }
    total_elements += r.elements;
    ranges.push_back({r.payload_offset, r.payload_offset + r.payload_bytes});
  }

  // Tensor data must begin after the complete record/name table.
  for (const auto& range : ranges) {
    if (range.begin < cursor) {
      std::cerr << "GNB_TENSOR_TABLE_OVERLAP=FAIL\n";
      return 14;
    }
  }

  std::sort(ranges.begin(), ranges.end(),
            [](const TensorRange& a, const TensorRange& b) {
              return a.begin < b.begin;
            });
  for (size_t i = 1; i < ranges.size(); ++i) {
    if (ranges[i].begin < ranges[i - 1].end) {
      std::cerr << "GNB_TENSOR_OVERLAP=FAIL\n";
      return 15;
    }
  }

  // Validate every FP32 value as finite. GNB1 v1 defines little-endian IEEE-754.
  static_assert(sizeof(float) == 4, "GNB1 requires 32-bit float");
  for (const auto& range : ranges) {
    for (uint64_t offset = range.begin; offset < range.end; offset += 4) {
      const uint32_t bits = read_le_u32(payload.data() + static_cast<size_t>(offset));
      float value = 0.0f;
      std::memcpy(&value, &bits, sizeof(value));
      if (!std::isfinite(value)) {
        std::cerr << "GNB_FP32_FINITE=FAIL\n";
        return 16;
      }
    }
  }

  std::cout << "GNB_FORMAT=GRAVGNB1\n"
            << "GNB_VERSION=" << h.version << "\n"
            << "GNB_TENSORS=" << h.tensor_count << "\n"
            << "GNB_ELEMENTS=" << total_elements << "\n"
            << "GNB_NAMES_UNIQUE=PASS\n"
            << "GNB_RANGES_NONOVERLAP=PASS\n"
            << "GNB_FP32_FINITE=PASS\n"
            << "GNB_CHECKSUM=PASS\n"
            << "GNB_CONTAINER_INSPECT=PASS\n";
  return 0;
}
