#include "gravity_compute_cuda.hpp"
#include <cuda_runtime.h>
#include <cmath>
#include <climits>
#include <sstream>
#include <string>
#include <vector>

namespace gravity::compute {
namespace {
Status cuda_error(cudaError_t e, const char* where) {
    if (e == cudaSuccess) return Status::success();
    return Status::failure(StatusCode::backend_error,
        std::string(where) + ": " + cudaGetErrorString(e));
}
template<class T> class DeviceBuffer {
public:
    explicit DeviceBuffer(std::size_t n) : count_(n) {
        error_ = cudaMalloc(reinterpret_cast<void**>(&ptr_), n * sizeof(T));
    }
    ~DeviceBuffer() { if (ptr_) cudaFree(ptr_); }
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;
    T* get() const { return ptr_; }
    cudaError_t error() const { return error_; }
    cudaError_t upload(const T* p) {
        return cudaMemcpy(ptr_, p, count_*sizeof(T), cudaMemcpyHostToDevice);
    }
    cudaError_t download(T* p) {
        return cudaMemcpy(p, ptr_, count_*sizeof(T), cudaMemcpyDeviceToHost);
    }
private:
    T* ptr_{};
    std::size_t count_{};
    cudaError_t error_{cudaSuccess};
};

__global__ void matmul_kernel(const float* a,const float* b,float* o,
 int m,int k,int n,int as,int bs,int os) {
 int col=blockIdx.x*blockDim.x+threadIdx.x;
 int row=blockIdx.y*blockDim.y+threadIdx.y;
 if(row<m && col<n) {
  float sum=0.0f;
  for(int i=0;i<k;i++) sum += a[row*as+i]*b[i*bs+col];
  o[row*os+col]=sum;
 }
}
__global__ void rmsnorm_kernel(const float* x,const float* scale,float* y,
 int rows,int cols,int xs,int ys,float eps) {
 int r=blockIdx.x;
 if(r>=rows) return;
 extern __shared__ float partial[];
 float sum=0.0f;
 for(int c=threadIdx.x;c<cols;c+=blockDim.x) {
  float z=x[r*xs+c]; sum+=z*z;
 }
 partial[threadIdx.x]=sum; __syncthreads();
 for(int s=blockDim.x/2;s>0;s>>=1) {
  if(threadIdx.x<s) partial[threadIdx.x]+=partial[threadIdx.x+s];
  __syncthreads();
 }
 float inv=rsqrtf(partial[0]/cols+eps);
 for(int c=threadIdx.x;c<cols;c+=blockDim.x)
  y[r*ys+c]=x[r*xs+c]*inv*scale[c];
}
__global__ void swiglu_kernel(const float* g,const float* u,float* o,int n) {
 int i=blockIdx.x*blockDim.x+threadIdx.x;
 if(i<n) {
  float x=g[i];
  float sigmoid = x >= 0.0f
      ? 1.0f/(1.0f+expf(-x))
      : expf(x)/(1.0f+expf(x));
  o[i]=(x*sigmoid)*u[i];
 }
}
__global__ void adamw_kernel(float* p,const float* g,float* m,float* v,int n,
 float lr,float b1,float b2,float eps,float wd,float c1,float c2) {
 int i=blockIdx.x*blockDim.x+threadIdx.x;
 if(i<n) {
  float grad=g[i], mi=b1*m[i]+(1-b1)*grad, vi=b2*v[i]+(1-b2)*grad*grad;
  m[i]=mi; v[i]=vi;
  p[i]-=lr*((mi/c1)/(sqrtf(vi/c2)+eps)+wd*p[i]);
 }
}
bool valid(ConstMatrix x) { return x.data && x.rows && x.cols && x.stride>=x.cols; }
bool valid(Matrix x) { return x.data && x.rows && x.cols && x.stride>=x.cols; }
bool valid(ConstVector x) { return x.data && x.size; }
bool valid(Vector x) { return x.data && x.size; }

class CudaBackend final : public Backend {
public:
 BackendKind kind() const noexcept override { return BackendKind::cuda; }
 const char* name() const noexcept override { return "gravity-cuda-nvcc"; }

 Status matmul(ConstMatrix a,ConstMatrix b,Matrix o) override {
  if(!valid(a)||!valid(b)||!valid(o)) return Status::failure(StatusCode::invalid_argument,"invalid matmul view");
  if(a.cols!=b.rows||o.rows!=a.rows||o.cols!=b.cols||
     a.rows>INT_MAX||a.cols>INT_MAX||b.cols>INT_MAX||
     a.stride>INT_MAX||b.stride>INT_MAX||o.stride>INT_MAX)
   return Status::failure(StatusCode::shape_mismatch,"matmul shape mismatch or dimensions exceed CUDA int range");
  DeviceBuffer<float> da(a.rows*a.stride),db(b.rows*b.stride),dout(o.rows*o.stride);
  if(auto s=cuda_error(da.error(),"cudaMalloc A");!s.is_ok()) return s;
  if(auto s=cuda_error(db.error(),"cudaMalloc B");!s.is_ok()) return s;
  if(auto s=cuda_error(dout.error(),"cudaMalloc output");!s.is_ok()) return s;
  if(auto s=cuda_error(da.upload(a.data),"upload A");!s.is_ok()) return s;
  if(auto s=cuda_error(db.upload(b.data),"upload B");!s.is_ok()) return s;
  dim3 block(16,16),grid((unsigned(b.cols)+15)/16,(unsigned(a.rows)+15)/16);
  matmul_kernel<<<grid,block>>>(da.get(),db.get(),dout.get(),int(a.rows),int(a.cols),int(b.cols),int(a.stride),int(b.stride),int(o.stride));
  if(auto s=cuda_error(cudaGetLastError(),"matmul launch");!s.is_ok()) return s;
  if(auto s=cuda_error(dout.download(o.data),"download matmul");!s.is_ok()) return s;
  return Status::success();
 }

 Status rmsnorm(ConstMatrix x,ConstVector scale,Matrix y,float eps) override {
  if(!valid(x)||!valid(scale)||!valid(y)) return Status::failure(StatusCode::invalid_argument,"invalid RMSNorm view");
  if(x.rows!=y.rows||x.cols!=y.cols||scale.size!=x.cols||
     !(eps>0)||!std::isfinite(eps)||x.rows>INT_MAX||x.cols>INT_MAX||
     x.stride>INT_MAX||y.stride>INT_MAX)
   return Status::failure(StatusCode::shape_mismatch,"RMSNorm shape or epsilon invalid");
  DeviceBuffer<float> dx(x.rows*x.stride),ds(scale.size),dy(y.rows*y.stride);
  if(auto s=cuda_error(dx.error(),"cudaMalloc input");!s.is_ok()) return s;
  if(auto s=cuda_error(ds.error(),"cudaMalloc scale");!s.is_ok()) return s;
  if(auto s=cuda_error(dy.error(),"cudaMalloc output");!s.is_ok()) return s;
  if(auto s=cuda_error(dx.upload(x.data),"upload input");!s.is_ok()) return s;
  if(auto s=cuda_error(ds.upload(scale.data),"upload scale");!s.is_ok()) return s;
  rmsnorm_kernel<<<unsigned(x.rows),256,256*sizeof(float)>>>(dx.get(),ds.get(),dy.get(),int(x.rows),int(x.cols),int(x.stride),int(y.stride),eps);
  if(auto s=cuda_error(cudaGetLastError(),"RMSNorm launch");!s.is_ok()) return s;
  if(auto s=cuda_error(dy.download(y.data),"download RMSNorm");!s.is_ok()) return s;
  return Status::success();
 }

 Status swiglu(ConstVector g,ConstVector u,Vector o) override {
  if(!valid(g)||!valid(u)||!valid(o)) return Status::failure(StatusCode::invalid_argument,"invalid SwiGLU view");
  if(g.size!=u.size||g.size!=o.size||g.size>INT_MAX) return Status::failure(StatusCode::shape_mismatch,"SwiGLU size mismatch");
  DeviceBuffer<float> dg(g.size),du(u.size),dout(o.size);
  if(auto s=cuda_error(dg.error(),"cudaMalloc gate");!s.is_ok()) return s;
  if(auto s=cuda_error(du.error(),"cudaMalloc up");!s.is_ok()) return s;
  if(auto s=cuda_error(dout.error(),"cudaMalloc output");!s.is_ok()) return s;
  if(auto s=cuda_error(dg.upload(g.data),"upload gate");!s.is_ok()) return s;
  if(auto s=cuda_error(du.upload(u.data),"upload up");!s.is_ok()) return s;
  swiglu_kernel<<<(unsigned(g.size)+255)/256,256>>>(dg.get(),du.get(),dout.get(),int(g.size));
  if(auto s=cuda_error(cudaGetLastError(),"SwiGLU launch");!s.is_ok()) return s;
  if(auto s=cuda_error(dout.download(o.data),"download SwiGLU");!s.is_ok()) return s;
  return Status::success();
 }

 Status adamw(Vector p,ConstVector g,Vector m,Vector v,const AdamWConfig& c) override {
  if(!valid(p)||!valid(g)||!valid(m)||!valid(v)) return Status::failure(StatusCode::invalid_argument,"invalid AdamW view");
  if(p.size!=g.size||p.size!=m.size||p.size!=v.size||p.size>INT_MAX||
     !(c.learning_rate>=0)||!(c.beta1>=0&&c.beta1<1)||!(c.beta2>=0&&c.beta2<1)||
     !(c.epsilon>0)||!(c.weight_decay>=0)||!(c.bias_correction1>0)||!(c.bias_correction2>0))
   return Status::failure(StatusCode::invalid_argument,"AdamW sizes or hyperparameters invalid");
  DeviceBuffer<float> dp(p.size),dg(g.size),dm(m.size),dv(v.size);
  if(auto s=cuda_error(dp.error(),"cudaMalloc parameters");!s.is_ok()) return s;
  if(auto s=cuda_error(dg.error(),"cudaMalloc gradients");!s.is_ok()) return s;
  if(auto s=cuda_error(dm.error(),"cudaMalloc first moment");!s.is_ok()) return s;
  if(auto s=cuda_error(dv.error(),"cudaMalloc second moment");!s.is_ok()) return s;
  if(auto s=cuda_error(dp.upload(p.data),"upload parameters");!s.is_ok()) return s;
  if(auto s=cuda_error(dg.upload(g.data),"upload gradients");!s.is_ok()) return s;
  if(auto s=cuda_error(dm.upload(m.data),"upload first moment");!s.is_ok()) return s;
  if(auto s=cuda_error(dv.upload(v.data),"upload second moment");!s.is_ok()) return s;
  adamw_kernel<<<(unsigned(p.size)+255)/256,256>>>(dp.get(),dg.get(),dm.get(),dv.get(),int(p.size),c.learning_rate,c.beta1,c.beta2,c.epsilon,c.weight_decay,c.bias_correction1,c.bias_correction2);
  if(auto s=cuda_error(cudaGetLastError(),"AdamW launch");!s.is_ok()) return s;
  if(auto s=cuda_error(cudaDeviceSynchronize(),"AdamW synchronize");!s.is_ok()) return s;
  if(auto s=cuda_error(dp.download(p.data),"download parameters");!s.is_ok()) return s;
  if(auto s=cuda_error(dm.download(m.data),"download first moment");!s.is_ok()) return s;
  if(auto s=cuda_error(dv.download(v.data),"download second moment");!s.is_ok()) return s;
  return Status::success();
 }
 Status synchronize() override { return cuda_error(cudaDeviceSynchronize(),"cudaDeviceSynchronize"); }
};
}
std::unique_ptr<Backend> make_cuda_backend() { return std::make_unique<CudaBackend>(); }
} // namespace gravity::compute
