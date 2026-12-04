#include <cuda_runtime.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

#define CUDA_CHECK(call) do { cudaError_t e=(call); if(e!=cudaSuccess){ \
  std::fprintf(stderr,"CUDA error %s:%d: %s\n",__FILE__,__LINE__,cudaGetErrorString(e)); \
  return 2; } } while(0)

__global__ void rmsnorm_vec(const float* x,const float* scale,float* y,int n,float eps) {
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
    float s=0.0f;
    for(int i=0;i<in_n;i++) s+=w[o*in_n+i]*x[i];
    y[o]=s;
  }
}
__global__ void add_residual(float* x,const float* y,int n) {
  int i=blockIdx.x*blockDim.x+threadIdx.x; if(i<n) x[i]+=y[i];
}
__global__ void rope_heads(float* x,int heads,int dim,int pos,float theta) {
  int i=blockIdx.x*blockDim.x+threadIdx.x, pairs=heads*(dim/2);
  if(i<pairs) {
    int h=i/(dim/2), p=i%(dim/2), b=h*dim+2*p;
    float a=(float)pos/powf(theta,(2.0f*p)/(float)dim);
    float c=cosf(a),s=sinf(a),u=x[b],v=x[b+1];
    x[b]=u*c-v*s; x[b+1]=u*s+v*c;
  }
}
__global__ void append_kv(const float* k,const float* v,float* kc,float* vc,
                          int heads,int max_seq,int dim,int pos) {
  int i=blockIdx.x*blockDim.x+threadIdx.x,n=heads*dim;
  if(i<n && pos>=0 && pos<max_seq) {
    int h=i/dim,d=i%dim, dst=(h*max_seq+pos)*dim+d;
    kc[dst]=k[i]; vc[dst]=v[i];
  }
}
__global__ void gqa_decode_one(const float* q,const float* kc,const float* vc,
                               float* out,int qh,int kvh,int max_seq,int dim,
                               int pos,float inv_sqrt_dim) {
  int h=blockIdx.x, d=threadIdx.x;
  if(h>=qh || d>=dim) return;
  int kh=h/(qh/kvh);
  float mx=-1.0e30f;
  for(int t=0;t<=pos;t++) {
    float score=0.0f;
    for(int j=0;j<dim;j++) score+=q[h*dim+j]*kc[(kh*max_seq+t)*dim+j];
    mx=fmaxf(mx,score*inv_sqrt_dim);
  }
  float den=0.0f,num=0.0f;
  for(int t=0;t<=pos;t++) {
    float score=0.0f;
    for(int j=0;j<dim;j++) score+=q[h*dim+j]*kc[(kh*max_seq+t)*dim+j];
    float a=expf(score*inv_sqrt_dim-mx);
    den+=a; num+=a*vc[(kh*max_seq+t)*dim+d];
  }
  out[h*dim+d]=num/den;
}
__global__ void swiglu(const float* gate,const float* up,float* y,int n) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  if(i<n) { float x=gate[i]; y[i]=(x/(1.0f+expf(-x)))*up[i]; }
}
__global__ void argmax_logits(const float* x,int* result,int n) {
  if(blockIdx.x==0 && threadIdx.x==0) {
    int best=0; for(int i=1;i<n;i++) if(x[i]>x[best]) best=i;
    *result=best;
  }
}
static std::vector<float> make_weights(int n,float scale,int salt) {
  std::vector<float> a(n);
  for(int i=0;i<n;i++) a[i]=scale*std::sin((float)(i+1)*(0.17f+0.013f*salt));
  return a;
}
int main() {
  // Deliberately tiny dimensions: integration smoke test, not the 0.5B model.
  constexpr int H=8,QH=2,KVH=1,D=4,FF=16,VOCAB=11,MAXSEQ=4,POS=0;
  constexpr int QN=QH*D, KVN=KVH*D;
  std::vector<float> hx(H),scale1(H,1.0f),scale2(H,1.0f),hn(H);
  for(int i=0;i<H;i++) hx[i]=0.1f*(i+1)-0.25f;
  auto wq=make_weights(QN*H,0.07f,1), wk=make_weights(KVN*H,0.06f,2),
       wv=make_weights(KVN*H,0.05f,3), wo=make_weights(H*QN,0.04f,4),
       wg=make_weights(FF*H,0.03f,5), wu=make_weights(FF*H,0.025f,6),
       wd=make_weights(H*FF,0.02f,7), wl=make_weights(VOCAB*H,0.03f,8);
  float *x,*s1,*s2,*n1,*n2,*wq_d,*wk_d,*wv_d,*wo_d,*wg_d,*wu_d,*wd_d,*wl_d;
  float *q,*k,*v,*kc,*vc,*att,*proj,*gate,*up,*act,*down,*logits;
  int* selected;
  auto alloc=[&](float** p,size_t n){ return cudaMalloc((void**)p,n*sizeof(float)); };
  CUDA_CHECK(alloc(&x,H)); CUDA_CHECK(alloc(&s1,H)); CUDA_CHECK(alloc(&s2,H));
  CUDA_CHECK(alloc(&n1,H)); CUDA_CHECK(alloc(&n2,H));
  CUDA_CHECK(alloc(&wq_d,wq.size())); CUDA_CHECK(alloc(&wk_d,wk.size()));
  CUDA_CHECK(alloc(&wv_d,wv.size())); CUDA_CHECK(alloc(&wo_d,wo.size()));
  CUDA_CHECK(alloc(&wg_d,wg.size())); CUDA_CHECK(alloc(&wu_d,wu.size()));
  CUDA_CHECK(alloc(&wd_d,wd.size())); CUDA_CHECK(alloc(&wl_d,wl.size()));
  CUDA_CHECK(alloc(&q,QN)); CUDA_CHECK(alloc(&k,KVN)); CUDA_CHECK(alloc(&v,KVN));
  CUDA_CHECK(alloc(&kc,KVH*MAXSEQ*D)); CUDA_CHECK(alloc(&vc,KVH*MAXSEQ*D));
  CUDA_CHECK(alloc(&att,QN)); CUDA_CHECK(alloc(&proj,H));
  CUDA_CHECK(alloc(&gate,FF)); CUDA_CHECK(alloc(&up,FF)); CUDA_CHECK(alloc(&act,FF));
  CUDA_CHECK(alloc(&down,H)); CUDA_CHECK(alloc(&logits,VOCAB));
  CUDA_CHECK(cudaMalloc(&selected,sizeof(int)));
  CUDA_CHECK(cudaMemcpy(x,hx.data(),H*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(s1,scale1.data(),H*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(s2,scale2.data(),H*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wq_d,wq.data(),wq.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wk_d,wk.data(),wk.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wv_d,wv.data(),wv.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wo_d,wo.data(),wo.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wg_d,wg.data(),wg.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wu_d,wu.data(),wu.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wd_d,wd.data(),wd.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(wl_d,wl.data(),wl.size()*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemset(kc,0,KVH*MAXSEQ*D*sizeof(float)));
  CUDA_CHECK(cudaMemset(vc,0,KVH*MAXSEQ*D*sizeof(float)));

  rmsnorm_vec<<<1,128,128*sizeof(float)>>>(x,s1,n1,H,1e-5f);
  matvec<<<1,128>>>(wq_d,n1,q,QN,H); matvec<<<1,128>>>(wk_d,n1,k,KVN,H);
  matvec<<<1,128>>>(wv_d,n1,v,KVN,H);
  rope_heads<<<1,128>>>(q,QH,D,POS,10000.0f); rope_heads<<<1,128>>>(k,KVH,D,POS,10000.0f);
  append_kv<<<1,128>>>(k,v,kc,vc,KVH,MAXSEQ,D,POS);
  gqa_decode_one<<<QH,D>>>(q,kc,vc,att,QH,KVH,MAXSEQ,D,POS,1.0f/sqrtf((float)D));
  matvec<<<1,128>>>(wo_d,att,proj,H,QN); add_residual<<<1,128>>>(x,proj,H);
  rmsnorm_vec<<<1,128,128*sizeof(float)>>>(x,s2,n2,H,1e-5f);
  matvec<<<1,128>>>(wg_d,n2,gate,FF,H); matvec<<<1,128>>>(wu_d,n2,up,FF,H);
  swiglu<<<1,128>>>(gate,up,act,FF); matvec<<<1,128>>>(wd_d,act,down,H,FF);
  add_residual<<<1,128>>>(x,down,H);
  matvec<<<1,128>>>(wl_d,x,logits,VOCAB,H);
  argmax_logits<<<1,1>>>(logits,selected,VOCAB);
  CUDA_CHECK(cudaGetLastError()); CUDA_CHECK(cudaDeviceSynchronize());
  int token=-1; CUDA_CHECK(cudaMemcpy(&token,selected,sizeof(int),cudaMemcpyDeviceToHost));
  std::vector<float> out(H); CUDA_CHECK(cudaMemcpy(out.data(),x,H*sizeof(float),cudaMemcpyDeviceToHost));
  for(float z:out) if(!std::isfinite(z)) { std::fprintf(stderr,"non-finite block output\n"); return 3; }
  if(token<0 || token>=VOCAB) { std::fprintf(stderr,"invalid token id\n"); return 4; }
  std::printf("INFERENCE_BLOCK_FINITE=PASS\n");
  std::printf("INFERENCE_GREEDY_TOKEN=%d\n",token);
  std::printf("GRAVITY_ONE_BLOCK_INFERENCE_SMOKE=PASS\n");
  cudaFree(x);cudaFree(s1);cudaFree(s2);cudaFree(n1);cudaFree(n2);
  cudaFree(wq_d);cudaFree(wk_d);cudaFree(wv_d);cudaFree(wo_d);cudaFree(wg_d);cudaFree(wu_d);cudaFree(wd_d);cudaFree(wl_d);
  cudaFree(q);cudaFree(k);cudaFree(v);cudaFree(kc);cudaFree(vc);cudaFree(att);cudaFree(proj);
  cudaFree(gate);cudaFree(up);cudaFree(act);cudaFree(down);cudaFree(logits);cudaFree(selected);
  return 0;
}
