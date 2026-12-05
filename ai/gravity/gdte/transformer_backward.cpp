#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <vector>

struct Tensor {
    std::size_t rows=0,cols=0;std::vector<double> data;
    Tensor()=default;
    Tensor(std::size_t r,std::size_t c,double v=0):rows(r),cols(c),data(r*c,v){if(!r||!c)throw std::runtime_error("empty tensor");}
    double& operator()(std::size_t r,std::size_t c){return data.at(r*cols+c);}
    double operator()(std::size_t r,std::size_t c)const{return data.at(r*cols+c);}
};
static void check(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
static double dot_heads(const Tensor&a,std::size_t ar,std::size_t abase,const Tensor&b,std::size_t br,std::size_t bbase,std::size_t width){
    double s=0;for(std::size_t d=0;d<width;++d)s+=a(ar,abase+d)*b(br,bbase+d);return s;
}
static void rope(Tensor& x,std::size_t heads,std::size_t dim,bool inverse=false){
    check(heads*dim==x.cols&&dim%2==0,"RoPE shape invalid");
    for(std::size_t p=0;p<x.rows;++p)for(std::size_t h=0;h<heads;++h)for(std::size_t j=0;j<dim/2;++j){
        const double theta=std::pow(10000.0,-2.0*static_cast<double>(j)/static_cast<double>(dim));
        const double angle=(inverse?-1.0:1.0)*static_cast<double>(p)*theta;
        const double c=std::cos(angle),s=std::sin(angle);const std::size_t b=h*dim+2*j;
        const double a=x(p,b),z=x(p,b+1);x(p,b)=a*c-z*s;x(p,b+1)=a*s+z*c;
    }
}
struct GqaCache {Tensor qrot,krot;std::size_t qh,kh,dim;};
static Tensor gqa_forward(const Tensor&q,const Tensor&k,const Tensor&v,std::size_t qh,std::size_t kh,std::size_t dim,GqaCache* cache=nullptr){
    check(qh&&kh&&dim&&qh%kh==0,"GQA head grouping invalid");
    check(q.cols==qh*dim&&k.cols==kh*dim&&v.cols==kh*dim&&q.rows==k.rows&&k.rows==v.rows,"GQA shape mismatch");
    Tensor qr=q,kr=k;rope(qr,qh,dim);rope(kr,kh,dim);Tensor out(q.rows,q.cols);
    const std::size_t group=qh/kh;const double scale=1.0/std::sqrt(static_cast<double>(dim));
    for(std::size_t pos=0;pos<q.rows;++pos)for(std::size_t h=0;h<qh;++h){
        const std::size_t kvh=h/group,baseq=h*dim,basekv=kvh*dim;
        std::vector<double> scores(pos+1);double mx=-INFINITY;
        for(std::size_t t=0;t<=pos;++t){scores[t]=dot_heads(qr,pos,baseq,kr,t,basekv,dim)*scale;mx=std::max(mx,scores[t]);}
        double z=0;for(double&s:scores){s=std::exp(s-mx);z+=s;}
        check(z>0&&std::isfinite(z),"GQA softmax invalid");
        for(std::size_t d=0;d<dim;++d)for(std::size_t t=0;t<=pos;++t)out(pos,baseq+d)+=(scores[t]/z)*v(t,basekv+d);
    }
    if(cache) { *cache={qr,kr,qh,kh,dim}; }
    return out;
}
struct GqaGrad {Tensor dq,dk,dv;};
static GqaGrad gqa_backward(const Tensor&dout,const Tensor&v,const GqaCache&c){
    const std::size_t qh=c.qh,kh=c.kh,dim=c.dim,group=qh/kh;
    check(dout.rows==c.qrot.rows&&dout.cols==c.qrot.cols&&v.rows==c.krot.rows&&v.cols==c.krot.cols,"GQA backward shape mismatch");
    Tensor dqr(c.qrot.rows,c.qrot.cols),dkr(c.krot.rows,c.krot.cols),dv(v.rows,v.cols);
    const double scale=1.0/std::sqrt(static_cast<double>(dim));
    for(std::size_t pos=0;pos<dout.rows;++pos)for(std::size_t h=0;h<qh;++h){
        const std::size_t kvh=h/group,bq=h*dim,bkv=kvh*dim;
        std::vector<double> prob(pos+1),dp(pos+1);double mx=-INFINITY;
        for(std::size_t t=0;t<=pos;++t){prob[t]=dot_heads(c.qrot,pos,bq,c.krot,t,bkv,dim)*scale;mx=std::max(mx,prob[t]);}
        double z=0;for(double&s:prob){s=std::exp(s-mx);z+=s;}for(double&s:prob)s/=z;
        double weighted=0;
        for(std::size_t t=0;t<=pos;++t){
            double val=0;for(std::size_t d=0;d<dim;++d)val+=dout(pos,bq+d)*v(t,bkv+d);
            dp[t]=val;weighted+=prob[t]*val;
            for(std::size_t d=0;d<dim;++d)dv(t,bkv+d)+=prob[t]*dout(pos,bq+d);
        }
        for(std::size_t t=0;t<=pos;++t){
            const double ds=prob[t]*(dp[t]-weighted)*scale;
            for(std::size_t d=0;d<dim;++d){
                dqr(pos,bq+d)+=ds*c.krot(t,bkv+d);
                dkr(t,bkv+d)+=ds*c.qrot(pos,bq+d);
            }
        }
    }
    rope(dqr,qh,dim,true);rope(dkr,kh,dim,true);
    return {dqr,dkr,dv};
}
struct NormCache {Tensor x;std::vector<double>w,inv;double eps;};
static Tensor rms_forward(const Tensor&x,const std::vector<double>&w,NormCache*cache=nullptr,double eps=1e-6){
    check(w.size()==x.cols&&eps>0,"RMSNorm shape/epsilon invalid");Tensor y(x.rows,x.cols);std::vector<double>inv(x.rows);
    for(std::size_t r=0;r<x.rows;++r){double ms=0;for(std::size_t j=0;j<x.cols;++j)ms+=x(r,j)*x(r,j);inv[r]=1/std::sqrt(ms/x.cols+eps);for(std::size_t j=0;j<x.cols;++j)y(r,j)=x(r,j)*inv[r]*w[j];}
    if(cache) { *cache={x,w,inv,eps}; }
    return y;
}
static std::pair<Tensor,std::vector<double>> rms_backward(const Tensor&dy,const NormCache&c){
    check(dy.rows==c.x.rows&&dy.cols==c.x.cols,"RMSNorm backward shape mismatch");Tensor dx(dy.rows,dy.cols);std::vector<double>dw(dy.cols,0);
    for(std::size_t r=0;r<dy.rows;++r){double sum=0;for(std::size_t j=0;j<dy.cols;++j){sum+=dy(r,j)*c.w[j]*c.x(r,j);dw[j]+=dy(r,j)*c.x(r,j)*c.inv[r];}
        const double correction=sum*c.inv[r]*c.inv[r]*c.inv[r]/dy.cols;
        for(std::size_t j=0;j<dy.cols;++j)dx(r,j)=dy(r,j)*c.w[j]*c.inv[r]-c.x(r,j)*correction;}
    return {dx,dw};
}
static double silu(double x){return x/(1+std::exp(-x));}
static double silu_grad(double x){const double s=1/(1+std::exp(-x));return s*(1+x*(1-s));}
static Tensor swiglu_forward(const Tensor&g,const Tensor&u){check(g.rows==u.rows&&g.cols==u.cols,"SwiGLU shape mismatch");Tensor y(g.rows,g.cols);for(std::size_t i=0;i<y.data.size();++i)y.data[i]=silu(g.data[i])*u.data[i];return y;}
static std::pair<Tensor,Tensor> swiglu_backward(const Tensor&dy,const Tensor&g,const Tensor&u){
    check(dy.rows==g.rows&&dy.cols==g.cols&&g.rows==u.rows&&g.cols==u.cols,"SwiGLU backward shape mismatch");
    Tensor dg(g.rows,g.cols),du(g.rows,g.cols);for(std::size_t i=0;i<dy.data.size();++i){dg.data[i]=dy.data[i]*u.data[i]*silu_grad(g.data[i]);du.data[i]=dy.data[i]*silu(g.data[i]);}return {dg,du};
}
static double gqa_objective(const Tensor&q,const Tensor&k,const Tensor&v,const Tensor&dout){
    GqaCache c;Tensor y=gqa_forward(q,k,v,2,1,2,&c);double z=0;for(std::size_t i=0;i<y.data.size();++i)z+=y.data[i]*dout.data[i];return z;
}
int main(){try{
    Tensor q(3,4),k(3,2),v(3,2),dout(3,4);
    for(std::size_t i=0;i<q.data.size();++i){q.data[i]=.04*(i+1);dout.data[i]=.03*(i+2);}
    for(std::size_t i=0;i<k.data.size();++i){k.data[i]=.05*(i+1);v.data[i]=.07*(i+1);}
    GqaCache cache;gqa_forward(q,k,v,2,1,2,&cache);GqaGrad gg=gqa_backward(dout,v,cache);
    const double h=1e-6;Tensor qp=q,qm=q;qp(1,2)+=h;qm(1,2)-=h;
    const double ng=(gqa_objective(qp,k,v,dout)-gqa_objective(qm,k,v,dout))/(2*h);
    check(std::abs(ng-gg.dq(1,2))<1e-5,"GQA query gradient check failed");
    Tensor x(2,3);std::vector<double>w{1.1,.9,1.2};for(std::size_t i=0;i<x.data.size();++i)x.data[i]=.2*(i+1);
    NormCache nc;Tensor yn=rms_forward(x,w,&nc);Tensor dy(2,3,0.3);auto [dx,dw]=rms_backward(dy,nc);
    Tensor xp=x,xm=x;xp(0,1)+=h;xm(0,1)-=h;
    auto objective=[&](const Tensor&z){Tensor y=rms_forward(z,w);double s=0;for(std::size_t i=0;i<y.data.size();++i)s+=y.data[i]*dy.data[i];return s;};
    const double nrm=(objective(xp)-objective(xm))/(2*h);check(std::abs(nrm-dx(0,1))<1e-5,"RMSNorm gradient check failed");
    Tensor gate(2,2),up(2,2,1.7),grad(2,2,.4);for(std::size_t i=0;i<4;++i)gate.data[i]=.15*(i+1)-.2;
    auto [dg,du]=swiglu_backward(grad,gate,up);Tensor gp=gate,gm=gate;gp(0,0)+=h;gm(0,0)-=h;
    auto swobj=[&](const Tensor&z){Tensor y=swiglu_forward(z,up);double s=0;for(std::size_t i=0;i<4;++i)s+=y.data[i]*grad.data[i];return s;};
    const double ns=(swobj(gp)-swobj(gm))/(2*h);check(std::abs(ns-dg(0,0))<1e-5,"SwiGLU gradient check failed");
    check(std::isfinite(yn(0,0))&&std::isfinite(dw[0])&&std::isfinite(gg.dk(0,0))&&std::isfinite(gg.dv(0,0))&&std::isfinite(du(0,0)),"non-finite gradient");
    std::cout<<"GQA_backward=PASS RMSNorm_backward=PASS SwiGLU_backward=PASS\n";
    std::cout<<"gradient_errors: GQA_Q="<<std::abs(ng-gg.dq(1,2))<<" RMSNorm_X="<<std::abs(nrm-dx(0,1))<<" SwiGLU_gate="<<std::abs(ns-dg(0,0))<<"\n";
    return 0;
}catch(const std::exception&e){std::cerr<<"BACKWARD TEST FAILED: "<<e.what()<<"\n";return 1;}}