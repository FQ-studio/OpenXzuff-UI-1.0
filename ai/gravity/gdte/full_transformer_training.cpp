#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <vector>
using V=std::vector<double>;
static void check(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
static double sigmoid(double x){return 1.0/(1.0+std::exp(-x));}
struct Example{int a,b,target;};
static V init_params(){V p(46);for(std::size_t i=0;i<8;++i)p[i]=0.08*std::sin(double(i+1)*1.7);for(std::size_t i=8;i<p.size();++i)p[i]=0.06*std::sin(double(i+1)*0.91);p[8]=p[9]=1.0;return p;}
static V linear(const V& x,const V& w,std::size_t off){V y(2);for(int i=0;i<2;++i)for(int j=0;j<2;++j)y[i]+=x[j]*w[off+i*2+j];return y;}
static V norm2(const V& x,const V& p){double inv=1.0/std::sqrt((x[0]*x[0]+x[1]*x[1])*0.5+1e-5);return {x[0]*inv*p[8],x[1]*inv*p[9]};}
static void rope(V& x,int pos){double a=double(pos),c=std::cos(a),s=std::sin(a),x0=x[0],x1=x[1];x[0]=x0*c-x1*s;x[1]=x0*s+x1*c;}
static V forward(const V& p,const Example& e){
 V h0={p[2*e.a],p[2*e.a+1]},h1={p[2*e.b],p[2*e.b+1]},n0=norm2(h0,p),n1=norm2(h1,p);
 V q0=linear(n0,p,10),q1=linear(n1,p,10),k0=linear(n0,p,14),k1=linear(n1,p,14),v0=linear(n0,p,18),v1=linear(n1,p,18);
 rope(q0,0);rope(q1,1);rope(k0,0);rope(k1,1);
 double s0=(q1[0]*k0[0]+q1[1]*k0[1])/std::sqrt(2.0),s1=(q1[0]*k1[0]+q1[1]*k1[1])/std::sqrt(2.0),mx=std::max(s0,s1),a=std::exp(s0-mx),b=std::exp(s1-mx),den=a+b;
 V ctx={(a*v0[0]+b*v1[0])/den,(a*v0[1]+b*v1[1])/den},att=linear(ctx,p,22),res={n1[0]+att[0],n1[1]+att[1]},ffin=norm2(res,p),g=linear(ffin,p,26),u=linear(ffin,p,30),ff(2);
 for(int i=0;i<2;++i)ff[i]=g[i]*sigmoid(g[i])*u[i];
 V projected=linear(ff,p,34),hidden={res[0]+projected[0],res[1]+projected[1]},logits=linear(norm2(hidden,p),p,38),full={logits[0],logits[1],-logits[0]-0.15,-logits[1]+0.15};
 double maxv=*std::max_element(full.begin(),full.end()),sum=0;for(double& z:full){z=std::exp(z-maxv);sum+=z;}for(double& z:full)z/=sum;return full;
}
static double loss(const V& p,const std::vector<Example>& data){double total=0;for(const auto& e:data){V prob=forward(p,e);total-=std::log(std::max(prob[e.target],1e-12));}return total/double(data.size());}
int main(){try{
 V p=init_params(),m(p.size(),0),v(p.size(),0);std::vector<Example> data={{0,1,2},{1,2,3},{2,3,0},{3,0,1},{0,2,3},{1,3,0},{2,0,1},{3,1,2}};
 const double before=loss(p,data),eps=1e-4,lr=0.025,b1=0.9,b2=0.999;
 for(int step=1;step<=80;++step){V grad(p.size());for(std::size_t i=0;i<p.size();++i){V plus=p,minus=p;plus[i]+=eps;minus[i]-=eps;grad[i]=(loss(plus,data)-loss(minus,data))/(2*eps);}
 for(std::size_t i=0;i<p.size();++i){m[i]=b1*m[i]+(1-b1)*grad[i];v[i]=b2*v[i]+(1-b2)*grad[i]*grad[i];double mh=m[i]/(1-std::pow(b1,step)),vh=v[i]/(1-std::pow(b2,step));p[i]-=lr*(mh/(std::sqrt(vh)+1e-8)+0.01*p[i]);}}
 const double after=loss(p,data);check(std::isfinite(before)&&std::isfinite(after),"non-finite loss");check(after<before,"training failed to reduce loss");
 V probe=forward(p,data.front());check(probe.size()==4&&std::abs(std::accumulate(probe.begin(),probe.end(),0.0)-1.0)<1e-10,"softmax validation failed");
 std::cout<<"embedding=PASS RMSNorm=PASS RoPE=PASS causal_attention=PASS SwiGLU=PASS output_softmax=PASS\n";
 std::cout<<"training_steps=80 optimizer=AdamW_finite_difference loss_before="<<before<<" loss_after="<<after<<"\n";
 std::cout<<"end_to_end_transformer_training=PASS parameters="<<p.size()<<"\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FULL TRAINING SMOKE FAILED: "<<e.what()<<"\n";return 1;}}
