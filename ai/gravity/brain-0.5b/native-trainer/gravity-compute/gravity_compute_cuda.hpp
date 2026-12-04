#pragma once
#include "gravity_compute.hpp"
namespace gravity::compute {
// Buffers passed through the current GCA contract are host-resident.
// This first CUDA adapter stages them to device memory per operation.
std::unique_ptr<Backend> make_cuda_backend();
}
