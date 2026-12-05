#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <vector>

struct Tensor {
    std::size_t rows, cols;
    std::vector<double> data;
    Tensor(std::size_t r,std::size_t c,double v=0.0):rows(r),cols(c),data(r*c,v){
        if(!r||!c)throw std::runtime_error("zero-sized tensor");
    }
    double& operator()(std::size_t r,std::size_t c){return data.at(r*cols+c);}
    double operator()(std::size_t r,std::size_t c)const{return data.at(r*cols+c);}
};
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static bool finite(const Tensor& x){for(double v:x.data)if(!std::isfinite(v))return false;return true;}

static Tensor rms_norm(const Tensor& x,const std::vector<double>& weight,double eps=1e-6){
    require(weight.size()==x.cols,"RMSNorm weight width mismatch");
    require(eps>0.0,"RMSNorm epsilon must be positive");
    Tensor y(x.rows,x.cols);
    for(std::size_t r=0;r<x.rows;++r){
        double mean_sq=0.0;
        for(std::size_t c=0;c<x.cols;++c)mean_sq+=x(r,c)*x(r,c);
        mean_sq/=static_cast<double>(x.cols);
        const double scale=1.0/std::sqrt(mean_sq+eps);
        for(std::size_t c=0;c<x.cols;++c)y(r,c)=x(r,c)*scale*weight[c];
    }
    return y;
}
static void apply_rope(Tensor& x,std::size_t heads,std::size_t head_dim){
    require(heads*head_dim==x.cols,"RoPE head layout mismatch");
    require(head_dim%2==0,"RoPE head dimension must be even");
    for(std::size_t pos=0;pos<x.rows;++pos)for(std::size_t h=0;h<heads;++h){
        const std::size_t base=h*head_dim;
        for(std::size_t pair=0;pair<head_dim/2;++pair){
            const double theta=std::pow(10000.0,-2.0*static_cast<double>(pair)/static_cast<double>(head_dim));
            const double angle=static_cast<double>(pos)*theta;
            const double cs=std::cos(angle),sn=std::sin(angle);
            const double a=x(pos,base+2*pair),b=x(pos,base+2*pair+1);
            x(pos,base+2*pair)=a*cs-b*sn;
            x(pos,base+2*pair+1)=a*sn+b*cs;
        }
    }
}
static Tensor grouped_query_attention(Tensor q,Tensor k,Tensor v,std::size_t q_heads,std::size_t kv_heads,std::size_t head_dim){
    require(q_heads>0&&kv_heads>0&&head_dim>0,"attention dimensions must be nonzero");
    require(q_heads%kv_heads==0,"query heads must be divisible by KV heads");
    require(q.cols==q_heads*head_dim,"query shape mismatch");
    require(k.cols==kv_heads*head_dim&&v.cols==kv_heads*head_dim,"key/value shape mismatch");
    require(k.rows==q.rows&&v.rows==q.rows,"sequence length mismatch");
    apply_rope(q,q_heads,head_dim);apply_rope(k,kv_heads,head_dim);
    Tensor out(q.rows,q.cols);
    const double scale=1.0/std::sqrt(static_cast<double>(head_dim));
    const std::size_t group=q_heads/kv_heads;
    for(std::size_t pos=0;pos<q.rows;++pos)for(std::size_t qh=0;qh<q_heads;++qh){
        const std::size_t kvh=qh/group;
        std::vector<double> scores(pos+1);
        double max_score=-INFINITY;
        for(std::size_t t=0;t<=pos;++t){
            double dot=0.0;
            for(std::size_t d=0;d<head_dim;++d)dot+=q(pos,qh*head_dim+d)*k(t,kvh*head_dim+d);
            scores[t]=dot*scale;max_score=std::max(max_score,scores[t]);
        }
        double denom=0.0;
        for(double& score:scores){score=std::exp(score-max_score);denom+=score;}
        require(denom>0.0&&std::isfinite(denom),"attention softmax invalid");
        for(std::size_t d=0;d<head_dim;++d){
            double value=0.0;
            for(std::size_t t=0;t<=pos;++t)value+=(scores[t]/denom)*v(t,kvh*head_dim+d);
            out(pos,qh*head_dim+d)=value;
        }
    }
    return out;
}
static Tensor swiglu(const Tensor& gate,const Tensor& up){
    require(gate.rows==up.rows&&gate.cols==up.cols,"SwiGLU shape mismatch");
    Tensor out(gate.rows,gate.cols);
    for(std::size_t i=0;i<out.data.size();++i){
        const double g=gate.data[i];
        const double silu=g/(1.0+std::exp(-g));
        out.data[i]=silu*up.data[i];
    }
    return out;
}
int main(){
    try{
        Tensor x(3,4);for(std::size_t i=0;i<x.data.size();++i)x.data[i]=0.1*static_cast<double>(i+1);
        std::vector<double> norm_weight(4,1.0);
        Tensor normalized=rms_norm(x,norm_weight);
        require(finite(normalized),"RMSNorm produced non-finite values");
        Tensor q(3,8),k(3,4),v(3,4);
        for(std::size_t i=0;i<q.data.size();++i)q.data[i]=0.03*static_cast<double>(i+1);
        for(std::size_t i=0;i<k.data.size();++i){k.data[i]=0.02*static_cast<double>(i+1);v.data[i]=0.04*static_cast<double>(i+1);}
        Tensor attention=grouped_query_attention(q,k,v,4,2,2);
        require(attention.rows==3&&attention.cols==8&&finite(attention),"GQA output invalid");
        Tensor v_future=v;for(std::size_t c=0;c<v.cols;++c)v_future(2,c)+=1000.0;
        Tensor causal=grouped_query_attention(q,k,v_future,4,2,2);
        for(std::size_t c=0;c<attention.cols;++c)
            require(std::abs(attention(0,c)-causal(0,c))<1e-12,"causal mask leaked future token");
        Tensor gate(2,3),up(2,3,2.0);
        for(std::size_t i=0;i<gate.data.size();++i)gate.data[i]=0.2*static_cast<double>(i)-0.4;
        Tensor ff=swiglu(gate,up);require(finite(ff),"SwiGLU produced non-finite values");
        bool rejected=false;try{(void)grouped_query_attention(q,k,v,3,2,2);}catch(const std::runtime_error&){rejected=true;}
        require(rejected,"invalid GQA head grouping was not rejected");
        std::cout<<"RMSNorm=PASS RoPE=PASS GQA=PASS causal_mask=PASS SwiGLU=PASS\n";
        std::cout<<"GQA_shape="<<attention.rows<<"x"<<attention.cols<<" future_token_invariance=PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"TRANSFORMER KERNEL TEST FAILED: "<<e.what()<<"\n";return 1;}
}