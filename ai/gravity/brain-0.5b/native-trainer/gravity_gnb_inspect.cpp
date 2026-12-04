// Gravity GNB container inspector — versioned, bounds-checked host-side prototype.
// This defines GNB1 explicitly; it does NOT silently reinterpret older GNB files.
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#pragma pack(push,1)
struct Header {
  char magic[8];              // "GRAVGNB1"
  uint32_t version;           // 1
  uint32_t header_bytes;      // sizeof(Header)
  uint64_t manifest_bytes;
  uint64_t tensor_count;
  uint64_t payload_bytes;
  uint64_t payload_fnv1a64;
};
struct TensorRecord {
  uint16_t name_bytes;
  uint16_t dtype;             // 1 = little-endian FP32
  uint32_t rank;              // 1..4
  uint64_t elements;
  uint64_t payload_offset;
  uint64_t payload_bytes;
};
#pragma pack(pop)

static uint64_t fnv1a(const uint8_t* p, size_t n) {
  uint64_t h=14695981039346656037ull;
  for(size_t i=0;i<n;i++){ h^=p[i]; h*=1099511628211ull; }
  return h;
}
static bool read_exact(std::ifstream& f, void* p, size_t n) {
  return n==0 || bool(f.read(static_cast<char*>(p),static_cast<std::streamsize>(n)));
}
int main(int argc,char**argv) {
  if(argc!=2){ std::cerr<<"usage: gravity_gnb_inspect MODEL.gnb\n"; return 2; }
  std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
  if(!f){std::cerr<<"GNB_OPEN=FAIL\n";return 3;}
  auto end=f.tellg();
  if(end<static_cast<std::streamoff>(sizeof(Header))){std::cerr<<"GNB_HEADER=FAIL\n";return 4;}
  const uint64_t file_bytes=static_cast<uint64_t>(end);
  f.seekg(0);
  Header h{};
  if(!read_exact(f,&h,sizeof(h))){std::cerr<<"GNB_HEADER=FAIL\n";return 4;}
  if(std::memcmp(h.magic,"GRAVGNB1",8)!=0 || h.version!=1 || h.header_bytes!=sizeof(Header)){
    std::cerr<<"GNB_FORMAT=UNSUPPORTED\n";return 5;
  }
  if(h.manifest_bytes>16ull*1024*1024 || h.tensor_count>100000 ||
     h.payload_bytes>file_bytes || sizeof(Header)+h.manifest_bytes>file_bytes ||
     h.payload_bytes!=file_bytes-sizeof(Header)-h.manifest_bytes){
    std::cerr<<"GNB_BOUNDS=FAIL\n";return 6;
  }
  std::string manifest(static_cast<size_t>(h.manifest_bytes),'\0');
  if(!read_exact(f,manifest.data(),manifest.size())){std::cerr<<"GNB_MANIFEST=FAIL\n";return 7;}
  std::vector<uint8_t> payload(static_cast<size_t>(h.payload_bytes));
  if(!read_exact(f,payload.data(),payload.size())){std::cerr<<"GNB_PAYLOAD=FAIL\n";return 8;}
  if(fnv1a(payload.data(),payload.size())!=h.payload_fnv1a64){std::cerr<<"GNB_CHECKSUM=FAIL\n";return 9;}
  size_t cursor=0;
  uint64_t total_elements=0;
  for(uint64_t i=0;i<h.tensor_count;i++){
    TensorRecord r{};
    if(cursor>payload.size() || sizeof(r)>payload.size()-cursor){std::cerr<<"GNB_TENSOR_TABLE=FAIL\n";return 10;}
    std::memcpy(&r,payload.data()+cursor,sizeof(r)); cursor+=sizeof(r);
    if(r.name_bytes==0 || r.name_bytes>255 || r.rank==0 || r.rank>4 ||
       r.dtype!=1 || r.elements>std::numeric_limits<uint64_t>::max()/4 ||
       r.payload_bytes!=r.elements*4 || r.payload_offset>payload.size() ||
       r.payload_bytes>payload.size()-r.payload_offset ||
       r.name_bytes>payload.size()-cursor){
      std::cerr<<"GNB_TENSOR_RECORD=FAIL index="<<i<<"\n";return 11;
    }
    cursor+=r.name_bytes;
    total_elements+=r.elements;
  }
  if(cursor>payload.size()){std::cerr<<"GNB_TABLE_BOUNDS=FAIL\n";return 12;}
  std::cout<<"GNB_FORMAT=GRAVGNB1\n"
           <<"GNB_VERSION="<<h.version<<"\n"
           <<"GNB_TENSORS="<<h.tensor_count<<"\n"
           <<"GNB_ELEMENTS="<<total_elements<<"\n"
           <<"GNB_CHECKSUM=PASS\n"
           <<"GNB_CONTAINER_INSPECT=PASS\n";
  return 0;
}
