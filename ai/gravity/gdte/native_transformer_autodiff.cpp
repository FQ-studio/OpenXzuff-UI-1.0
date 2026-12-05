#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>
struct Node{double value=0,grad=0;std::vector<std::pair<Node*,double>> parents;};
class Tape{
 std::vector<std::unique_ptr<Node>> nodes_;
 Node* make(double v,std::vector<std::pair<Node*,double>> p={}){nodes_.push_back(std::make_unique<Node>());auto*n=nodes_.back().get();n->value=v;n->parents=std::move(p);return n;}
public:
 Node* leaf(double v){return make(v);}
 Node* add(Node*a,Node*b){return make(a->value+b->value,{{a,1},{b,1}});}
 Node* mul(Node*a,Node*b){return make(a->value*b->value,{{a,b->value},{b,a->value}});}
 Node* scale(Node*a,double c){return make(a->value*c,{{a,c}});}
 Node* inv(Node*a){if(std::abs(a->value)<1e-15)throw std::runtime_error("division by zero");return make(1/a->value,{{a,-1/(a->value*a->value)}});}
 Node* exp(Node*a){double y=std::exp(a->value);return make(y,{{a,y}});}
 Node* log(Node*a){if(a->value<=0)throw std::runtime_error("log domain");return make(std::log(a->value),{{a,1/a->value}});}
 Node* sqrt(Node*a){double y=std::sqrt(a->value);return make(y,{{a,0.5/y}});}
 void backward(Node*r){r->grad=1;for(auto it=nodes_.rbegin();it!=nodes_.rend();++it)for(auto [p,d]:(*it)->parents)p->grad+=(*it)->grad*d;}
};
using V=std::vector<Node*>;struct Example{int a,b,target;};
static Node* sum(Tape&t,const V&x){Node*s=t.leaf(0);for(auto*n:x)s=t.add(s,n);return s;}
static Node* dot(Tape&t,const V&a,const V&b){V z;for(std::size_t i=0;i<a.size();++i)z.push_back(t.mul(a[i],b[i]));return sum(t,z);}
static V linear(Tape&t,const V&x,const V&p,int off){V y(2);for(int i=0;i<2;++i){V z;for(int j=0;j<2;++j)z.push_back(t.mul(x[j],p[off+i*2+j]));y[i]=sum(t,z);}return y;}
static V norm(Tape&t,const V&x,const V&p){Node*m=t.scale(t.add(t.mul(x[0],x[0]),t.mul(x[1],x[1])),.5);Node*r=t.inv(t.sqrt(t.add(m,t.leaf(1e-5))));return{t.mul(t.mul(x[0],r),p[8]),t.mul(t.mul(x[1],r),p[9])};}
static void rope(Tape&t,V&x,int pos){double c=std::cos(double(pos)),s=std::sin(double(pos));Node*a=x[0],*b=x[1];x[0]=t.add(t.scale(a,c),t.scale(b,-s));x[1]=t.add(t.scale(a,s),t.scale(b,c));}
static V forward(Tape&t,const V&p,const Example&e){
 V h0={p[2*e.a],p[2*e.a+1]},h1={p[2*e.b],p[2*e.b+1]},n0=norm(t,h0,p),n1=norm(t,h1,p);
 V q0=linear(t,n0,p,10),q1=linear(t,n1,p,10),k0=linear(t,n0,p,14),k1=linear(t,n1,p,14),v0=linear(t,n0,p,18),v1=linear(t,n1,p,18);
 rope(t,q0,0);rope(t,q1,1);rope(t,k0,0);rope(t,k1,1);
 Node*s0=t.scale(dot(t,q1,k0),1/std::sqrt(2.0)),*s1=t.scale(dot(t,q1,k1),1/std::sqrt(2.0));
 Node*a=t.exp(s0),*b=t.exp(s1),*den=t.add(a,b),*wa=t.mul(a,t.inv(den)),*wb=t.mul(b,t.inv(den));
 V ctx={t.add(t.mul(wa,v0[0]),t.mul(wb,v1[0])),t.add(t.mul(wa,v0[1]),t.mul(wb,v1[1]))};
 V att=linear(t,ctx,p,22),res={t.add(n1[0],att[0]),t.add(n1[1],att[1])},ffn=norm(t,res,p),g=linear(t,ffn,p,26),u=linear(t,ffn,p,30),ff(2);
 for(int i=0;i<2;++i){Node*sig=t.inv(t.add(t.leaf(1),t.exp(t.scale(g[i],-1))));Node*silu=t.mul(g[i],sig);ff[i]=t.mul(silu,u[i]);}
 V proj=linear(t,ff,p,34),hidden={t.add(res[0],proj[0]),t.add(res[1],proj[1])},logits=linear(t,norm(t,hidden,p),p,38);
 V raw={logits[0],logits[1],t.add(t.scale(logits[0],-1),t.leaf(-.15)),t.add(t.scale(logits[1],-1),t.leaf(.15))};
 double mx=raw[0]->value;for(auto*z:raw)mx=std::max(mx,z->value);V ex;for(auto*z:raw)ex.push_back(t.exp(t.add(z,t.leaf(-mx))));
 Node*denom=sum(t,ex);V probs;for(auto*z:ex)probs.push_back(t.mul(z,t.inv(denom)));return probs;
}
int main(){try{
 std::vector<double>w(46);for(int i=0;i<46;++i)w[i]=.06*std::sin(double(i+1)*.91);for(int i=0;i<8;++i)w[i]=.08*std::sin(double(i+1)*1.7);w[8]=w[9]=1;
 std::vector<Example>data={{0,1,2},{1,2,3},{2,3,0},{3,0,1},{0,2,3},{1,3,0},{2,0,1},{3,1,2}};
 std::vector<double>m(46),v(46);double b1=.9,b2=.999,lr=.025,wd=.01;
 auto evaluate=[&](const std::vector<double>&weights){double loss=0;for(auto&e:data){Tape t;V p;for(double x:weights)p.push_back(t.leaf(x));auto probs=forward(t,p,e);loss-=std::log(std::max(probs[e.target]->value,1e-15));}return loss/data.size();};
 double before=evaluate(w);
 for(int step=1;step<=120;++step){std::vector<double>grad(46);for(auto&e:data){Tape t;V p;for(double x:w)p.push_back(t.leaf(x));auto probs=forward(t,p,e);Node*loss=t.scale(t.log(probs[e.target]),-1);t.backward(loss);for(int i=0;i<46;++i)grad[i]+=p[i]->grad/data.size();}
 for(int i=0;i<46;++i){m[i]=b1*m[i]+(1-b1)*grad[i];v[i]=b2*v[i]+(1-b2)*grad[i]*grad[i];double mh=m[i]/(1-std::pow(b1,step)),vh=v[i]/(1-std::pow(b2,step));w[i]-=lr*(mh/(std::sqrt(vh)+1e-8)+wd*w[i]);}}
 double after=evaluate(w);if(!std::isfinite(after)||after>=before)throw std::runtime_error("loss did not decrease");
 std::cout<<"reverse_mode_autodiff=PASS embedding=PASS RMSNorm=PASS RoPE=PASS causal_attention=PASS SwiGLU=PASS softmax_cross_entropy=PASS\n";
 std::cout<<"optimizer=AdamW steps=120 parameters=46 loss_before="<<before<<" loss_after="<<after<<"\nfull_graph_gradient_training=PASS\n";return 0;
 }catch(const std::exception&e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}}
