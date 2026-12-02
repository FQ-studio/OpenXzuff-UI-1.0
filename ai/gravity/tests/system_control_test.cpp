#include "gravity/ai/system_control.hpp"

#include <cassert>
#include <iostream>
#include <utility>

int main() {
    using namespace gravity::ai;

    gravity_reset_control();
    assert(!gravity_configure_control({}));
    assert(!gravity_observe().available);
    assert(!gravity_Assist().ready);
    assert(!gravity_execute().executed);
    assert(!gravity_optimize().optimized);

    int execute_calls = 0;
    ControlHooks hooks;
    hooks.observe = [] {
        return Observation{true, "test-backend", "test system state", {}};
    };
    hooks.assist = [](const Observation& observation) {
        assert(observation.source == "test-backend");
        return AssistPlan{true, "open a harmless test panel",
                          "requested by the test", {}};
    };
    hooks.execute = [&execute_calls](const AssistPlan& plan) {
        assert(plan.action == "open a harmless test panel");
        ++execute_calls;
        return ExecutionResult{true, "test action completed", {}};
    };
    hooks.optimize = [] {
        return OptimizationReport{true, "test optimization applied", {}};
    };

    assert(gravity_configure_control(std::move(hooks)));

    const auto observation = gravity_observe();
    assert(observation.available);
    assert(observation.source == "test-backend");

    const auto plan = gravity_Assist();
    assert(plan.ready);
    assert(plan.action == "open a harmless test panel");

    // Execute must fail closed until the trusted UI explicitly authorizes it.
    const auto denied = gravity_execute();
    assert(!denied.executed);
    assert(denied.error.find("approval required") != std::string::npos);
    assert(execute_calls == 0);

    assert(gravity_authorize_execution());
    const auto executed = gravity_execute();
    assert(executed.executed);
    assert(execute_calls == 1);

    // Approval is one-shot; a second execution cannot replay the old plan.
    assert(!gravity_execute().executed);
    assert(execute_calls == 1);

    const auto optimized = gravity_optimize();
    assert(optimized.optimized);

    gravity_reset_control();
    assert(!gravity_authorize_execution());
    assert(!gravity_observe().available);

    std::cout << "Gravity AI system-control API tests passed\n";
    return 0;
}
