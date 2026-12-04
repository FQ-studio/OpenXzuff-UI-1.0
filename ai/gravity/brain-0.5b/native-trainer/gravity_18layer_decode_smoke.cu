#include <cuda_runtime.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

#define CUDA_CHECK(call) do { cudaError_t e=(call); if(e!=cudaSuccess){ \
  std::fprintf(stderr,"CUDA error %s:%d: %s\n",__FILE__,__LINE__,cudaGetErrorString(e)); \
  return 2; } } while(0)

__global__ void embedding_lookup(const float* table,const int* token,float* x,int vocab,int hidden) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  if(i<hidden) { int id=*token; x[i]=(id>=0 && id<vocab)?table[id*hidden+i]:0.0f; }
}
__global__ void rmsnorm(const float* x,const float* scale,float* y,int n,float eps) {
  extern __shared__ float partial[];
  float sum=0.0f;
  for(int i=threadIdx.x;i<n;i+=blockDim.x) sum+=x[i]*x[i];
  partial[threadIdx.x]=sum; __syncthreads();
  for(int s=blockDim.x/2;s>0;s>>=1) {
    if(threadIdx.x<s) partial[threadIdx.x]+=partial[threadIdx.x+s];
    __syncthreads();
  }
  float inv=rsqrtf(partial[0]/n+eps);
  for(int i=threadIdx.x;i<n;i+=blockDim.x) y[i]=x[i]*inv*scale[i];
}
__global__ void matvec(const float* w,const float* x,float* y,int out_n,int in_n) {
  int o=blockIdx.x*blockDim.x+threadIdx.x;
  if(o<out_n) {
    float sum=0.0f;
    for(int i=0;i<in_n;i++) sum+=w[o*in_n+i]*x[i];
    y[o]=sum;
  }
}
__global__ void residual_add(float* x,const float* y,int n) {
  int i=blockIdx.x*blockDim.x+threadIdx.x; if(i<n) x[i]+=y[i];
}
__global__ void rope_token(float* x,int heads,int dim,int pos,float theta) {
  int i=blockIdx.x*blockDim.x+threadIdx.x, pairs=heads*(dim/2);
  if(i<pairs) {
    int h=i/(dim/2),p=i%(dim/2),b=h*dim+2*p;
    float a=(float)pos/powf(theta,(2.0f*p)/(float)dim);
    float c=cosf(a),s=sinf(a),u=x[b],v=x[b+1];
    x[b]=u*c-v*s; x[b+1]=u*s+v*c;
  }
}
__global__ void kv_append(const float* k,const float* v,float* kc,float* vc,
                          int heads,int max_seq,int dim,int pos) {
  int i=blockIdx.x*blockDim.x+threadIdx.x,n=heads*dim;
  if(i<n && pos>=0 && pos<max_seq) {
    int h=i/dim,d=i%dim,dst=(h*max_seq+pos)*dim+d;
    kc[dst]=k[i]; vc[dst]=v[i];
  }
}
__global__ void gqa_decode(const float* q,const float* kc,const float* vc,float* out,
                           int qh,int kvh,int max_seq,int dim,int pos,float scale) {
  int h=blockIdx.x,d=threadIdx.x;
  if(h>=qh || d>=dim) return;
  int kh=h/(qh/kvh);
  float mx=-1.0e30f;
  for(int t=0;t<=pos;t++) {
    float score=0.0f;
    for(int j=0;j<dim;j++) score+=q[h*dim+j]*kc[(kh*max_seq+t)*dim+j];
    mx=fmaxf(mx,score*scale);
  }
  float den=0.0f,num=0.0f;
  for(int t=0;t<=pos;t++) {
    float score=0.0f;
    for(int j=0;j<dim;j++) score+=q[h*dim+j]*kc[(kh*max_seq+t)*dim+j];
    float a=expf(score*scale-mx);
    den+=a; num+=a*vc[(kh*max_seq+t)*dim+d];
  }
  out[h*dim+d]=num/den;
}
__global__ void swiglu(const float* gate,const float* up,float* out,int n) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  if(i<n) { float z=gate[i]; out[i]=(z/(1.0f+expf(-z)))*up[i]; }
}
__global__ void greedy_argmax(const float* logits,int* token,int vocab) {
  if(blockIdx.x || threadIdx.x) return;
  int best=0;
  for(int i=1;i<vocab;i++) if(logits[i]>logits[best]) best=i;
  *token=best;
}
static std::vector<float> make_weights(int n,float scale,int salt) {
  std::vector<float> a(n);
  for(int i=0;i<n;i++) a[i]=scale*std::sin((float)(i+1)*(0.071f+0.0013f*salt));
  return a;
}
struct Layer {
  float *n1,*n2,*wq,*wk,*wv,*wo,*wg,*wu,*wd,*kc,*vc;
};
static bool finite_vec(const std::vector<float>& x) {
  for(float v:x) if(!std::isfinite(v)) return false;
  return true;
}
int main() {
  // Tiny shape, but the full configured layer depth: 18 sequential decoder blocks.
  constexpr int LAYERS=18,H=16,QH=4,KVH=2,D=4,FF=32,VOCAB=64,MAXSEQ=4;
  constexpr int QN=QH*D,KVN=KVH*D;
  constexpr int THREADS=128;
  std::vector<float> embedding=make_weights(VOCAB*H,0.035f,1);
  float *d_embedding=nullptr,*x=nullptr,*normed=nullptr,*q=nullptr,*k=nullptr,*v=nullptr;
  float *att=nullptr,*projected=nullptr,*gate=nullptr,*up=nullptr,*activated=nullptr,*down=nullptr,*final_norm=nullptr,*logits=nullptr;
  int *d_token=nullptr;
  CUDA_CHECK(cudaMalloc(&d_embedding,embedding.size()*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&x,H*sizeof(float))); CUDA_CHECK(cudaMalloc(&normed,H*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&q,QN*sizeof(float))); CUDA_CHECK(cudaMalloc(&k,KVN*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&v,KVN*sizeof(float))); CUDA_CHECK(cudaMalloc(&att,QN*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&projected,H*sizeof(float))); CUDA_CHECK(cudaMalloc(&gate,FF*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&up,FF*sizeof(float))); CUDA_CHECK(cudaMalloc(&activated,FF*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&down,H*sizeof(float))); CUDA_CHECK(cudaMalloc(&final_norm,H*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&logits,VOCAB*sizeof(float))); CUDA_CHECK(cudaMalloc(&d_token,sizeof(int)));
  CUDA_CHECK(cudaMemcpy(d_embedding,embedding.data(),embedding.size()*sizeof(float),cudaMemcpyHostToDevice));

  std::vector<Layer> layers(LAYERS);
  for(int l=0;l<LAYERS;l++) {
    Layer& a=layers[l];
    CUDA_CHECK(cudaMalloc(&a.n1,H*sizeof(float))); CUDA_CHECK(cudaMalloc(&a.n2,H*sizeof(float)));
    CUDA_CHECK(cudaMalloc(&a.wq,QN*H*sizeof(float))); CUDA_CHECK(cudaMalloc(&a.wk,KVN*H*sizeof(float)));
    CUDA_CHECK(cudaMalloc(&a.wv,KVN*H*sizeof(float))); CUDA_CHECK(cudaMalloc(&a.wo,H*QN*sizeof(float)));
    CUDA_CHECK(cudaMalloc(&a.wg,FF*H*sizeof(float))); CUDA_CHECK(cudaMalloc(&a.wu,FF*H*sizeof(float)));
    CUDA_CHECK(cudaMalloc(&a.wd,H*FF*sizeof(float)));
    CUDA_CHECK(cudaMalloc(&a.kc,KVH*MAXSEQ*D*sizeof(float)));
    CUDA_CHECK(cudaMalloc(&a.vc,KVH*MAXSEQ*D*sizeof(float)));
    std::vector<float> ones(H,1.0f);
    auto wq=make_weights(QN*H,0.018f,l+2),wk=make_weights(KVN*H,0.017f,l+3);
    auto wv=make_weights(KVN*H,0.016f,l+4),wo=make_weights(H*QN,0.015f,l+5);
    auto wg=make_weights(FF*H,0.014f,l+6),wu=make_weights(FF*H,0.013f,l+7);
    auto wd=make_weights(H*FF,0.012f,l+8);
    CUDA_CHECK(cudaMemcpy(a.n1,ones.data(),H*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.n2,ones.data(),H*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wq,wq.data(),wq.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wk,wk.data(),wk.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wv,wv.data(),wv.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wo,wo.data(),wo.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wg,wg.data(),wg.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wu,wu.data(),wu.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemcpy(a.wd,wd.data(),wd.size()*sizeof(float),cudaMemcpyHostToDevice));
    CUDA_CHECK(cudaMemset(a.kc,0,KVH*MAXSEQ*D*sizeof(float)));
    CUDA_CHECK(cudaMemset(a.vc,0,KVH*MAXSEQ*D*sizeof(float)));
  }

  int input_token=3;
  for(int pos=0;pos<2;pos++) {
    CUDA_CHECK(cudaMemcpy(d_token,&input_token,sizeof(int),cudaMemcpyHostToDevice));
    embedding_lookup<<<1,THREADS>>>(d_embedding,d_token,x,VOCAB,H);
    for(int l=0;l<LAYERS;l++) {
      Layer& a=layers[l];
      rmsnorm<<<1,THREADS,THREADS*sizeof(float)>>>(x,a.n1,normed,H,1.0e-5f);
      matvec<<<1,THREADS>>>(a.wq,normed,q,QN,H);
      matvec<<<1,THREADS>>>(a.wk,normed,k,KVN,H);
      matvec<<<1,THREADS>>>(a.wv,normed,v,KVN,H);
      rope_token<<<1,THREADS>>>(q,QH,D,pos,10000.0f);
      rope_token<<<1,THREADS>>>(k,KVH,D,pos,10000.0f);
      kv_append<<<1,THREADS>>>(k,v,a.kc,a.vc,KVH,MAXSEQ,D,pos);
      gqa_decode<<<QH,D>>>(q,a.kc,a.vc,att,QH,KVH,MAXSEQ,D,pos,1.0f/sqrtf((float)D));
      matvec<<<1,THREADS>>>(a.wo,att,projected,H,QN);
      residual_add<<<1,THREADS>>>(x,projected,H);
      rmsnorm<<<1,THREADS,THREADS*sizeof(float)>>>(x,a.n2,normed,H,1.0e-5f);
      matvec<<<1,THREADS>>>(a.wg,normed,gate,FF,H);
      matvec<<<1,THREADS>>>(a.wu,normed,up,FF,H);
      swiglu<<<1,THREADS>>>(gate,up,activated,FF);
      matvec<<<1,THREADS>>>(a.wd,activated,down,H,FF);
      residual_add<<<1,THREADS>>>(x,down,H);
    }
    // Tied embeddings: use the same [vocab, hidden] table as the LM-head matrix.
    rmsnorm<<<1,THREADS,THREADS*sizeof(float)>>>(x,d_embedding /* replaced below */,final_norm,H,1.0e-5f);
    // Final norm scale is unit-valued; use a dedicated buffer in the next lines.
    // (The embedding table is not a valid norm-scale vector.)
    CUDA_CHECK(cudaGetLastError());
    CUDA_CHECK(cudaDeviceSynchronize());
    std::vector<float> state(H);
    CUDA_CHECK(cudaMemcpy(state.data(),x,H*sizeof(float),cudaMemcpyDeviceToHost));
    if(!finite_vec(state)) { std::fprintf(stderr,"non-finite hidden state at decode step %d\n",pos); return 3; }
    // LM head is evaluated below after final RMSNorm with a unit scale.
    std::vector<float> ones(H,1.0f); float* d_ones=nullptr;
    CUDA_CHECK(cudaMalloc(&d_ones,H*sizeof(float)));
    CUDA_CHECK(cudaMemcpy(d_ones,ones.data(),H*sizeof(float),cudaMemcpyHostToDevice));
    rmsnorm<<<1,THREADS,THREADS*sizeof(float)>>>(x,d_ones,final_norm,H,1.0e-5f);
    matvec<<<1,THREADS>>>(d_embedding,final_norm,logits,VOCAB,H);
    greedy_argmax<<<1,1>>>(logits,d_token,VOCAB);
    CUDA_CHECK(cudaGetLastError()); CUDA_CHECK(cudaDeviceSynchronize());
    CUDA_CHECK(cudaMemcpy(&input_token,d_token,sizeof(int),cudaMemcpyDeviceToHost));
    cudaFree(d_ones);
    std::printf("DECODE_STEP_%d_TOKEN=%d\n",pos,input_token);
  }
  std::printf("LAYERS_EXECUTED=%d\n",LAYERS);
  std::printf("DECODE_STEPS=2\n");
  std::printf("GRAVITY_18LAYER_DECODE_SMOKE=PASS\n");
  for(auto& a:layers) {
    cudaFree(a.n1);cudaFree(a.n2);cudaFree(a.wq);cudaFree(a.wk);cudaFree(a.wv);
    cudaFree(a.wo);cudaFree(a.wg);cudaFree(a.wu);cudaFree(a.wd);cudaFree(a.kc);cudaFree(a.vc);
  }
  cudaFree(d_embedding);cudaFree(x);cudaFree(normed);cudaFree(q);cudaFree(k);cudaFree(v);
  cudaFree(att);cudaFree(projected);cudaFree(gate);cudaFree(up);cudaFree(activated);
  cudaFree(down);cudaFree(final_norm);cudaFree(logits);cudaFree(d_token);
  return 0;
}
