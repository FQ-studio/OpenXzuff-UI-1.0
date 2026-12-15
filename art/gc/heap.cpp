#include "art/gc/heap.h"
#include <algorithm>
#include <type_traits>
#include <unordered_set>

namespace art::gc {
Heap::Heap(std::size_t byte_limit) : byte_limit_(byte_limit) {}

std::size_t Heap::collect(const std::vector<Object*>& roots) noexcept {
    std::unordered_set<Object*> marked;
    std::vector<Object*> work;
    for (Object* root : roots) if (root && marked.insert(root).second) work.push_back(root);

    auto visit = [](void* context, Object* child) noexcept {
        auto* stack = static_cast<std::vector<Object*>*>(context);
        if (child) stack->push_back(child);
    };

    while (!work.empty()) {
        Object* current = work.back();
        work.pop_back();
        std::vector<Object*> children;
        current->visit_references(&children, [](void* ctx, Object* child) noexcept {
            auto* list = static_cast<std::vector<Object*>*>(ctx);
            if (child) list->push_back(child);
        });
        for (Object* child : children) {
            if (marked.insert(child).second) work.push_back(child);
        }
    }
    (void)visit;

    std::size_t reclaimed = 0;
    auto it = objects_.begin();
    while (it != objects_.end()) {
        if (!marked.contains(it->get())) {
            reclaimed += sizeof(**it);
            it = objects_.erase(it);
        } else ++it;
    }
    used_bytes_ = reclaimed > used_bytes_ ? 0 : used_bytes_ - reclaimed;
    return reclaimed;
}
} // namespace art::gc
