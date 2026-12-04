#include <cuda_runtime.h>
#include <curand_kernel.h>

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#define CUDA_CHECK(call) do { \
    cudaError_t e = (call); \
    if (e != cudaSuccess) { \
        std::cerr << "CUDA_ERROR=" << cudaGetErrorString(e) << "\n"; \
        return 1; \
    } \
} while (0)

__global__ void initialize_normal(float* output, uint64_t count,
                                  uint64_t seed, float stddev) {
    const uint64_t i = static_cast<uint64_t>(blockIdx.x) * blockDim.x + threadIdx.x;
    if (i >= count) return;
    curandStatePhilox4_32_10_t state;
    curand_init(seed, i, 0, &state);
    output[i] = curand_normal(&state) * stddev;
}

static bool parse_u64(const char* text, uint64_t& value) {
    if (!text || !*text || *text == '-') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno || !end || *end) return false;
    value = static_cast<uint64_t>(parsed);
    return true;
}

int main(int argc, char** argv) {
    if (argc < 4 || argc > 5) {
        std::cerr << "usage: gravity_tensor_init OUTPUT.f32 ELEMENT_COUNT SEED [STDDEV]\n";
        return 2;
    }

    uint64_t count = 0, seed = 0;
    if (!parse_u64(argv[2], count) || !parse_u64(argv[3], seed) ||
        count == 0 || count > 600000000ULL) {
        std::cerr << "INPUT_ERROR=invalid element count or seed\n";
        return 2;
    }

    char* end = nullptr;
    const float stddev = argc == 5 ? std::strtof(argv[4], &end) : 0.02f;
    if ((argc == 5 && (!end || *end)) || !std::isfinite(stddev) ||
        stddev <= 0.0f || stddev > 1.0f) {
        std::cerr << "INPUT_ERROR=stddev must be finite and in (0, 1]\n";
        return 2;
    }

    if (count > std::numeric_limits<size_t>::max() / sizeof(float)) {
        std::cerr << "INPUT_ERROR=tensor byte size overflow\n";
        return 2;
    }
    const size_t bytes = static_cast<size_t>(count) * sizeof(float);

    int device = 0;
    CUDA_CHECK(cudaGetDevice(&device));
    cudaDeviceProp properties{};
    CUDA_CHECK(cudaGetDeviceProperties(&properties, device));
    std::cout << "CUDA_DEVICE=" << properties.name << "\n";
    std::cout << "TENSOR_ELEMENTS=" << count << "\n";
    std::cout << "TENSOR_BYTES=" << bytes << "\n";
    std::cout << "INITIALIZER=PHILOX_NORMAL_FP32\n";

    float* device_values = nullptr;
    CUDA_CHECK(cudaMalloc(&device_values, bytes));
    const uint64_t threads = 256;
    const uint64_t blocks64 = (count + threads - 1) / threads;
    if (blocks64 > static_cast<uint64_t>(std::numeric_limits<unsigned int>::max())) {
        cudaFree(device_values);
        std::cerr << "INPUT_ERROR=CUDA grid dimension overflow\n";
        return 2;
    }
    initialize_normal<<<static_cast<unsigned int>(blocks64), threads>>>(
        device_values, count, seed, stddev);
    cudaError_t launch = cudaGetLastError();
    if (launch != cudaSuccess) {
        cudaFree(device_values);
        std::cerr << "CUDA_LAUNCH_ERROR=" << cudaGetErrorString(launch) << "\n";
        return 1;
    }
    cudaError_t sync = cudaDeviceSynchronize();
    if (sync != cudaSuccess) {
        cudaFree(device_values);
        std::cerr << "CUDA_EXECUTION_ERROR=" << cudaGetErrorString(sync) << "\n";
        return 1;
    }

    const std::string output_path(argv[1]);
    const std::string temporary_path = output_path + ".partial";
    std::ofstream output(temporary_path, std::ios::binary | std::ios::trunc);
    if (!output) {
        cudaFree(device_values);
        std::cerr << "OUTPUT_ERROR=cannot open temporary output\n";
        return 1;
    }

    constexpr size_t chunk_elements = 1U << 18;
    std::vector<float> host_chunk(chunk_elements);
    uint64_t written = 0;
    double sum = 0.0;
    double sum_squares = 0.0;
    float minimum = std::numeric_limits<float>::infinity();
    float maximum = -std::numeric_limits<float>::infinity();

    while (written < count) {
        const size_t n = static_cast<size_t>(
            (count - written) < chunk_elements ? (count - written) : chunk_elements);
        CUDA_CHECK(cudaMemcpy(host_chunk.data(), device_values + written,
                              n * sizeof(float), cudaMemcpyDeviceToHost));
        for (size_t i = 0; i < n; ++i) {
            const float value = host_chunk[i];
            if (!std::isfinite(value)) {
                output.close();
                std::remove(temporary_path.c_str());
                cudaFree(device_values);
                std::cerr << "NUMERIC_ERROR=non-finite initialized value\n";
                return 1;
            }
            sum += value;
            sum_squares += static_cast<double>(value) * value;
            if (value < minimum) minimum = value;
            if (value > maximum) maximum = value;
        }
        output.write(reinterpret_cast<const char*>(host_chunk.data()),
                     static_cast<std::streamsize>(n * sizeof(float)));
        if (!output) {
            output.close();
            std::remove(temporary_path.c_str());
            cudaFree(device_values);
            std::cerr << "OUTPUT_ERROR=write failed\n";
            return 1;
        }
        written += n;
    }

    output.flush();
    output.close();
    cudaFree(device_values);
    if (written != count) {
        std::remove(temporary_path.c_str());
        std::cerr << "OUTPUT_ERROR=element count mismatch\n";
        return 1;
    }
    if (std::rename(temporary_path.c_str(), output_path.c_str()) != 0) {
        std::remove(temporary_path.c_str());
        std::cerr << "OUTPUT_ERROR=atomic rename failed\n";
        return 1;
    }

    const double mean = sum / static_cast<double>(count);
    const double variance = sum_squares / static_cast<double>(count) - mean * mean;
    std::cout << "INITIALIZED_ELEMENTS=" << written << "\n";
    std::cout << "INITIALIZER_MEAN=" << mean << "\n";
    std::cout << "INITIALIZER_MIN=" << minimum << "\n";
    std::cout << "INITIALIZER_MAX=" << maximum << "\n";
    std::cout << "INITIALIZER_STDDEV_TARGET=" << stddev << "\n";
    std::cout << "INITIALIZER_FINITE=PASS\n";
    std::cout << "GRAVITY_CUDA_TENSOR_INIT=PASS\n";
    std::cout << "OUTPUT=" << output_path << "\n";
    return 0;
}
