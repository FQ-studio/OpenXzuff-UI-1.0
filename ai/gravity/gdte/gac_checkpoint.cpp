#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
static void req(bool b,const char*m){if(!b)throw std::runtime_error(m);}
struct Checkpoint{std::uint64_t step=0;std::vector<float>weights,adam_m,adam_v;std::string dataset_manifest;};
static void put_u32(std::vector<std::uint8_t>&o,std::uint32_t v){for(int i=0;i<4;++i)o.push_back(std::uint8_t(v>>(8*i)));}
static void put_u64(std::vector<std::uint8_t>&o,std::uint64_t v){for(int i=0;i<8;++i)o.push_back(std::uint8_t(v>>(8*i)));}
static std::uint32_t get_u32(const std::vector<std::uint8_t>&b,std::size_t&p){req(p+4<=b.size(),"truncated u32");std::uint32_t v=0;for(int i=0;i<4;++i)v|=std::uint32_t(b[p++])<<(8*i);return v;}
static std::uint64_t get_u64(const std::vector<std::uint8_t>&b,std::size_t&p){req(p+8<=b.size(),"truncated u64");std::uint64_t v=0;for(int i=0;i<8;++i)v|=std::uint64_t(b[p++])<<(8*i);return v;}
static std::uint64_t hash64(const std::vector<std::uint8_t>&b,std::size_t n){std::uint64_t h=14695981039346656037ull;for(std::size_t i=0;i<n;++i){h^=b[i];h*=1099511628211ull;}return h;}
static void put_f32(std::vector<std::uint8_t>&o,float f){std::uint32_t u;static_assert(sizeof(float)==4);__builtin_memcpy(&u,&f,4);put_u32(o,u);}
static float get_f32(const std::vector<std::uint8_t>&b,std::size_t&p){auto u=get_u32(b,p);float f;__builtin_memcpy(&f,&u,4);req(std::isfinite(f),"non-finite checkpoint tensor");return f;}
static std::vector<std::uint8_t> encode(const Checkpoint&c){
 req(!c.weights.empty()&&c.weights.size()==c.adam_m.size()&&c.weights.size()==c.adam_v.size(),"optimizer tensor sizes mismatch");
 req(c.weights.size()<=10000000&&c.dataset_manifest.size()<=1048576,"checkpoint size limit");
 std::vector<std::uint8_t>o;const char magic[8]={'G','R','A','V','G','A','C','\0'};o.insert(o.end(),magic,magic+8);
 put_u32(o,1);put_u64(o,c.step);put_u32(o,static_cast<std::uint32_t>(c.weights.size()));put_u32(o,static_cast<std::uint32_t>(c.dataset_manifest.size()));
 for(float x:c.weights){req(std::isfinite(x),"non-finite weight");put_f32(o,x);}
 for(float x:c.adam_m){req(std::isfinite(x),"non-finite Adam m");put_f32(o,x);}
 for(float x:c.adam_v){req(std::isfinite(x),"non-finite Adam v");put_f32(o,x);}
 o.insert(o.end(),c.dataset_manifest.begin(),c.dataset_manifest.end());put_u64(o,hash64(o,o.size()));return o;
}
static Checkpoint decode(const std::vector<std::uint8_t>&b){
 req(b.size()>=36,"checkpoint too short");const char magic[8]={'G','R','A','V','G','A','C','\0'};for(int i=0;i<8;++i)req(b[i]==std::uint8_t(magic[i]),"invalid GAC magic");
 std::size_t p=8;auto version=get_u32(b,p);req(version==1,"unsupported GAC version");Checkpoint c;c.step=get_u64(b,p);auto n=get_u32(b,p),ml=get_u32(b,p);req(n>0&&n<=10000000&&ml<=1048576,"invalid checkpoint dimensions");
 const std::uint64_t expected=8+4+8+4+4+std::uint64_t(n)*12+ml+8;req(expected==b.size(),"checkpoint length mismatch");
 c.weights.reserve(n);c.adam_m.reserve(n);c.adam_v.reserve(n);for(std::uint32_t i=0;i<n;++i)c.weights.push_back(get_f32(b,p));for(std::uint32_t i=0;i<n;++i)c.adam_m.push_back(get_f32(b,p));for(std::uint32_t i=0;i<n;++i)c.adam_v.push_back(get_f32(b,p));
 c.dataset_manifest.assign(reinterpret_cast<const char*>(b.data()+p),ml);p+=ml;auto saved=get_u64(b,p);req(saved==hash64(b,b.size()-8),"GAC checksum mismatch");return c;
}
static void write_file(const std::string&path,const std::vector<std::uint8_t>&b){std::ofstream f(path,std::ios::binary|std::ios::trunc);req(bool(f),"cannot open GAC output");f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));req(bool(f),"GAC write failed");}
static std::vector<std::uint8_t> read_file(const std::string&path){std::ifstream f(path,std::ios::binary);req(bool(f),"cannot open GAC input");return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),{});}
int main(){try{
 Checkpoint c;c.step=120;c.weights={.1f,-.2f,.3f,.4f};c.adam_m={.01f,.02f,.03f,.04f};c.adam_v={.001f,.002f,.003f,.004f};c.dataset_manifest="dataset=synthetic-smoke;tokenizer=none;split=validation";
 auto bytes=encode(c);write_file("gravity-smoke.gac",bytes);auto loaded=decode(read_file("gravity-smoke.gac"));
 req(loaded.step==c.step&&loaded.weights==c.weights&&loaded.adam_m==c.adam_m&&loaded.adam_v==c.adam_v&&loaded.dataset_manifest==c.dataset_manifest,"GAC roundtrip mismatch");
 auto damaged=bytes;damaged[24]^=0x01;bool rejected=false;try{(void)decode(damaged);}catch(const std::exception&){rejected=true;}req(rejected,"corrupt checkpoint was accepted");
 auto truncated=bytes;truncated.pop_back();rejected=false;try{(void)decode(truncated);}catch(const std::exception&){rejected=true;}req(rejected,"truncated checkpoint was accepted");
 std::cout<<"GAC_magic_version=PASS weights=PASS AdamW_moments=PASS step=PASS manifest=PASS\nGAC_binary_roundtrip=PASS checksum_corruption_rejection=PASS truncated_file_rejection=PASS\ncheckpoint_bytes="<<bytes.size()<<" parameters="<<loaded.weights.size()<<" step="<<loaded.step<<"\n";
 }catch(const std::exception&e){std::cerr<<"GAC TEST FAILED: "<<e.what()<<"\n";return 1;}return 0;}
