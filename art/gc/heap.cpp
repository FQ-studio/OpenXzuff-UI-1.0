#include "art/gc/heap.h"
#include <unordered_set>

namespace art::gc {
Heap::Heap(std::size_t byte_limit) : byte_limit_(byte_limit) {}

std::size_t Heap::collect(const std::vector<Object*>& roots) noexcept {
    std::unordered_set<Object*> marked;
    std::vector<Object*> work;
    for (Object* root : roots) if (root && marked.insert(root).second) work.push_back(root);

    while (!work.empty()) {
        Object* current = work.back();
        work.pop_back();
        current->visit_references(&work, [](void* context, Object* child) noexcept {
            auto* stack = static_cast<std::vector<Object*>*>(context);
            if (child) stack->push_back(child);
        });
        // Mark on pop as well, so cycles terminate.
        for (Object* child : work) {
            if (child) marked.insert(child);
        }
    }

    std::size_t reclaimed = 0;
    auto it = objects_.begin();
    while (it != objects_.end()) {
        if (!marked.contains(it->object.get())) {
            reclaimed += it->bytes;
            it = objects_.erase(it);
        } else {
            ++it;
        }
    }
    used_bytes_ -= reclaimed;
    return reclaimed;
}
} // namespace art::gc
