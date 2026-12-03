// Matrix expression fix retrigger.
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
using V9=std::array<double,9>;
struct Sample{double x1,x2,y;};
static const std::array<Sample,4> data{{{0,0,0},{0,1,1},{1,0,1},{1,1,0}}};
static const V9 initial{{0.15,-0.20,0.10,0.25,0.05,-0.05,0.30,-0.35,0.02}};
static double sigmoid(double x){return 1.0/(1.0+std::exp(-x));}
struct Result{double loss;V9 grad;};
static Result evaluate(const Sample&s,const V9&p){
 const double h0=std::tanh(s.x1*p[0]+s.x2*p[2]+p[4]);
 const double h1=std::tanh(s.x1*p[1]+s.x2*p[3]+p[5]);
 const double yhat=sigmoid(h0*p[6]+h1*p[7]+p[8]);
 const double eps=1e-12;
 const double loss=-(s.y*std::log(yhat+eps)+(1-s.y)*std::log(1-yhat+eps));
 const double dz2=yhat-s.y;
 const double dh0=dz2*p[6]*(1-h0*h0),dh1=dz2*p[7]*(1-h1*h1);
 V9 g{s.x1*dh0,s.x1*dh1,s.x2*dh0,s.x2*dh1,dh0,dh1,h0*dz2,h1*dz2,dz2};
 return {loss,g};
}
static double dataset_loss(const V9&p){double l=0;for(const auto&s:data)l+=evaluate(s,p).loss;return l/data.size();}
static uint64_t fnv1a(const std::string&s){uint64_t h=14695981039346656037ull;for(unsigned char c:s){h^=c;h*=1099511628211ull;}return h;}
static int worker(int id,const std::string&out){
 if(id<0||id>=4)throw std::runtime_error("worker id must be 0..3");
 const auto r=evaluate(data.at(static_cast<size_t>(id)),initial);
 std::ofstream f(out);if(!f)throw std::runtime_error("cannot write gradient packet");
 f<<id<<" "<<std::setprecision(17)<<r.loss;for(double g:r.grad)f<<" "<<g;f<<"\n";
 std::cout<<"worker="<<id<<" forward=ok backprop=ok BCE="<<r.loss<<"\n";return 0;
}
static int aggregate(const std::string&dir,const std::string&out){
 V9 sum{};bool seen[4]={false,false,false,false};
 for(int n=0;n<4;++n){
  std::ifstream f(dir+"/neural-worker-"+std::to_string(n)+".txt");
  int id=-1;double loss=0;V9 g{};
  if(!(f>>id>>loss)||id<0||id>=4||seen[id])throw std::runtime_error("missing/invalid worker packet");
  for(double&v:g)if(!(f>>v))throw std::runtime_error("truncated gradient packet");
  seen[id]=true;for(size_t j=0;j<sum.size();++j)sum[j]+=g[j];
 }
 for(double&v:sum)v/=4.0;
 const double before=dataset_loss(initial),lr=1.0;V9 updated=initial;
 for(size_t j=0;j<updated.size();++j)updated[j]-=lr*sum[j];
 const double after=dataset_loss(updated);
 if(!(after<before))throw std::runtime_error("optimizer step did not reduce full-batch loss");
 std::string body="GAC\nformat_version=1\nengine=GravityNativeGDTE\nmodel_kind=mlp_2_2_1_xor_smoke\noptimizer=full_batch_sgd\nstep=1\nsamples=4\nworkers=4\nloss_before="+std::to_string(before)+"\nloss_after="+std::to_string(after)+"\nparameters=";
 for(size_t i=0;i<updated.size();++i){if(i)body+=",";body+=std::to_string(updated[i]);}body+="\n";
 std::ofstream f(out,std::ios::binary);if(!f)throw std::runtime_error("cannot write GAC checkpoint");
 f<<body<<"checksum_fnv1a64="<<std::hex<<fnv1a(body)<<"\n";
 std::cout<<std::setprecision(12)<<"workers=4 samples=4 forward=ok backprop=ok gradient_average=ok\nloss_before="<<before<<" loss_after="<<after<<" optimizer_step=PASS\ncheckpoint="<<out<<"\n";return 0;
}
int main(int argc,char**argv){try{
 if(argc==4&&std::string(argv[1])=="worker")return worker(std::stoi(argv[2]),argv[3]);
 if(argc==4&&std::string(argv[1])=="aggregate")return aggregate(argv[2],argv[3]);
 std::cerr<<"usage: neural_smoke worker <id> <packet> | aggregate <dir> <checkpoint.gac>\n";return 2;
 }catch(const std::exception&e){std::cerr<<"NEURAL TEST FAILED: "<<e.what()<<"\n";return 1;}}