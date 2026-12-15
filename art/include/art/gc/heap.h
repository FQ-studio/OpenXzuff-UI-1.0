#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace art::gc {

struct Object {
    virtual ~Object() = default;
    virtual void visit_references(const void* /*visitor_context*/,
                                  void (* /*visitor*/)(void*, Object*)) const noexcept {}
};

class Heap final {
public:
    explicit Heap(std::size_t byte_limit);
    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    template<class T, class... Args>
    T* allocate(Args&&... args) {
        static_assert(std::is_base_of_v<Object, T>);
        if (used_bytes_ + sizeof(T) > byte_limit_) return nullptr;
        auto object = std::make_unique<T>(static_cast<Args&&>(args)...);
        T* raw = object.get();
        objects_.push_back(std::move(object));
        used_bytes_ += sizeof(T);
        return raw;
    }

    // Precise mark/sweep: callers provide every live root for this collection.
    std::size_t collect(const std::vector<Object*>& roots) noexcept;
    std::size_t used_bytes() const noexcept { return used_bytes_; }
    std::size_t object_count() const noexcept { return objects_.size(); }

private:
    std::size_t byte_limit_;
    std::size_t used_bytes_{0};
    std::vector<std::unique_ptr<Object>> objects_;
};

} // namespace art::gc
