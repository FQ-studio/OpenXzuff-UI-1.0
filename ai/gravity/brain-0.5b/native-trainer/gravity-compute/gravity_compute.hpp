#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

namespace gravity::compute {
enum class StatusCode { ok = 0, invalid_argument, shape_mismatch, backend_error };
struct Status {
    StatusCode code{StatusCode::ok};
    std::string message{};
    [[nodiscard]] bool is_ok() const noexcept { return code == StatusCode::ok; }
    static Status success() { return {}; }
    static Status failure(StatusCode code, std::string message) {
        return Status{code, std::move(message)};
    }
};
struct ConstMatrix { const float* data{}; std::size_t rows{}, cols{}, stride{}; };
struct Matrix { float* data{}; std::size_t rows{}, cols{}, stride{}; };
struct ConstVector { const float* data{}; std::size_t size{}; };
struct Vector { float* data{}; std::size_t size{}; };
struct AdamWConfig {
    float learning_rate{1.0e-3f}, beta1{0.9f}, beta2{0.999f};
    float epsilon{1.0e-8f}, weight_decay{0.0f};
    float bias_correction1{1.0f}, bias_correction2{1.0f};
};
enum class BackendKind { cpu, cuda, xla_pjrt };

// One backend-neutral contract for Gravity Brain tensor operations.
class Backend {
public:
    virtual ~Backend() = default;
    [[nodiscard]] virtual BackendKind kind() const noexcept = 0;
    [[nodiscard]] virtual const char* name() const noexcept = 0;
    virtual Status matmul(ConstMatrix a, ConstMatrix b, Matrix out) = 0;
    virtual Status rmsnorm(ConstMatrix input, ConstVector scale, Matrix output,
                           float epsilon) = 0;
    virtual Status swiglu(ConstVector gate, ConstVector up, Vector output) = 0;
    virtual Status adamw(Vector parameters, ConstVector gradients,
                         Vector first_moment, Vector second_moment,
                         const AdamWConfig& config) = 0;
    virtual Status synchronize() = 0;
};

class ComputeEngine {
public:
    explicit ComputeEngine(Backend& backend) noexcept : backend_(backend) {}
    [[nodiscard]] BackendKind backend_kind() const noexcept { return backend_.kind(); }
    [[nodiscard]] const char* backend_name() const noexcept { return backend_.name(); }
    Status matmul(ConstMatrix a, ConstMatrix b, Matrix out) {
        return backend_.matmul(a, b, out);
    }
    Status rmsnorm(ConstMatrix input, ConstVector scale, Matrix output, float epsilon) {
        return backend_.rmsnorm(input, scale, output, epsilon);
    }
    Status swiglu(ConstVector gate, ConstVector up, Vector output) {
        return backend_.swiglu(gate, up, output);
    }
    Status adamw(Vector p, ConstVector g, Vector m, Vector v, const AdamWConfig& cfg) {
        return backend_.adamw(p, g, m, v, cfg);
    }
    Status synchronize() { return backend_.synchronize(); }
private:
    Backend& backend_;
};

// Deterministic reference backend; requires no accelerator runtime.
std::unique_ptr<Backend> make_cpu_backend();
} // namespace gravity::compute
