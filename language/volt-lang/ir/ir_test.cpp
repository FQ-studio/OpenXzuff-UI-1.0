#include "ir.hpp"

#include <cassert>

using namespace volt::ir;

int main() {
    Function valid{"main", {
        {Op::Constant, 1, Type::I32, 0, 0, 20},
        {Op::Constant, 2, Type::I32, 0, 0, 22},
        {Op::Add, 3, Type::I32, 1, 2, 0},
        {Op::Return, 0, Type::I32, 3, 0, 0}
    }};
    assert(verify(valid).valid());

    Function undefinedUse{"bad", {
        {Op::Add, 1, Type::I32, 7, 7, 0},
        {Op::Return, 0, Type::I32, 1, 0, 0}
    }};
    assert(!verify(undefinedUse).valid());

    Function duplicate{"bad", {
        {Op::Constant, 1, Type::I32, 0, 0, 1},
        {Op::Constant, 1, Type::I32, 0, 0, 2},
        {Op::Return, 0, Type::I32, 1, 0, 0}
    }};
    assert(!verify(duplicate).valid());

    Function missingReturn{"bad", {
        {Op::Constant, 1, Type::I32, 0, 0, 1}
    }};
    assert(!verify(missingReturn).valid());

    Function afterReturn{"bad", {
        {Op::Return, 0, Type::Invalid, 0, 0, 0},
        {Op::Constant, 1, Type::I32, 0, 0, 1}
    }};
    assert(!verify(afterReturn).valid());

    return 0;
}
