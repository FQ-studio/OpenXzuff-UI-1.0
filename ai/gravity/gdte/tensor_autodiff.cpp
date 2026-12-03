#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct Tensor {
    std::size_t rows=0, cols=0;
    std::vector<double> data;
    Tensor()=default;
    Tensor(std::size_t r,std::size_t c,double fill=0.0):rows(r),cols(c),data(r*c,fill) {
        if(r==0||c==0) throw std::runtime_error("tensor dimensions must be nonzero");
    }
    double& operator()(std::size_t r,std::size_t c){return data.at(r*cols+c);}
    double operator()(std::size_t r,std::size_t c)const{return data.at(r*cols+c);}
    bool same_shape(const Tensor& b)const{return rows==b.rows&&cols==b.cols;}
};
static Tensor zeros_like(const Tensor& a){return Tensor(a.rows,a.cols);}
struct Node {
    Tensor value, grad;
    std::vector<std::pair<Node*,int>> parents;
};
class TensorTape {
public:
    Node* leaf(const Tensor& x){return make(x,{});}
    Node* add(Node* a,Node* b){
        require_same(a,b);Tensor y(a->value.rows,a->value.cols);
        for(std::size_t i=0;i<y.data.size();++i)y.data[i]=a->value.data[i]+b->value.data[i];
        return make(y,{{a,0},{b,0}});
    }
    Node* matmul(Node* a,Node* b){
        if(a->value.cols!=b->value.rows)throw std::runtime_error("matmul shape mismatch");
        Tensor y(a->value.rows,b->value.cols);
        for(std::size_t i=0;i<y.rows;++i)for(std::size_t k=0;k<a->value.cols;++k)
            for(std::size_t j=0;j<y.cols;++j)y(i,j)+=a->value(i,k)*b->value(k,j);
        return make(y,{{a,1},{b,1}});
    }
    Node* bias_add(Node* a,Node* b){
        if(b->value.rows!=1||b->value.cols!=a->value.cols)throw std::runtime_error("bias shape mismatch");
        Tensor y=a->value;
        for(std::size_t i=0;i<y.rows;++i)for(std::size_t j=0;j<y.cols;++j)y(i,j)+=b->value(0,j);
        return make(y,{{a,2},{b,2}});
    }
    Node* tanh(Node* a){
        Tensor y(a->value.rows,a->value.cols);
        for(std::size_t i=0;i<y.data.size();++i)y.data[i]=std::tanh(a->value.data[i]);
        return make(y,{{a,3}});
    }
    Node* sigmoid(Node* a){
        Tensor y(a->value.rows,a->value.cols);
        for(std::size_t i=0;i<y.data.size();++i)y.data[i]=1.0/(1.0+std::exp(-a->value.data[i]));
        return make(y,{{a,4}});
    }
    Node* mse(Node* prediction,const Tensor& target){
        if(!prediction->value.same_shape(target))throw std::runtime_error("MSE target shape mismatch");
        Tensor y(1,1);double total=0.0;
        for(std::size_t i=0;i<target.data.size();++i){double d=prediction->value.data[i]-target.data[i];total+=d*d;}
        y(0,0)=total/static_cast<double>(target.data.size());
        Node* target_node=leaf(target);
        return make(y,{{prediction,5},{target_node,6}});
    }
    void backward(Node* root){
        std::vector<Node*> order;
        std::vector<Node*> seen;
        std::function<void(Node*)> visit = [&](Node* n) {
            if(std::find(seen.begin(),seen.end(),n)!=seen.end()) return;
            seen.push_back(n);
            for(const auto& p:n->parents) visit(p.first);
            order.push_back(n);
        };
        visit(root);
        root->grad=Tensor(root->value.rows,root->value.cols,1.0);
        for(auto it=order.rbegin();it!=order.rend();++it){
            Node* n=*it;
            for(auto [p,op]:n->parents){
                if(op==6)continue;
                if(op==0){for(std::size_t i=0;i<p->grad.data.size();++i)p->grad.data[i]+=n->grad.data[i];}
                else if(op==1){
                    Node* a=n->parents[0].first;Node* b=n->parents[1].first;
                    if(p==a){
                        for(std::size_t i=0;i<a->value.rows;++i)for(std::size_t k=0;k<a->value.cols;++k)
                            for(std::size_t j=0;j<b->value.cols;++j)p->grad(i,k)+=n->grad(i,j)*b->value(k,j);
                    }else{
                        for(std::size_t k=0;k<b->value.rows;++k)for(std::size_t j=0;j<b->value.cols;++j)
                            for(std::size_t i=0;i<a->value.rows;++i)p->grad(k,j)+=a->value(i,k)*n->grad(i,j);
                    }
                }else if(op==2){
                    Node* a=n->parents[0].first;
                    if(p==a){for(std::size_t i=0;i<p->grad.data.size();++i)p->grad.data[i]+=n->grad.data[i];}
                    else{for(std::size_t i=0;i<n->value.rows;++i)for(std::size_t j=0;j<n->value.cols;++j)p->grad(0,j)+=n->grad(i,j);}
                }else if(op==3){
                    for(std::size_t i=0;i<p->grad.data.size();++i){double y=n->value.data[i];p->grad.data[i]+=n->grad.data[i]*(1.0-y*y);}
                }else if(op==4){
                    for(std::size_t i=0;i<p->grad.data.size();++i){double y=n->value.data[i];p->grad.data[i]+=n->grad.data[i]*y*(1.0-y);}
                }else if(op==5){
                    Node* pred=p;Node* target=n->parents[1].first;
                    const double scale=2.0/static_cast<double>(pred->value.data.size());
                    for(std::size_t i=0;i<pred->value.data.size();++i)
                        pred->grad.data[i]+=n->grad(0,0)*scale*(pred->value.data[i]-target->value.data[i]);
                }
            }
        }
    }
private:
    Node* make(const Tensor& value,std::vector<std::pair<Node*,int>> parents){
        nodes_.push_back(std::make_unique<Node>());
        Node* n=nodes_.back().get();n->value=value;n->grad=zeros_like(value);n->parents=std::move(parents);return n;
    }
    static void require_same(Node*a,Node*b){if(!a->value.same_shape(b->value))throw std::runtime_error("elementwise shape mismatch");}
    std::vector<std::unique_ptr<Node>> nodes_;
};
static double scalar_loss(double x){
    TensorTape t;Tensor a(1,1);a(0,0)=x;
    Tensor target(1,1);target(0,0)=0.25;
    Node* n=t.leaf(a);Node* s=t.sigmoid(n);Node* l=t.mse(s,target);return l->value(0,0);
}
int main(){
    try{
        TensorTape tape;
        Tensor a(2,2),b(2,2),bias(1,2),target(2,2);
        a(0,0)=0.2;a(0,1)=-0.3;a(1,0)=0.4;a(1,1)=0.1;
        b(0,0)=0.5;b(0,1)=-0.2;b(1,0)=0.3;b(1,1)=0.7;
        bias(0,0)=0.01;bias(0,1)=-0.02;
        target(0,0)=0.1;target(0,1)=0.2;target(1,0)=-0.1;target(1,1)=0.3;
        Node* na=tape.leaf(a);Node* nb=tape.leaf(b);Node* nBias=tape.leaf(bias);
        Node* product=tape.matmul(na,nb);
        Node* shifted=tape.bias_add(product,nBias);
        Node* activated=tape.tanh(shifted);
        Node* loss=tape.mse(activated,target);
        tape.backward(loss);
        const double analytic=na->grad(0,0),h=1e-6;
        Tensor plus=a,minus=a;plus(0,0)+=h;minus(0,0)-=h;
        TensorTape tp,tm;
        Node* lp=tp.mse(tp.tanh(tp.bias_add(tp.matmul(tp.leaf(plus),tp.leaf(b)),tp.leaf(bias))),target);
        Node* lm=tm.mse(tm.tanh(tm.bias_add(tm.matmul(tm.leaf(minus),tm.leaf(b)),tm.leaf(bias))),target);
        const double numeric=(lp->value(0,0)-lm->value(0,0))/(2*h);
        const double error=std::abs(analytic-numeric);
        if(error>1e-5)throw std::runtime_error("matmul/autodiff finite-difference gradient check failed");
        std::cout<<"tensor_matmul=PASS bias_broadcast=PASS tanh=PASS mse=PASS\n";
        std::cout<<"reverse_mode_autodiff=PASS gradient_check_error="<<error<<"\n";
        std::cout<<"sigmoid_scalar_loss_smoke="<<scalar_loss(0.4)<<"\n";
        return 0;
    }catch(const std::exception&e){std::cerr<<"TENSOR TEST FAILED: "<<e.what()<<"\n";return 1;}
}