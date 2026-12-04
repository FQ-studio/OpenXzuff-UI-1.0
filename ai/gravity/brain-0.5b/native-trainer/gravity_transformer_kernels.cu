#include <cuda_runtime.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#define CUDA_CHECK(call) do { cudaError_t e=(call); if(e!=cudaSuccess){ \
  std::fprintf(stderr,"CUDA error %s:%d: %s\n",__FILE__,__LINE__,cudaGetErrorString(e)); \
  return 2; } } while(0)

__global__ void gqa_causal_forward(const float* q,const float* k,const float* v,
                                  float* out,int q_heads,int kv_heads,
                                  int seq,int dim,float inv_sqrt_dim) {
  int d=blockIdx.x;
  int t=blockIdx.y;
  int h=blockIdx.z;
  if(d>=dim || t>=seq || h>=q_heads || threadIdx.x!=0) return;
  const int group=q_heads/kv_heads;
  const int kh=h/group;
  float max_score=-1.0e30f;
  for(int s=0;s<=t;s++) {
    float score=0.0f;
    for(int j=0;j<dim;j++)
      score += q[(h*seq+t)*dim+j]*k[(kh*seq+s)*dim+j];
    score*=inv_sqrt_dim;
    max_score=fmaxf(max_score,score);
  }
  float denom=0.0f, numer=0.0f;
  for(int s=0;s<=t;s++) {
    float score=0.0f;
    for(int j=0;j<dim;j++)
      score += q[(h*seq+t)*dim+j]*k[(kh*seq+s)*dim+j];
    float weight=expf(score*inv_sqrt_dim-max_score);
    denom+=weight;
    numer+=weight*v[(kh*seq+s)*dim+d];
  }
  out[(h*seq+t)*dim+d]=numer/denom;
}

__global__ void swiglu_forward(const float* gate,const float* up,float* out,int n) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  if(i<n) {
    float x=gate[i];
    float silu=x/(1.0f+expf(-x));
    out[i]=silu*up[i];
  }
}

static bool close_enough(float a,float b,float tol=2.0e-4f) {
  return std::fabs(a-b)<=tol*(1.0f+std::fabs(b));
}

static void cpu_gqa(const std::vector<float>& q,const std::vector<float>& k,
                    const std::vector<float>& v,std::vector<float>& out,
                    int qh,int kvh,int seq,int dim) {
  const float scale=1.0f/std::sqrt((float)dim);
  for(int h=0;h<qh;h++) for(int t=0;t<seq;t++) for(int d=0;d<dim;d++) {
    int kh=h/(qh/kvh);
    std::vector<float> scores(t+1);
    float mx=-1.0e30f;
    for(int s=0;s<=t;s++) {
      float z=0;
      for(int j=0;j<dim;j++) z+=q[(h*seq+t)*dim+j]*k[(kh*seq+s)*dim+j];
      scores[s]=z*scale; mx=std::max(mx,scores[s]);
    }
    float den=0,num=0;
    for(int s=0;s<=t;s++) {
      float w=std::exp(scores[s]-mx); den+=w; num+=w*v[(kh*seq+s)*dim+d];
    }
    out[(h*seq+t)*dim+d]=num/den;
  }
}

int main() {
  constexpr int qh=4, kvh=2, seq=3, dim=4;
  constexpr int qn=qh*seq*dim, kvn=kvh*seq*dim;
  std::vector<float> hq(qn), hk(kvn), hv(kvn);
  for(int i=0;i<qn;i++) hq[i]=0.03f*(i+1)-0.2f;
  for(int i=0;i<kvn;i++) { hk[i]=0.02f*(i+2)-0.1f; hv[i]=0.05f*(i%7)-0.12f; }
  std::vector<float> href(qn), hgot(qn);
  cpu_gqa(hq,hk,hv,href,qh,kvh,seq,dim);
  float *q=nullptr,*k=nullptr,*v=nullptr,*out=nullptr;
  CUDA_CHECK(cudaMalloc(&q,qn*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&k,kvn*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&v,kvn*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&out,qn*sizeof(float)));
  CUDA_CHECK(cudaMemcpy(q,hq.data(),qn*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(k,hk.data(),kvn*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(v,hv.data(),kvn*sizeof(float),cudaMemcpyHostToDevice));
  dim3 grid(dim,seq,qh);
  gqa_causal_forward<<<grid,1>>>(q,k,v,out,qh,kvh,seq,dim,1.0f/std::sqrt((float)dim));
  CUDA_CHECK(cudaGetLastError());
  CUDA_CHECK(cudaDeviceSynchronize());
  CUDA_CHECK(cudaMemcpy(hgot.data(),out,qn*sizeof(float),cudaMemcpyDeviceToHost));
  for(int i=0;i<qn;i++) if(!close_enough(hgot[i],href[i])) {
    std::fprintf(stderr,"GQA mismatch at %d: gpu=%f cpu=%f\n",i,hgot[i],href[i]); return 3;
  }
  std::printf("GQA_CAUSAL_FORWARD=PASS\n");

  constexpr int n=16;
  std::vector<float> hg(n),hu(n),hs(n);
  for(int i=0;i<n;i++) { hg[i]=0.1f*(i-7); hu[i]=0.2f*(i+1); }
  float *gate=nullptr,*up=nullptr,*sw=nullptr;
  CUDA_CHECK(cudaMalloc(&gate,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&up,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&sw,n*sizeof(float)));
  CUDA_CHECK(cudaMemcpy(gate,hg.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(up,hu.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  swiglu_forward<<<1,128>>>(gate,up,sw,n);
  CUDA_CHECK(cudaGetLastError());
  CUDA_CHECK(cudaDeviceSynchronize());
  CUDA_CHECK(cudaMemcpy(hs.data(),sw,n*sizeof(float),cudaMemcpyDeviceToHost));
  for(int i=0;i<n;i++) {
    float expected=(hg[i]/(1.0f+std::exp(-hg[i])))*hu[i];
    if(!close_enough(hs[i],expected)) {
      std::fprintf(stderr,"SwiGLU mismatch at %d: gpu=%f cpu=%f\n",i,hs[i],expected); return 4;
    }
  }
  std::printf("SWIGLU_FORWARD=PASS\n");
  std::printf("GRAVITY_TRANSFORMER_KERNELS=PASS\n");
  cudaFree(q); cudaFree(k); cudaFree(v); cudaFree(out);
  cudaFree(gate); cudaFree(up); cudaFree(sw);
  return 0;
}
