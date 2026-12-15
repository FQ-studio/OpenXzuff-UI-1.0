#include "apk_signature_block.h"
#include <algorithm>
#include <span>
#include <algorithm>
#include <vector>
namespace art::package::detail {
namespace {
constexpr char magic[] = "APK Sig Block 42";
constexpr std::uint32_t v2 = 0x7109871a, v3 = 0xf05368c0;
bool ok(std::size_t p, std::size_t n, std::size_t e) noexcept { return p <= e && n <= e-p; }
std::uint32_t r32(std::span<const std::uint8_t> b, std::size_t p) noexcept {
 return std::uint32_t(b[p]) | (std::uint32_t(b[p+1])<<8) | (std::uint32_t(b[p+2])<<16) | (std::uint32_t(b[p+3])<<24);
}
std::uint64_t r64(std::span<const std::uint8_t> b, std::size_t p) noexcept { return r32(b,p) | (std::uint64_t(r32(b,p+4))<<32); }
bool read_lp(std::span<const std::uint8_t> b, std::size_t& p, std::span<const std::uint8_t>& v) noexcept {
 if(!ok(p,4,b.size())) return false;
 auto n=r32(b,p); p+=4; if(!ok(p,n,b.size())) return false;
 v=b.subspan(p,n); p+=n; return true;
}
bool algorithms(std::span<const std::uint8_t> b, std::vector<std::uint32_t>& ids) {
 std::size_t p=0;
 while(p<b.size()) {
  std::span<const std::uint8_t> item, blob;
  if(!read_lp(b,p,item)||item.size()<8) return false;
  auto id=r32(item,0); std::size_t q=4;
  if(!read_lp(item,q,blob)||blob.empty()||q!=item.size()) return false;
  if(std::find(ids.begin(),ids.end(),id)!=ids.end()) return false;
  ids.push_back(id);
 }
 return p==b.size()&&!ids.empty();
}
bool der_sequence(std::span<const std::uint8_t> b) noexcept {
 if(b.size()<2||b[0]!=0x30) return false;
 std::size_t p=1, length=0;
 const auto first=b[p++];
 if(first<0x80) length=first;
 else {
  const auto octets=static_cast<std::size_t>(first&0x7f);
  if(octets==0||octets>sizeof(std::size_t)||!ok(p,octets,b.size())||b[p]==0) return false;
  for(std::size_t i=0;i<octets;++i) {
   if(length>(static_cast<std::size_t>(-1)>>8)) return false;
   length=(length<<8)|b[p++];
  }
  if(length<128) return false;
 }
 return length==b.size()-p;
}
bool records(std::span<const std::uint8_t> b, unsigned kind) noexcept {
 std::size_t p=0,count=0;
 while(p<b.size()) {
  std::span<const std::uint8_t> item;
  if(!read_lp(b,p,item)||item.empty()) return false;
  if(kind==0 && !der_sequence(item)) return false;
  if(kind==1 && item.size()<4) return false;
  ++count;
 }
 return p==b.size()&&count!=0;
}
bool signer(std::span<const std::uint8_t> b,bool is_v3) {
 std::size_t p=0; std::span<const std::uint8_t> sd,sigs,key;
 if(!read_lp(b,p,sd)) return false;
 std::uint32_t min=0,max=0;
 if(is_v3) { if(!ok(p,8,b.size())) return false; min=r32(b,p); max=r32(b,p+4); p+=8; if(min>max) return false; }
 if(!read_lp(b,p,sigs)||!read_lp(b,p,key)||!der_sequence(key)||p!=b.size()) return false;
 std::vector<std::uint32_t> sig_ids;
 if(!algorithms(sigs,sig_ids)) return false;
 std::size_t q=0; std::span<const std::uint8_t> digs,certs,attrs;
 if(!read_lp(sd,q,digs)||!read_lp(sd,q,certs)) return false;
 if(is_v3) {
  if(!ok(q,8,sd.size())||r32(sd,q)!=min||r32(sd,q+4)!=max) return false;
  q+=8;
 }
 if(!read_lp(sd,q,attrs)||q!=sd.size()) return false;
 std::vector<std::uint32_t> dig_ids;
 if(!algorithms(digs,dig_ids)||dig_ids!=sig_ids||!records(certs,0)) return false;
 return attrs.empty()||records(attrs,1);
}
bool scheme(std::span<const std::uint8_t> b,bool is_v3) {
 std::size_t p=0; std::span<const std::uint8_t> signers;
 if(!read_lp(b,p,signers)||p!=b.size()) return false;
 std::size_t q=0,count=0;
 while(q<signers.size()) {
  std::span<const std::uint8_t> s;
  if(!read_lp(signers,q,s)||s.empty()||!signer(s,is_v3)) return false;
  ++count;
 }
 return q==signers.size()&&count!=0;
}
}
bool validate_apk_signing_block(std::span<const std::uint8_t> b,std::size_t cd) noexcept {
 try {
  if(cd<32||!ok(cd-24,24,b.size())) return false;
  if(!std::equal(magic,magic+16,reinterpret_cast<const char*>(b.data()+cd-16))) return false;
  auto size=r64(b,cd-24);
  if(size<32||size>cd-8) return false;
  auto start=cd-static_cast<std::size_t>(size)-8;
  if(r64(b,start)!=size) return false;
  auto end=cd-24; std::size_t p=start+8; bool found=false;
  while(p<end) {
   if(!ok(p,8,end)) return false;
   auto n=r64(b,p); p+=8;
   if(n<4||n>end-p) return false;
   auto id=r32(b,p); auto value=b.subspan(p+4,static_cast<std::size_t>(n)-4);
   if(id==v2||id==v3) { if(!scheme(value,id==v3)) return false; found=true; }
   p+=static_cast<std::size_t>(n);
  }
  return p==end&&found;
 } catch(...) { return false; }
}
}
