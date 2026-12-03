#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
static void req(bool x,const char*m){if(!x)throw std::runtime_error(m);}
class MemoryArena{
 std::vector<std::byte> storage_;std::size_t cursor_=0,peak_=0;
public:
 explicit MemoryArena(std::size_t capacity):storage_(capacity){}
 void* allocate(std::size_t bytes,std::size_t alignment=alignof(std::max_align_t)){
  req(alignment&&((alignment&(alignment-1))==0),"alignment must be power of two");
  std::size_t aligned=(cursor_+alignment-1)&~(alignment-1);
  req(aligned<=storage_.size()&&bytes<=storage_.size()-aligned,"arena out of memory");
  cursor_=aligned+bytes;peak_=std::max(peak_,cursor_);return storage_.data()+aligned;
 }
 std::size_t mark()const{return cursor_;}
 void rewind(std::size_t mark){req(mark<=cursor_,"invalid arena mark");cursor_=mark;}
 void reset(){cursor_=0;}
 std::size_t used()const{return cursor_;}
 std::size_t peak()const{return peak_;}
 std::size_t capacity()const{return storage_.size();}
};
static std::uint16_t to_bf16(float x){
 std::uint32_t u=std::bit_cast<std::uint32_t>(x);
 if((u&0x7f800000u)==0x7f800000u&&(u&0x007fffffu))return static_cast<std::uint16_t>((u>>16)|0x0040u);
 u+=0x7fffu+((u>>16)&1u);
 return static_cast<std::uint16_t>(u>>16);
}
static float from_bf16(std::uint16_t x){return std::bit_cast<float>(static_cast<std::uint32_t>(x)<<16);}
struct Matrix{std::size_t r,c;std::vector<float>x;Matrix(std::size_t R,std::size_t C):r(R),c(C),x(R*C){}float&at(std::size_t i,std::size_t j){return x[i*c+j];}float at(std::size_t i,std::size_t j)const{return x[i*c+j];}};
static Matrix bf16_matmul_fp32(const Matrix&a,const Matrix&b){
 req(a.c==b.r,"matmul shape mismatch");Matrix y(a.r,b.c);
 for(std::size_t i=0;i<a.r;++i)for(std::size_t k=0;k<a.c;++k){float av=from_bf16(to_bf16(a.at(i,k)));for(std::size_t j=0;j<b.c;++j){float bv=from_bf16(to_bf16(b.at(k,j)));y.at(i,j)+=av*bv;}}
 return y;
}
static Matrix fp32_matmul(const Matrix&a,const Matrix&b){
 req(a.c==b.r,"matmul shape mismatch");Matrix y(a.r,b.c);
 for(std::size_t i=0;i<a.r;++i)for(std::size_t k=0;k<a.c;++k)for(std::size_t j=0;j<b.c;++j)y.at(i,j)+=a.at(i,k)*b.at(k,j);
 return y;
}
static void accumulate_gradient(std::vector<float>&acc,const std::vector<float>&g){req(acc.size()==g.size(),"gradient shape mismatch");for(std::size_t i=0;i<acc.size();++i)acc[i]+=g[i];}
int main(){try{
 MemoryArena arena(4096);auto* a=static_cast<float*>(arena.allocate(64*sizeof(float),alignof(float)));for(int i=0;i<64;++i)a[i]=float(i)*.25f;auto mark=arena.mark();auto*tmp=static_cast<float*>(arena.allocate(128*sizeof(float),alignof(float)));tmp[0]=3.5f;req(a[12]==3.0f&&tmp[0]==3.5f,"arena allocation content");arena.rewind(mark);req(arena.used()==mark,"arena rewind");req(arena.peak()>=mark+128*sizeof(float),"arena peak accounting");
 float v=1.234567f;float restored=from_bf16(to_bf16(v));req(std::abs(restored-v)<.004f,"BF16 roundtrip tolerance");req(std::isinf(from_bf16(to_bf16(std::numeric_limits<float>::infinity()))),"BF16 infinity");req(std::isnan(from_bf16(to_bf16(std::numeric_limits<float>::quiet_NaN()))),"BF16 NaN");
 Matrix x(2,3),w(3,2);for(std::size_t i=0;i<x.x.size();++i)x.x[i]=.13f*std::sin(float(i+1));for(std::size_t i=0;i<w.x.size();++i)w.x[i]=.17f*std::cos(float(i+2));auto mixed=bf16_matmul_fp32(x,w),full=fp32_matmul(x,w);float maxerr=0;for(std::size_t i=0;i<full.x.size();++i)maxerr=std::max(maxerr,std::abs(mixed.x[i]-full.x[i]));req(maxerr<.003f,"mixed precision error bound");
 std::vector<float>grad(4),g1={1,2,3,4},g2={.5f,.25f,.125f,.0625f};accumulate_gradient(grad,g1);accumulate_gradient(grad,g2);req(std::abs(grad[0]-1.5f)<1e-6f&&std::abs(grad[3]-4.0625f)<1e-6f,"FP32 gradient accumulation");
 std::cout<<"memory_arena_allocate=PASS rewind=PASS peak_tracking=PASS\nBF16_round_to_nearest_even=PASS special_values=PASS\nBF16_input_FP32_accumulation=PASS max_abs_error="<<maxerr<<"\nFP32_gradient_accumulation=PASS\narena_peak_bytes="<<arena.peak()<<" capacity_bytes="<<arena.capacity()<<"\n";return 0;
 }catch(const std::exception&e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}}
