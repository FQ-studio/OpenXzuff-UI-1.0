#include "art/package/binary_manifest.h"
#include "art/package/apk_inspector.h"
#include <algorithm>
#include <utility>
#include <vector>
namespace art::package {
namespace {
constexpr std::uint16_t kXml=0x0003,kStringPool=0x0001,kStartElement=0x0102,kEndElement=0x0103;
constexpr std::uint32_t kUtf8=0x100;
constexpr std::uint8_t kString=0x03,kIntDec=0x10,kIntHex=0x11;
constexpr char kAndroidNs[]="http://schemas.android.com/apk/res/android";
bool range(std::size_t p,std::size_t n,std::size_t end) noexcept{return p<=end&&n<=end-p;}
std::uint16_t u16(std::span<const std::uint8_t>b,std::size_t p) noexcept{return std::uint16_t(b[p])|(std::uint16_t(b[p+1])<<8);}
std::uint32_t u32(std::span<const std::uint8_t>b,std::size_t p) noexcept{return std::uint32_t(b[p])|(std::uint32_t(b[p+1])<<8)|(std::uint32_t(b[p+2])<<16)|(std::uint32_t(b[p+3])<<24);}
bool length8(std::span<const std::uint8_t>b,std::size_t& p,std::size_t end,std::size_t& n) noexcept{
 if(!range(p,1,end))return false; auto a=b[p++]; if(a&0x80){if(!range(p,1,end))return false;n=((a&0x7f)<<8)|b[p++];}else n=a;return true;
}
bool length16(std::span<const std::uint8_t>b,std::size_t& p,std::size_t end,std::size_t& n) noexcept{
 if(!range(p,2,end))return false; auto a=u16(b,p);p+=2;if(a&0x8000){if(!range(p,2,end))return false;n=((a&0x7fff)<<16)|u16(b,p);p+=2;}else n=a;return true;
}
bool append_utf8(std::string& out,std::uint32_t cp) {
 if(cp<=0x7f)out.push_back(static_cast<char>(cp));
 else if(cp<=0x7ff){out.push_back(static_cast<char>(0xc0|(cp>>6)));out.push_back(static_cast<char>(0x80|(cp&63)));}
 else if(cp<=0xffff){if(cp>=0xd800&&cp<=0xdfff)return false;out.push_back(static_cast<char>(0xe0|(cp>>12)));out.push_back(static_cast<char>(0x80|((cp>>6)&63)));out.push_back(static_cast<char>(0x80|(cp&63)));}
 else if(cp<=0x10ffff){out.push_back(static_cast<char>(0xf0|(cp>>18)));out.push_back(static_cast<char>(0x80|((cp>>12)&63)));out.push_back(static_cast<char>(0x80|((cp>>6)&63)));out.push_back(static_cast<char>(0x80|(cp&63)));}
 else return false; return true;
}
bool valid_utf8(std::span<const std::uint8_t>b){
 std::size_t p=0;while(p<b.size()){auto c=b[p++];if(c<0x80)continue;unsigned n=0;std::uint32_t cp=0,min=0;
 if((c&0xe0)==0xc0){n=1;cp=c&31;min=0x80;}else if((c&0xf0)==0xe0){n=2;cp=c&15;min=0x800;}else if((c&0xf8)==0xf0){n=3;cp=c&7;min=0x10000;}else return false;
 if(!range(p,n,b.size()))return false;for(unsigned i=0;i<n;++i){auto d=b[p++];if((d&0xc0)!=0x80)return false;cp=(cp<<6)|(d&63);}if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
 }return true;
}
bool decode_string(std::span<const std::uint8_t>b,std::size_t start,std::size_t end,bool utf8,std::string& out){
 std::size_t p=start,n=0;
 if(utf8){std::size_t utf16len=0;if(!length8(b,p,end,utf16len)||!length8(b,p,end,n)||!range(p,n+1,end)||b[p+n]!=0)return false;auto raw=b.subspan(p,n);if(!valid_utf8(raw))return false;std::size_t units=0;for(std::size_t i=0;i<raw.size();){auto c=raw[i];if(c<0x80){++i;++units;}else if((c&0xe0)==0xc0){i+=2;++units;}else if((c&0xf0)==0xe0){i+=3;++units;}else{i+=4;units+=2;}}if(units!=utf16len)return false;out.assign(reinterpret_cast<const char*>(raw.data()),raw.size());return true;}
 if(!length16(b,p,end,n)||n>(end-p)/2||!range(p,n*2+2,end)||u16(b,p+n*2)!=0)return false;
 for(std::size_t i=0;i<n;++i){std::uint32_t cp=u16(b,p+i*2);if(cp>=0xd800&&cp<=0xdbff){if(++i>=n)return false;auto lo=u16(b,p+i*2);if(lo<0xdc00||lo>0xdfff)return false;cp=0x10000+((cp-0xd800)<<10)+(lo-0xdc00);}else if(cp>=0xdc00&&cp<=0xdfff)return false;if(!append_utf8(out,cp))return false;}return true;
}
struct Pool{std::vector<std::string> strings;};
bool parse_pool(std::span<const std::uint8_t>b,std::size_t off,std::size_t size,std::uint16_t hs,Pool& pool){
 if(hs<28||size<hs)return false;auto count=u32(b,off+8),styles=u32(b,off+12),flags=u32(b,off+16),strings=u32(b,off+20),stylesoff=u32(b,off+24);
 if(count>100000||styles>100000||!range(off+hs,std::size_t(count+styles)*4,off+size)||strings<hs+std::size_t(count+styles)*4||strings>size||(stylesoff&&(stylesoff>size||strings>stylesoff)))return false;
 const bool utf8=(flags&kUtf8)!=0;const auto data_end=stylesoff?off+stylesoff:off+size;pool.strings.reserve(count);
 for(std::uint32_t i=0;i<count;++i){auto rel=u32(b,off+hs+i*4);if(rel>data_end-(off+strings))return false;std::string value;if(!decode_string(b,off+strings+rel,data_end,utf8,value))return false;pool.strings.push_back(std::move(value));}
 return true;
}
bool get_string(const Pool&p,std::uint32_t i,std::string& out){if(i==0xffffffffu||i>=p.strings.size())return false;out=p.strings[i];return true;}
}
AndroidManifestInfo parse_binary_android_manifest(std::span<const std::uint8_t>b) noexcept{
 AndroidManifestInfo out{};
 try{
  if(b.size()<8){out.error=ManifestError::TooSmall;return out;}
  if(u16(b,0)!=kXml||u16(b,2)<8||u32(b,4)!=b.size()){out.error=ManifestError::InvalidHeader;return out;}
  Pool pool;bool have_pool=false,have_root=false,have_package=false,uses_sdk_seen=false;std::vector<std::string> stack;std::size_t p=u16(b,2);
  while(p<b.size()){
   if(!range(p,8,b.size())){out.error=ManifestError::InvalidChunk;return out;}
   const auto type=u16(b,p);const auto hs=u16(b,p+2);const auto sz=u32(b,p+4);
   if(hs<8||sz<hs||!range(p,sz,b.size())){out.error=ManifestError::InvalidChunk;return out;}
   if(type==kStringPool){if(have_pool||!parse_pool(b,p,sz,hs,pool)){out.error=ManifestError::InvalidStringPool;return out;}have_pool=true;}
   else if(type==kStartElement){
    if(!have_pool||hs<16||sz<36){out.error=ManifestError::InvalidElement;return out;}
    const auto nameidx=u32(b,p+20);std::string element;if(!get_string(pool,nameidx,element)){out.error=ManifestError::InvalidElement;return out;}
    const auto attr_start=u16(b,p+24),attr_size=u16(b,p+26),attr_count=u16(b,p+28);
    if(attr_size<20||attr_count>4096){out.error=ManifestError::InvalidElement;return out;}
    const std::size_t ext=p+16,base=ext+attr_start;
    if(base<p+hs||!range(base,std::size_t(attr_count)*attr_size,p+sz)){out.error=ManifestError::InvalidElement;return out;}
    if(stack.empty()){
     if(element!="manifest"||have_root){out.error=ManifestError::InvalidElement;return out;}have_root=true;
    }else if(element=="manifest"){out.error=ManifestError::InvalidElement;return out;}
    if(element=="uses-sdk"){
     if(stack.size()!=1||uses_sdk_seen){out.error=ManifestError::InvalidElement;return out;}uses_sdk_seen=true;
    }
    if(element=="manifest"||element=="uses-sdk"){
     std::vector<std::string> seen_attributes;
     for(std::uint16_t i=0;i<attr_count;++i){
      auto a=base+std::size_t(i)*attr_size;std::string aname;
      if(!get_string(pool,u32(b,a+4),aname)){out.error=ManifestError::InvalidElement;return out;}
      if(std::find(seen_attributes.begin(),seen_attributes.end(),aname)!=seen_attributes.end()){out.error=ManifestError::DuplicateAttribute;return out;}
      seen_attributes.push_back(aname);
      if(u16(b,a+12)!=8||b[a+14]!=0){out.error=ManifestError::InvalidElement;return out;}\n      const auto ns=u32(b,a);const auto raw=u32(b,a+8);const auto value_type=b[a+15];const auto data=u32(b,a+16);
      const bool android_attribute=ns!=0xffffffffu&&ns<pool.strings.size()&&pool.strings[ns]==kAndroidNs;
      std::string value;
      if(element=="manifest"&&aname=="package"&&ns==0xffffffffu){
       if(have_package||value_type!=kString||!get_string(pool,raw,value)||value.empty()){out.error=ManifestError::MissingPackage;return out;}
       out.package_name=value;have_package=true;
      }else if(element=="manifest"&&aname=="versionName"&&android_attribute){
       if(value_type==kString&&get_string(pool,raw,value))out.version_name=value;
      }else if(element=="manifest"&&aname=="versionCode"&&android_attribute){
       if(value_type!=kIntDec&&value_type!=kIntHex){out.error=ManifestError::UnsupportedValue;return out;}out.version_code=data;out.has_version_code=true;
      }else if(element=="uses-sdk"&&aname=="minSdkVersion"&&android_attribute){
       if(value_type!=kIntDec&&value_type!=kIntHex){out.error=ManifestError::UnsupportedValue;return out;}out.min_sdk=data;out.has_min_sdk=true;
      }else if(element=="uses-sdk"&&aname=="targetSdkVersion"&&android_attribute){
       if(value_type!=kIntDec&&value_type!=kIntHex){out.error=ManifestError::UnsupportedValue;return out;}out.target_sdk=data;out.has_target_sdk=true;
      }
     }
    }
    stack.push_back(element);
   }else if(type==kEndElement){
    if(!have_pool||hs<16||sz<24||stack.empty()){out.error=ManifestError::InvalidElement;return out;}
    std::string ended;if(!get_string(pool,u32(b,p+20),ended)||ended!=stack.back()){out.error=ManifestError::InvalidElement;return out;}
    stack.pop_back();
   }
   p+=sz;
  }
  if(!have_pool){out.error=ManifestError::MissingStringPool;return out;}
  if(!stack.empty()||!have_root||!have_package){out.error=ManifestError::MissingPackage;return out;}
  out.error=ManifestError::Ok;return out;
 }catch(...){out.error=ManifestError::InvalidString;return out;}
}
AndroidManifestInfo parse_apk_manifest(std::span<const std::uint8_t> apk,
                                             const SignatureVerifier& verifier) noexcept {
 if (!verifier) return AndroidManifestInfo{ManifestError::SignatureNotVerified};
 try {
  const auto inspection = inspect_apk(apk, verifier);
  if (inspection.error == ApkError::SignatureRejected ||
      inspection.error == ApkError::SignatureVerifierUnavailable ||
      !inspection.signature_verified)
   return AndroidManifestInfo{ManifestError::SignatureNotVerified};
  if (!inspection) return AndroidManifestInfo{ManifestError::ArchiveEntryFailure};
  for (const auto& entry : inspection.entries) {
   if (entry.name != "AndroidManifest.xml") continue;
   std::vector<std::uint8_t> bytes;
   if (extract_apk_entry(apk, entry, bytes) != ApkError::Ok)
    return AndroidManifestInfo{ManifestError::ArchiveEntryFailure};
   return parse_binary_android_manifest(bytes);
  }
  return AndroidManifestInfo{ManifestError::ArchiveEntryFailure};
 } catch (...) {
  return AndroidManifestInfo{ManifestError::ArchiveEntryFailure};
 }
}
const char* manifest_error_name(ManifestError e) noexcept{
 switch(e){case ManifestError::Ok:return "ok";case ManifestError::TooSmall:return "too_small";case ManifestError::InvalidHeader:return "invalid_header";case ManifestError::InvalidChunk:return "invalid_chunk";case ManifestError::MissingStringPool:return "missing_string_pool";case ManifestError::InvalidStringPool:return "invalid_string_pool";case ManifestError::InvalidString:return "invalid_string";case ManifestError::InvalidElement:return "invalid_element";case ManifestError::MissingPackage:return "missing_package";case ManifestError::DuplicateAttribute:return "duplicate_attribute";case ManifestError::UnsupportedValue:return "unsupported_value";case ManifestError::SignatureNotVerified:return "signature_not_verified";case ManifestError::ArchiveEntryFailure:return "archive_entry_failure";}return "unknown";
}
}
