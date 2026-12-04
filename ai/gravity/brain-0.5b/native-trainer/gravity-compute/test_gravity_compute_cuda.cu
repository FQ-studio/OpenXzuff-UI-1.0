#include "gravity_compute_cuda.hpp"
#include <cuda_runtime.h>
#include <cmath>
#include <cstdio>
using namespace gravity::compute;
static bool near(float a,float b,float t=2.0e-3f){return std::fabs(a-b)<=t;}
int main(){
 int devices=0; if(cudaGetDeviceCount(&devices)!=cudaSuccess||devices<1){std::puts("GCA_CUDA_NO_DEVICE=SKIP");return 77;}
 auto backend=make_cuda_backend(); ComputeEngine e(*backend);
 const float a[]={1,2,3,4},b[]={5,6,7,8}; float c[]={0,0,0,0};
 auto s=e.matmul({a,2,2,2},{b,2,2,2},{c,2,2,2});
 if(!s.is_ok()||!near(c[0],19)||!near(c[1],22)||!near(c[2],43)||!near(c[3],50)){std::fprintf(stderr,"matmul: %s\n",s.message.c_str());return 1;}
 std::puts("GCA_CUDA_MATMUL=PASS");
 const float x[]={3,4},scale[]={1,1};float y[]={0,0};
 s=e.rmsnorm({x,1,2,2},{scale,2},{y,1,2,2},1.0e-8f);
 if(!s.is_ok()||!near(y[0],0.8485281f)||!near(y[1],1.1313708f)){std::fprintf(stderr,"rmsnorm: %s\n",s.message.c_str());return 2;}
 std::puts("GCA_CUDA_RMSNORM=PASS");
 const float gate[]={0,1},up[]={2,3};float sw[]={0,0};
 s=e.swiglu({gate,2},{up,2},{sw,2});
 if(!s.is_ok()||!near(sw[0],0)||!near(sw[1],2.1931757f)){std::fprintf(stderr,"swiglu: %s\n",s.message.c_str());return 3;}
 std::puts("GCA_CUDA_SWIGLU=PASS");
 float p[]={1},m[]={0},v[]={0};const float g[]={0.1f};AdamWConfig cfg;
 cfg.learning_rate=0.01f;cfg.weight_decay=0;cfg.bias_correction1=0.1f;cfg.bias_correction2=0.001f;
 s=e.adamw({p,1},{g,1},{m,1},{v,1},cfg);
 if(!s.is_ok()||!near(p[0],0.99f)){std::fprintf(stderr,"adamw: %s\n",s.message.c_str());return 4;}
 std::puts("GCA_CUDA_ADAMW=PASS");
 std::puts("GRAVITY_CUDA_BACKEND=PASS");return 0;
}
