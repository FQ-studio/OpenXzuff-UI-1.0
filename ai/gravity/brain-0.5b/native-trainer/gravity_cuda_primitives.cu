#include <cuda_runtime.h>
#include <cmath>
#include <cstdio>
#include <vector>

#define CUDA_CHECK(call) do { cudaError_t e=(call); if(e!=cudaSuccess){ \
  std::fprintf(stderr,"CUDA error %s:%d: %s\n",__FILE__,__LINE__,cudaGetErrorString(e)); \
  return 2; } } while(0)

__global__ void rmsnorm_forward(const float* x,const float* scale,float* y,
                                int rows,int cols,float eps) {
  int row=blockIdx.x;
  if(row>=rows) return;
  extern __shared__ float sums[];
  float local=0.0f;
  for(int c=threadIdx.x;c<cols;c+=blockDim.x) {
    float v=x[row*cols+c]; local += v*v;
  }
  sums[threadIdx.x]=local;
  __syncthreads();
  for(int stride=blockDim.x/2;stride>0;stride>>=1) {
    if(threadIdx.x<stride) sums[threadIdx.x]+=sums[threadIdx.x+stride];
    __syncthreads();
  }
  float inv=rsqrtf(sums[0]/cols+eps);
  for(int c=threadIdx.x;c<cols;c+=blockDim.x)
    y[row*cols+c]=x[row*cols+c]*inv*scale[c];
}

__global__ void rmsnorm_backward(const float* x,const float* dy,const float* scale,
                                 float* dx,float* dscale,int rows,int cols,float eps) {
  int row=blockIdx.x;
  if(row>=rows) return;
  extern __shared__ float scratch[];
  float* sums=scratch;
  float* dot=scratch+blockDim.x;
  float s=0.0f, d=0.0f;
  for(int c=threadIdx.x;c<cols;c+=blockDim.x) {
    float v=x[row*cols+c];
    s+=v*v;
    d+=dy[row*cols+c]*scale[c]*v;
  }
  sums[threadIdx.x]=s; dot[threadIdx.x]=d;
  __syncthreads();
  for(int stride=blockDim.x/2;stride>0;stride>>=1) {
    if(threadIdx.x<stride) {
      sums[threadIdx.x]+=sums[threadIdx.x+stride];
      dot[threadIdx.x]+=dot[threadIdx.x+stride];
    }
    __syncthreads();
  }
  float inv=rsqrtf(sums[0]/cols+eps);
  float correction=dot[0]/cols;
  for(int c=threadIdx.x;c<cols;c+=blockDim.x) {
    float v=x[row*cols+c];
    float g=dy[row*cols+c]*scale[c];
    dx[row*cols+c]=inv*(g-v*(inv*inv)*correction);
    atomicAdd(&dscale[c],dy[row*cols+c]*v*inv);
  }
}

__global__ void adamw_update(float* p,const float* grad,float* m,float* v,
                             int n,float lr,float beta1,float beta2,
                             float eps,float weight_decay,float bias1,float bias2) {
  int i=blockIdx.x*blockDim.x+threadIdx.x;
  if(i>=n) return;
  float g=grad[i];
  float mi=beta1*m[i]+(1.0f-beta1)*g;
  float vi=beta2*v[i]+(1.0f-beta2)*g*g;
  m[i]=mi; v[i]=vi;
  float mhat=mi/bias1, vhat=vi/bias2;
  p[i] -= lr*(mhat/(sqrtf(vhat)+eps)+weight_decay*p[i]);
}

static bool near(float a,float b,float tol=2e-3f) {
  return std::fabs(a-b)<=tol;
}

int main() {
  constexpr int rows=2, cols=4, n=8;
  const float eps=1e-5f;
  std::vector<float> hx={1,2,3,4, 2,1,0,-1};
  std::vector<float> hs(cols,1.0f), hdy(n,1.0f), hgrad(n,0.1f);
  std::vector<float> hp(n,1.0f), hm(n,0.0f), hv(n,0.0f);
  float *x=nullptr,*scale=nullptr,*y=nullptr,*dy=nullptr,*dx=nullptr,*dscale=nullptr;
  float *p=nullptr,*grad=nullptr,*m=nullptr,*v=nullptr;
  CUDA_CHECK(cudaMalloc(&x,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&scale,cols*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&y,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&dy,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&dx,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&dscale,cols*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&p,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&grad,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&m,n*sizeof(float)));
  CUDA_CHECK(cudaMalloc(&v,n*sizeof(float)));
  CUDA_CHECK(cudaMemcpy(x,hx.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(scale,hs.data(),cols*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(dy,hdy.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemset(dscale,0,cols*sizeof(float)));
  rmsnorm_forward<<<rows,128,128*sizeof(float)>>>(x,scale,y,rows,cols,eps);
  CUDA_CHECK(cudaGetLastError());
  rmsnorm_backward<<<rows,128,256*sizeof(float)>>>(x,dy,scale,dx,dscale,rows,cols,eps);
  CUDA_CHECK(cudaGetLastError());
  CUDA_CHECK(cudaDeviceSynchronize());
  std::vector<float> hy(n), hdx(n), hds(cols);
  CUDA_CHECK(cudaMemcpy(hy.data(),y,n*sizeof(float),cudaMemcpyDeviceToHost));
  CUDA_CHECK(cudaMemcpy(hdx.data(),dx,n*sizeof(float),cudaMemcpyDeviceToHost));
  CUDA_CHECK(cudaMemcpy(hds.data(),dscale,cols*sizeof(float),cudaMemcpyDeviceToHost));
  for(int r=0;r<rows;r++) {
    float mean=0;
    for(int c=0;c<cols;c++) mean+=hx[r*cols+c]*hx[r*cols+c];
    mean/=cols;
    float inv=1.0f/std::sqrt(mean+eps);
    for(int c=0;c<cols;c++) if(!near(hy[r*cols+c],hx[r*cols+c]*inv)) {
      std::fprintf(stderr,"RMSNorm forward mismatch at %d,%d\n",r,c); return 3;
    }
  }
  for(float z:hdx) if(!std::isfinite(z)) return 4;
  for(float z:hds) if(!std::isfinite(z)) return 5;

  CUDA_CHECK(cudaMemcpy(p,hp.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(grad,hgrad.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(m,hm.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  CUDA_CHECK(cudaMemcpy(v,hv.data(),n*sizeof(float),cudaMemcpyHostToDevice));
  adamw_update<<<1,128>>>(p,grad,m,v,n,1e-2f,0.9f,0.999f,1e-8f,0.0f,0.1f,0.001f);
  CUDA_CHECK(cudaGetLastError());
  CUDA_CHECK(cudaDeviceSynchronize());
  CUDA_CHECK(cudaMemcpy(hp.data(),p,n*sizeof(float),cudaMemcpyDeviceToHost));
  for(float z:hp) if(!(z<1.0f && std::isfinite(z))) return 6;

  std::printf("RMSNORM_FORWARD=PASS\n");
  std::printf("RMSNORM_BACKWARD_FINITE=PASS\n");
  std::printf("ADAMW_UPDATE=PASS\n");
  std::printf("GRAVITY_CUDA_PRIMITIVES=PASS\n");
  cudaFree(x); cudaFree(scale); cudaFree(y); cudaFree(dy); cudaFree(dx);
  cudaFree(dscale); cudaFree(p); cudaFree(grad); cudaFree(m); cudaFree(v);
  return 0;
}
