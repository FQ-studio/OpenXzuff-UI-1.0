#pragma once
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace art::gc {
class Object {
public:
    virtual ~Object() = default;
    virtual void visit_references(void* context, void (*visitor)(void*, Object*)) const noexcept {
        (void)context; (void)visitor;
    }
};

class Heap final {
public:
    explicit Heap(std::size_t byte_limit);
    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    template<class T, class... Args>
    T* allocate(Args&&... args) {
        static_assert(std::is_base_of_v<Object, T>);
        if (sizeof(T) > byte_limit_ - used_bytes_) return nullptr;
        auto object = std::make_unique<T>(std::forward<Args>(args)...);
        T* raw = object.get();
        objects_.push_back(Allocation{std::move(object), sizeof(T)});
        used_bytes_ += sizeof(T);
        return raw;
    }

    // Precise mark/sweep. The caller must provide all VM/JNI roots.
    std::size_t collect(const std::vector<Object*>& roots) noexcept;
    std::size_t used_bytes() const noexcept { return used_bytes_; }
    std::size_t object_count() const noexcept { return objects_.size(); }

private:
    struct Allocation {
        std::unique_ptr<Object> object;
        std::size_t bytes;
    };
    std::size_t byte_limit_;
    std::size_t used_bytes_{0};
    std::vector<Allocation> objects_;
};
} // namespace art::gc
