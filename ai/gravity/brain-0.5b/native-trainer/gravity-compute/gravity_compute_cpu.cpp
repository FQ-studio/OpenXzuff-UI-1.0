#include "gravity_compute.hpp"
#include <cmath>
#include <string>
#include <utility>

namespace gravity::compute {
namespace {
Status validate_matrix(ConstMatrix v, const char* label) {
    if (!v.data || !v.rows || !v.cols || v.stride < v.cols)
        return Status::failure(StatusCode::invalid_argument, std::string(label) + ": invalid matrix view");
    return Status::success();
}
Status validate_matrix(Matrix v, const char* label) {
    if (!v.data || !v.rows || !v.cols || v.stride < v.cols)
        return Status::failure(StatusCode::invalid_argument, std::string(label) + ": invalid matrix view");
    return Status::success();
}
Status validate_vector(ConstVector v, const char* label) {
    if (!v.data || !v.size)
        return Status::failure(StatusCode::invalid_argument, std::string(label) + ": invalid vector view");
    return Status::success();
}
Status validate_vector(Vector v, const char* label) {
    if (!v.data || !v.size)
        return Status::failure(StatusCode::invalid_argument, std::string(label) + ": invalid vector view");
    return Status::success();
}
class CpuBackend final : public Backend {
public:
    BackendKind kind() const noexcept override { return BackendKind::cpu; }
    const char* name() const noexcept override { return "gravity-cpu-reference"; }

    Status matmul(ConstMatrix a, ConstMatrix b, Matrix out) override {
        if (auto s = validate_matrix(a, "A"); !s.is_ok()) return s;
        if (auto s = validate_matrix(b, "B"); !s.is_ok()) return s;
        if (auto s = validate_matrix(out, "output"); !s.is_ok()) return s;
        if (a.cols != b.rows || out.rows != a.rows || out.cols != b.cols)
            return Status::failure(StatusCode::shape_mismatch, "matmul expects A[M,K], B[K,N], output[M,N]");
        for (std::size_t i=0; i<a.rows; ++i)
            for (std::size_t j=0; j<b.cols; ++j) {
                float sum=0.0f;
                for (std::size_t k=0; k<a.cols; ++k)
                    sum += a.data[i*a.stride+k] * b.data[k*b.stride+j];
                out.data[i*out.stride+j]=sum;
            }
        return Status::success();
    }

    Status rmsnorm(ConstMatrix x, ConstVector scale, Matrix y, float epsilon) override {
        if (auto s=validate_matrix(x,"input"); !s.is_ok()) return s;
        if (auto s=validate_vector(scale,"scale"); !s.is_ok()) return s;
        if (auto s=validate_matrix(y,"output"); !s.is_ok()) return s;
        if (x.rows!=y.rows || x.cols!=y.cols || scale.size!=x.cols ||
            !(epsilon>0.0f) || !std::isfinite(epsilon))
            return Status::failure(StatusCode::shape_mismatch,"rmsnorm shape or epsilon is invalid");
        for (std::size_t r=0; r<x.rows; ++r) {
            double sum=0.0;
            for (std::size_t c=0; c<x.cols; ++c) {
                const double v=x.data[r*x.stride+c]; sum += v*v;
            }
            const float inv=1.0f/std::sqrt(static_cast<float>(sum/x.cols)+epsilon);
            for (std::size_t c=0; c<x.cols; ++c)
                y.data[r*y.stride+c]=x.data[r*x.stride+c]*inv*scale.data[c];
        }
        return Status::success();
    }

    Status swiglu(ConstVector gate, ConstVector up, Vector out) override {
        if (auto s=validate_vector(gate,"gate"); !s.is_ok()) return s;
        if (auto s=validate_vector(up,"up"); !s.is_ok()) return s;
        if (auto s=validate_vector(out,"output"); !s.is_ok()) return s;
        if (gate.size!=up.size || gate.size!=out.size)
            return Status::failure(StatusCode::shape_mismatch,"swiglu vectors must have equal lengths");
        for (std::size_t i=0; i<gate.size; ++i) {
            const float x=gate.data[i];
            const float sigmoid=x>=0.0f ? 1.0f/(1.0f+std::exp(-x))
                                         : std::exp(x)/(1.0f+std::exp(x));
            out.data[i]=(x*sigmoid)*up.data[i];
        }
        return Status::success();
    }

    Status adamw(Vector p, ConstVector g, Vector m, Vector v, const AdamWConfig& c) override {
        if (auto s=validate_vector(p,"parameters"); !s.is_ok()) return s;
        if (auto s=validate_vector(g,"gradients"); !s.is_ok()) return s;
        if (auto s=validate_vector(m,"first_moment"); !s.is_ok()) return s;
        if (auto s=validate_vector(v,"second_moment"); !s.is_ok()) return s;
        const auto n=p.size;
        if (g.size!=n || m.size!=n || v.size!=n || !(c.learning_rate>=0.0f) ||
            !(c.beta1>=0.0f && c.beta1<1.0f) || !(c.beta2>=0.0f && c.beta2<1.0f) ||
            !(c.epsilon>0.0f) || !(c.weight_decay>=0.0f) ||
            !(c.bias_correction1>0.0f) || !(c.bias_correction2>0.0f))
            return Status::failure(StatusCode::invalid_argument,"adamw sizes or hyperparameters are invalid");
        for (std::size_t i=0; i<n; ++i) {
            const float grad=g.data[i];
            const float mi=c.beta1*m.data[i]+(1.0f-c.beta1)*grad;
            const float vi=c.beta2*v.data[i]+(1.0f-c.beta2)*grad*grad;
            m.data[i]=mi; v.data[i]=vi;
            const float mh=mi/c.bias_correction1, vh=vi/c.bias_correction2;
            p.data[i]-=c.learning_rate*(mh/(std::sqrt(vh)+c.epsilon)+c.weight_decay*p.data[i]);
        }
        return Status::success();
    }
    Status synchronize() override { return Status::success(); }
};
} // namespace
std::unique_ptr<Backend> make_cpu_backend() { return std::make_unique<CpuBackend>(); }
} // namespace gravity::compute
