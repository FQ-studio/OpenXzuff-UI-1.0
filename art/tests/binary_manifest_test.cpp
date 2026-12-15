#include "art/package/binary_manifest.h"
#include "art/package/apk_inspector.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace {
using B=std::vector<std::uint8_t>;
void u16(B&b,std::uint16_t v){b.push_back(v&255);b.push_back(v>>8);}
void u32(B&b,std::uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
void patch32(B&b,std::size_t p,std::uint32_t v){for(unsigned i=0;i<4;++i)b[p+i]=static_cast<std::uint8_t>(v>>(i*8));}
void lp8(B&b,std::size_t n){if(n<128)b.push_back(static_cast<std::uint8_t>(n));else{b.push_back(static_cast<std::uint8_t>(0x80|(n>>8)));b.push_back(static_cast<std::uint8_t>(n));}}
B strings_chunk(){
 const std::vector<std::string> ss={"manifest","package","versionCode","versionName","uses-sdk","minSdkVersion","targetSdkVersion","com.example.xzuff","1.0","http://schemas.android.com/apk/res/android"};
 B data;std::vector<std::uint32_t> offsets;
 for(const auto&s:ss){offsets.push_back(static_cast<std::uint32_t>(data.size()));lp8(data,s.size());lp8(data,s.size());data.insert(data.end(),s.begin(),s.end());data.push_back(0);}
 B b;u16(b,1);u16(b,28);u32(b,28+static_cast<std::uint32_t>(ss.size()*4+data.size()));u32(b,ss.size());u32(b,0);u32(b,0x100);u32(b,28+ss.size()*4);u32(b,0);for(auto x:offsets)u32(b,x);b.insert(b.end(),data.begin(),data.end());return b;
}
B start(std::uint32_t name,const std::vector<std::pair<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>>>&attrs){
 B b;u16(b,0x0102);u16(b,16);u32(b,36+static_cast<std::uint32_t>(attrs.size()*20));u32(b,1);u32(b,0xffffffff);u32(b,0xffffffff);u32(b,name);u16(b,20);u16(b,20);u16(b,attrs.size());u16(b,0);u16(b,0);u16(b,0);
 for(const auto&a:attrs){u32(b,a.second.first);u32(b,a.first);u32(b,a.second.second);u16(b,8);b.push_back(0);b.push_back(static_cast<std::uint8_t>(a.second.first==0xffffffff?0x03:0x10));u32(b,a.second.second);}return b;
}
B end(std::uint32_t name){B b;u16(b,0x0103);u16(b,16);u32(b,24);u32(b,1);u32(b,0xffffffff);u32(b,0xffffffff);u32(b,name);return b;}
B manifest(bool bad=false){
 auto pool=strings_chunk();B body=pool;
 // Attribute tuple: name index, (namespace index, typed value index/data).
 B root=start(0,{{1,{0xffffffff,7}},{2,{9,7}},{3,{9,8}}});
 // Correct typed values for versionCode/versionName are encoded explicitly below.
 auto set_type=[&](B&x,std::size_t a,std::uint8_t t,std::uint32_t raw,std::uint32_t value){patch32(x,a+8,raw);x[a+15]=t;patch32(x,a+16,value);};
 set_type(root,36+20,0x10,0xffffffff,42);
 set_type(root,36+40,0x03,8,8);
 if(bad) set_type(root,36+20,0x03,0xffffffff,0);
 B child=start(4,{{5,{9,26}},{6,{9,28}}});
 set_type(child,36,0x10,0xffffffff,26);set_type(child,56,0x10,0xffffffff,28);
 body.insert(body.end(),root.begin(),root.end());body.insert(body.end(),child.begin(),child.end());auto e1=end(4),e2=end(0);body.insert(body.end(),e1.begin(),e1.end());body.insert(body.end(),e2.begin(),e2.end());
 B out;u16(out,3);u16(out,8);u32(out,8+body.size());out.insert(out.end(),body.begin(),body.end());return out;
}
}
int main(){
 using namespace art::package;
 B small{0,1};if(parse_binary_android_manifest(small).error!=ManifestError::TooSmall)return 1;\n ApkInspection unverified{};if(parse_apk_manifest(std::span<const std::uint8_t>{},unverified).error!=ManifestError::SignatureNotVerified)return 4;
 auto good=manifest();auto r=parse_binary_android_manifest(good);
 if(!r||r.package_name!="com.example.xzuff"||r.version_code!=42||r.version_name!="1.0"||r.min_sdk!=26||r.target_sdk!=28)return 2;
 auto bad=parse_binary_android_manifest(manifest(true));if(bad.error!=ManifestError::UnsupportedValue)return 3;
 return 0;
}
