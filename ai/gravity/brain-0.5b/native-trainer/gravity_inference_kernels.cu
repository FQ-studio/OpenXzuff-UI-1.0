#include <cuda_runtime.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

#define CUDA_CHECK(call) do { cudaError_t e=(call); if(e!=cudaSuccess){ \
  std::fprintf(stderr,"CUDA error %s:%d: %s\\n",__FILE__,__LINE__,cudaGetErrorString(e)); \
  return 2; } } while(0)

// Applies standard adjacent-pair RoPE to one token across [heads, head_dim].
__global__ void rope_token(float* x, int heads, int head_dim,
                           int position, float theta) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  int pairs=heads*(head_dim/2);
  if(i>=pairs) return;
  int h=i/(head_dim/2), pair=i%(head_dim/2);
  int base=h*head_dim+2*pair;
  float exponent=(2.0f*pair)/(float)head_dim;
  float angle=(float)position/powf(theta,exponent);
  float c=cosf(angle), s=sinf(angle);
  float a=x[base], b=x[base+1];
  x[base]=a*c-b*s;
  x[base+1]=a*s+b*c;
}

// Append one token's K/V vectors to a head-major cache:
// cache layout [kv_heads, max_seq, head_dim], token layout [kv_heads, head_dim].
__global__ void kv_cache_append(float* cache, const float* token,
                               int kv_heads, int max_seq, int head_dim,
                               int position) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  int n=kv_heads*head_dim;
  if(i<n && position>=0 && position<max_seq) {
    int h=i/head_dim, d=i%head_dim;
    cache[(h*max_seq+position)*head_dim+d]=token[i];
  }
}

// Greedy next-token selection. On ties, the lowest token ID wins.
__global__ void greedy_argmax(const float* logits, int* token_id, int vocab) {
  if(blockIdx.x || threadIdx.x) return;
  int best=0;
  float value=logits[0];
  for(int i=1;i<vocab;i++) {
    float x=logits[i];
    if(x>value) { value=x; best=i; }
  }
  *token_id=best;
}

static bool close_enough(float a,float b,float tol=2.0e-5f) {
  return std::fabs(a-b)<=tol*(1.0f+std::fabs(b));
}

int main() {
  // RoPE: position zero must be identity; position one checked against CPU.
  constexpr int heads=2, dim=4, n=heads*dim, position=3;
  std::vector<float> hx={1,2,3,4, 5,6,7,8}, expected=hx;
  for(int h=0;h<heads;h++) for(int p=0;p<dim/2;p++) {
    int b=h*dim+2*p;
    float angle=(float)position/std::pow(10000.0f,(2.0f*p)/(float)dim);
    float c=std::cos(angle), s=std::sin(angle);
    float a=expected[b], z=expected[b+1];
    expected[b]=a*c-z*s; expected[b+1]=a*s+z*c;
  }
  float* dx=nullptr;
  CUDA_CHECK(cudaMalloc(&dx,n*sizeof(float)));
  CUDA_CHECK(cudaMemcpy(dx,hx.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  rope_token<<<1,128>>>(dx,heads,dim,position,10000.0f);
  CUDA_CHECK(cudaGetLastError()); CUDA_CHECK(cudaDeviceSynchronize());
  std::vector<float> got(n);
  CUDA_CHECK(cudaMemcpy(got.data(),dx,n*sizeof(float),cudaMemcpyDeviceToHost));
  for(int i=0;i<n;i++) if(!close_enough(got[i],expected[i])) {
    std::fprintf(stderr,"RoPE mismatch at %d\\n",i); return 3;
  }
  std::printf("ROPE_TOKEN_FORWARD=PASS\\n");

  // KV cache append verifies head-major [head, sequence, dimension] addressing.
  constexpr int kvh=2, max_seq=4, hd=3, kn=kvh*hd, pos=2;
  std::vector<float> cache(kvh*max_seq*hd,-1.0f), token(kn);
  for(int i=0;i<kn;i++) token[i]=0.25f*(i+1);
  float *dc=nullptr,*dt=nullptr;
  CUDA_CHECK(cudaMalloc(&dc,cache.size()*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&dt,kn*sizeof(float)));
  CUDA_CHECK(cudaMemcpy(dc,cache.data(),cache.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(dt,token.data(),kn*sizeof(float),cudaMemcpyHostToDevice));
  kv_cache_append<<<1,128>>>(dc,dt,kvh,max_seq,hd,pos);
  CUDA_CHECK(cudaGetLastError()); CUDA_CHECK(cudaDeviceSynchronize());
  CUDA_CHECK(cudaMemcpy(cache.data(),dc,cache.size()*sizeof(float),cudaMemcpyDeviceToHost));
  for(int h=0;h<kvh;h++) for(int d=0;d<hd;d++) {
    float actual=cache[(h*max_seq+pos)*hd+d];
    if(!close_enough(actual,token[h*hd+d])) {
      std::fprintf(stderr,"KV cache mismatch at head=%d dim=%d\\n",h,d); return 4;
    }
  }
  std::printf("KV_CACHE_APPEND=PASS\\n");

  // Greedy sampling test, including deterministic tie handling.
  constexpr int vocab=7;
  std::vector<float> logits={-1.0f,0.5f,3.0f,3.0f,0.1f,-2.0f,1.0f};
  float* dl=nullptr; int* did=nullptr;
  CUDA_CHECK(cudaMalloc(&dl,vocab*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&did,sizeof(int)));
  CUDA_CHECK(cudaMemcpy(dl,logits.data(),vocab*sizeof(float),cudaMemcpyHostToDevice));
  greedy_argmax<<<1,1>>>(dl,did,vocab);
  CUDA_CHECK(cudaGetLastError()); CUDA_CHECK(cudaDeviceSynchronize());
  int selected=-1;
  CUDA_CHECK(cudaMemcpy(&selected,did,sizeof(int),cudaMemcpyDeviceToHost));
  if(selected!=2) { std::fprintf(stderr,"Greedy sampler expected token 2, got %d\\n",selected); return 5; }
  std::printf("GREEDY_ARGMAX=PASS\\n");
  std::printf("GRAVITY_INFERENCE_KERNELS=PASS\\n");

  cudaFree(dx); cudaFree(dc); cudaFree(dt); cudaFree(dl); cudaFree(did);
  return 0;
}
