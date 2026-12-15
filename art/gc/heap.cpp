#include "art/gc/heap.h"
#include <unordered_set>

namespace art::gc {
Heap::Heap(std::size_t byte_limit) : byte_limit_(byte_limit) {}

std::size_t Heap::collect(const std::vector<Object*>& roots) noexcept {
    std::unordered_set<Object*> marked;
    std::vector<Object*> work;
    for (Object* root : roots) {
        if (root && marked.insert(root).second) work.push_back(root);
    }

    struct TraceState {
        std::unordered_set<Object*>* marked;
        std::vector<Object*>* work;
    } state{&marked, &work};

    while (!work.empty()) {
        Object* current = work.back();
        work.pop_back();
        current->visit_references(&state, [](void* opaque, Object* child) noexcept {
            if (!child) return;
            auto* trace = static_cast<TraceState*>(opaque);
            if (trace->marked->insert(child).second) {
                trace->work->push_back(child);
            }
        });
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
