#include "builder.hpp"
#include "format.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

bool expect(bool condition, const char* message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

template <typename Callable>
bool throws(Callable&& callable) {
    try {
        callable();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

} // namespace

int main() {
    using namespace volt::ir;
    bool ok = true;

    FunctionBuilder builder("main");
    const ValueId twenty = builder.constant(Type::I32, 20);
    const ValueId twentyTwo = builder.constant(Type::I32, 22);
    const ValueId sum = builder.binary(Op::Add, Type::I32, twenty, twentyTwo);
    builder.returnValue(Type::I32, sum);
    const Function function = builder.finish();

    ok &= expect(verify(function).valid(), "builder output must pass the IR verifier");
    ok &= expect(function.instructions.size() == 4, "builder must emit three values and one return");
    ok &= expect(function.instructions[0].result == 1 && function.instructions[2].result == 3,
                  "SSA IDs must be monotonic and nonzero");
    ok &= expect(format(function) ==
        "func main {\n"
        "  %1 = const i32 20\n"
        "  %2 = const i32 22\n"
        "  %3 = add i32 %1, %2\n"
        "  ret i32 %3\n"
        "}\n", "formatter output must be stable");

    FunctionBuilder voidFunction("shutdown");
    voidFunction.returnVoid();
    ok &= expect(verify(voidFunction.finish()).valid(), "void return must produce valid IR");

    FunctionBuilder noReturn("missing_return");
    (void)noReturn.constant(Type::I8, 1);
    ok &= expect(throws([&] { (void)noReturn.finish(); }),
                 "finish must reject functions without a return");

    FunctionBuilder typeMismatch("bad_type");
    const ValueId narrow = typeMismatch.constant(Type::I8, 1);
    ok &= expect(throws([&] { (void)typeMismatch.negate(Type::I32, narrow); }),
                 "builder must reject mismatched operand types");

    FunctionBuilder afterReturn("closed");
    afterReturn.returnVoid();
    ok &= expect(throws([&] { (void)afterReturn.constant(Type::I32, 7); }),
                 "builder must reject instructions after return");

    FunctionBuilder badOperation("bad_operation");
    const ValueId lhs = badOperation.constant(Type::I32, 1);
    ok &= expect(throws([&] { (void)badOperation.binary(Op::Negate, Type::I32, lhs, lhs); }),
                 "binary builder must reject non-binary operations");

    return ok ? 0 : 1;
}
