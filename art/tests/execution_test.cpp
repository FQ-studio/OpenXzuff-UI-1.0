#include "art/dex/interpreter.h"
#include "art/gc/heap.h"
#include "art/libcore/string.h"
#include <vector>

class Node final : public art::gc::Object {
public:
    art::gc::Object* child{nullptr};
    void visit_references(const void* context, void (*visitor)(void*, art::gc::Object*)) const noexcept override {
        visitor(const_cast<void*>(context), child);
    }
};

int main() {
    // const/4 v0, 5; const/4 v1, 3; add-int v2, v0, v1; return v2
    const std::uint16_t code[] = {
        0x5012, 0x3012, 0x0290, 0x0002, 0x000f
    };
    const auto result = art::dex::execute(code, 3);
    if (!result || result.value != 8) return 1;

    art::gc::Heap heap(1024);
    auto* root = heap.allocate<Node>();
    auto* child = heap.allocate<Node>();
    auto* garbage = heap.allocate<Node>();
    if (!root || !child || !garbage) return 2;
    root->child = child;
    const auto reclaimed = heap.collect({root});
    if (heap.object_count() != 2 || reclaimed == 0) return 3;

    auto* text = heap.allocate<art::libcore::String>("OpenXzuff");
    if (!text || text->utf8() != "OpenXzuff") return 4;
    return 0;
}
