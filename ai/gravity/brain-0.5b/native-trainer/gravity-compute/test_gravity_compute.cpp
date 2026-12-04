#include "gravity_compute.hpp"
#include <cmath>
#include <cstdio>
using namespace gravity::compute;
static bool near(float a,float b,float t=1.0e-4f){return std::fabs(a-b)<=t;}
int main(){
    auto backend=make_cpu_backend(); ComputeEngine engine(*backend);
    const float a[]={1,2,3,4}, b[]={5,6,7,8}; float c[]={0,0,0,0};
    auto s=engine.matmul({a,2,2,2},{b,2,2,2},{c,2,2,2});
    if(!s.is_ok()||!near(c[0],19)||!near(c[1],22)||!near(c[2],43)||!near(c[3],50)) return 1;
    std::puts("GCA_CPU_MATMUL=PASS");
    const float x[]={3,4}, scale[]={1,1}; float y[]={0,0};
    s=engine.rmsnorm({x,1,2,2},{scale,2},{y,1,2,2},1.0e-8f);
    if(!s.is_ok()||!near(y[0],0.8485281f)||!near(y[1],1.1313708f)) return 2;
    std::puts("GCA_CPU_RMSNORM=PASS");
    const float gate[]={0,1}, up[]={2,3}; float sw[]={0,0};
    s=engine.swiglu({gate,2},{up,2},{sw,2});
    if(!s.is_ok()||!near(sw[0],0.0f)||!near(sw[1],2.1931757f)) return 3;
    std::puts("GCA_CPU_SWIGLU=PASS");
    float p[]={1.0f},m[]={0.0f},v[]={0.0f}; const float g[]={0.1f};
    AdamWConfig cfg; cfg.learning_rate=0.01f; cfg.weight_decay=0.0f;
    cfg.bias_correction1=0.1f; cfg.bias_correction2=0.001f;
    s=engine.adamw({p,1},{g,1},{m,1},{v,1},cfg);
    if(!s.is_ok()||!near(p[0],0.99f,2.0e-4f)) return 4;
    std::puts("GCA_CPU_ADAMW=PASS");
    s=engine.matmul({a,2,2,2},{b,2,2,2},{c,1,4,4});
    if(s.code!=StatusCode::shape_mismatch) return 5;
    std::puts("GCA_SHAPE_GUARD=PASS");
    if(!engine.synchronize().is_ok()) return 6;
    std::puts("GRAVITY_COMPUTE_ABSTRACTION=PASS");
    return 0;
}
