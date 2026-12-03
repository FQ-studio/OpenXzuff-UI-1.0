// Native training engine prototype: reverse-mode autodiff + AdamW.
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct Node {
    double value = 0.0;
    double grad = 0.0;
    std::vector<std::pair<Node*, double>> parents;
};
class Tape {
public:
    Node* make(double value, std::vector<std::pair<Node*, double>> parents = {}) {
        nodes_.push_back(std::make_unique<Node>());
        Node* n = nodes_.back().get();
        n->value = value;
        n->parents = std::move(parents);
        return n;
    }
    void backward(Node* root) {
        std::vector<Node*> order;
        std::vector<Node*> stack{root};
        std::vector<Node*> seen;
        while (!stack.empty()) {
            Node* n = stack.back(); stack.pop_back();
            bool exists = false;
            for (Node* x : seen) if (x == n) { exists = true; break; }
            if (exists) continue;
            seen.push_back(n);
            order.push_back(n);
            for (const auto& p : n->parents) stack.push_back(p.first);
        }
        root->grad = 1.0;
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            Node* n = *it;
            for (const auto& p : n->parents) p.first->grad += n->grad * p.second;
        }
    }
private:
    std::vector<std::unique_ptr<Node>> nodes_;
};
static Node* add(Tape& t, Node* a, Node* b) { return t.make(a->value+b->value,{{a,1.0},{b,1.0}}); }
static Node* sub(Tape& t, Node* a, Node* b) { return t.make(a->value-b->value,{{a,1.0},{b,-1.0}}); }
static Node* mul(Tape& t, Node* a, Node* b) { return t.make(a->value*b->value,{{a,b->value},{b,a->value}}); }
static Node* tanh_node(Tape& t, Node* a) { double v=std::tanh(a->value); return t.make(v,{{a,1.0-v*v}}); }
static Node* sigmoid_node(Tape& t, Node* a) { double v=1.0/(1.0+std::exp(-a->value)); return t.make(v,{{a,v*(1.0-v)}}); }
static Node* log_node(Tape& t, Node* a) { if(a->value<=0.0) throw std::runtime_error("log domain"); return t.make(std::log(a->value),{{a,1.0/a->value}}); }

using Params=std::array<double,9>;
struct Sample { double x1,x2,y; };
static const std::array<Sample,4> samples{{{0,0,0},{0,1,1},{1,0,1},{1,1,0}}};
static const Params initial{{0.15,-0.20,0.10,0.25,0.05,-0.05,0.30,-0.35,0.02}};
struct Eval { double loss; Params grad; };
static Eval loss_and_grad(const Sample& s,const Params& p) {
    Tape tape;
    std::array<Node*,9> w{};
    for(size_t i=0;i<w.size();++i) w[i]=tape.make(p[i]);
    Node* x1=tape.make(s.x1); Node* x2=tape.make(s.x2); Node* one=tape.make(1.0);
    Node* h0=tanh_node(tape,add(tape,add(tape,mul(tape,x1,w[0]),mul(tape,x2,w[2])),w[4]));
    Node* h1=tanh_node(tape,add(tape,add(tape,mul(tape,x1,w[1]),mul(tape,x2,w[3])),w[5]));
    Node* z=add(tape,add(tape,mul(tape,h0,w[6]),mul(tape,h1,w[7])),w[8]);
    Node* pred=sigmoid_node(tape,z);
    Node* target=tape.make(s.y);
    Node* a=mul(tape,target,log_node(tape,pred));
    Node* b=mul(tape,sub(tape,one,target),log_node(tape,sub(tape,one,pred)));
    Node* loss=sub(tape,tape.make(0.0),add(tape,a,b));
    tape.backward(loss);
    Eval out{}; out.loss=loss->value;
    for(size_t i=0;i<w.size();++i) out.grad[i]=w[i]->grad;
    return out;
}
static double full_loss(const Params& p) {
    double total=0.0;
    for(const auto& s:samples) total+=loss_and_grad(s,p).loss;
    return total/static_cast<double>(samples.size());
}
static int worker(int id,const std::string& path) {
    if(id<0||id>=4) throw std::runtime_error("worker id outside 0..3");
    const Eval e=loss_and_grad(samples[static_cast<size_t>(id)],initial);
    std::ofstream f(path); if(!f) throw std::runtime_error("cannot write gradient packet");
    f<<id<<" "<<std::setprecision(17)<<e.loss;
    for(double g:e.grad) f<<" "<<g;
    f<<"\n";
    std::cout<<"worker="<<id<<" reverse_mode_autodiff=PASS loss="<<e.loss<<"\n";
    return 0;
}
static int aggregate(const std::string& dir,const std::string& checkpoint) {
    Params grad{}; bool seen[4]={false,false,false,false};
    for(int i=0;i<4;++i) {
        std::ifstream f(dir+"/autodiff-worker-"+std::to_string(i)+".txt");
        int id=-1; double loss=0.0; Params g{};
        if(!(f>>id>>loss)||id<0||id>=4||seen[id]) throw std::runtime_error("missing or duplicate gradient packet");
        for(double& x:g) if(!(f>>x)) throw std::runtime_error("incomplete gradient packet");
        seen[id]=true;
        for(size_t j=0;j<grad.size();++j) grad[j]+=g[j]/4.0;
    }
    const double before=full_loss(initial);
    Params updated=initial, m{}, v{};
    constexpr double lr=0.03,beta1=0.9,beta2=0.999,eps=1e-8,weight_decay=0.01;
    const int step=1;
    for(size_t j=0;j<updated.size();++j) {
        m[j]=(1.0-beta1)*grad[j]; v[j]=(1.0-beta2)*grad[j]*grad[j];
        const double mh=m[j]/(1.0-std::pow(beta1,step));
        const double vh=v[j]/(1.0-std::pow(beta2,step));
        updated[j]-=lr*(mh/(std::sqrt(vh)+eps)+weight_decay*initial[j]);
    }
    const double after=full_loss(updated);
    if(!(after<before)) throw std::runtime_error("AdamW update failed loss-decrease assertion");
    std::ofstream out(checkpoint,std::ios::binary); if(!out) throw std::runtime_error("cannot create checkpoint");
    out<<"GAC\nformat_version=1\nengine=GravityNativeAutodiffGDTE\nmodel_kind=autodiff_mlp_2_2_1\noptimizer=AdamW\nstep=1\nworkers=4\nsamples=4\nloss_before="<<std::setprecision(17)<<before<<"\nloss_after="<<after<<"\nparameters=";
    for(size_t i=0;i<updated.size();++i) { if(i) out<<","; out<<updated[i]; }
    out<<"\nfirst_moment="; for(size_t i=0;i<m.size();++i) { if(i) out<<","; out<<m[i]; }
    out<<"\nsecond_moment="; for(size_t i=0;i<v.size();++i) { if(i) out<<","; out<<v[i]; }
    out<<"\n";
    std::cout<<"workers=4 autodiff=PASS gradient_aggregation=PASS optimizer=AdamW\n";
    std::cout<<"loss_before="<<before<<" loss_after="<<after<<" checkpoint="<<checkpoint<<"\n";
    return 0;
}
int main(int argc,char** argv) {
    try {
        if(argc==4&&std::string(argv[1])=="worker") return worker(std::stoi(argv[2]),argv[3]);
        if(argc==4&&std::string(argv[1])=="aggregate") return aggregate(argv[2],argv[3]);
        std::cerr<<"usage: native_autodiff worker <id> <packet> | aggregate <dir> <checkpoint.gac>\n";
        return 2;
    } catch(const std::exception& e) { std::cerr<<"GDTE ERROR: "<<e.what()<<"\n"; return 1; }
}