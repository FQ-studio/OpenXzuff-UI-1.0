#include "gravity/ai/system_control.hpp"

#include <mutex>
#include <utility>

namespace gravity::ai {
namespace {

struct RuntimeState {
    std::mutex mutex;
    ControlHooks hooks;
    Observation observation;
    AssistPlan plan;
    bool has_observation{false};
    bool has_plan{false};
    bool execution_authorized{false};
};

RuntimeState& runtime_state() {
    static RuntimeState state;
    return state;
}

} // namespace

bool gravity_configure_control(ControlHooks hooks) {
    if (!hooks.observe && !hooks.assist && !hooks.execute && !hooks.optimize) {
        return false;
    }

    auto& state = runtime_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.hooks = std::move(hooks);
    state.observation = {};
    state.plan = {};
    state.has_observation = false;
    state.has_plan = false;
    state.execution_authorized = false;
    return true;
}

void gravity_reset_control() {
    auto& state = runtime_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.hooks = {};
    state.observation = {};
    state.plan = {};
    state.has_observation = false;
    state.has_plan = false;
    state.execution_authorized = false;
}

bool gravity_authorize_execution() {
    auto& state = runtime_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.has_plan || !state.plan.ready || !state.hooks.execute) {
        return false;
    }
    state.execution_authorized = true;
    return true;
}

Observation gravity_observe() {
    std::function<Observation()> handler;
    {
        auto& state = runtime_state();
        std::lock_guard<std::mutex> lock(state.mutex);
        handler = state.hooks.observe;
    }

    if (!handler) {
        return {false, {}, {}, "observe hook is not configured"};
    }

    Observation result;
    try {
        result = handler();
    } catch (...) {
        result.error = "observe hook failed with an exception";
    }

    auto& state = runtime_state();
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.observation = result;
        state.has_observation = result.available && result.error.empty();
        state.plan = {};
        state.has_plan = false;
        state.execution_authorized = false;
    }
    return result;
}

AssistPlan gravity_Assist() {
    std::function<AssistPlan(const Observation&)> handler;
    Observation observation;
    {
        auto& state = runtime_state();
        std::lock_guard<std::mutex> lock(state.mutex);
        handler = state.hooks.assist;
        if (state.has_observation) {
            observation = state.observation;
        }
    }

    if (!handler) {
        return {false, {}, {}, "assist hook is not configured"};
    }
    if (!observation.available) {
        return {false, {}, {}, "no valid observation; call gravity_observe() first"};
    }

    AssistPlan result;
    try {
        result = handler(observation);
    } catch (...) {
        result.error = "assist hook failed with an exception";
    }

    auto& state = runtime_state();
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.plan = result;
        state.has_plan = result.ready && result.error.empty();
        state.execution_authorized = false;
    }
    return result;
}

ExecutionResult gravity_execute() {
    std::function<ExecutionResult(const AssistPlan&)> handler;
    AssistPlan plan;
    {
        auto& state = runtime_state();
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.hooks.execute) {
            return {false, {}, "execute hook is not configured"};
        }
        if (!state.has_plan || !state.plan.ready) {
            return {false, {}, "no valid pending plan; call gravity_Assist() first"};
        }
        if (!state.execution_authorized) {
            return {false, {}, "user approval required; confirm the displayed plan first"};
        }

        handler = state.hooks.execute;
        plan = state.plan;

        // Consume the approval and plan before calling platform code. This
        // prevents accidental replay and keeps callbacks outside the mutex.
        state.execution_authorized = false;
        state.has_plan = false;
        state.plan = {};
    }

    try {
        return handler(plan);
    } catch (...) {
        return {false, {}, "execute hook failed with an exception"};
    }
}

OptimizationReport gravity_optimize() {
    std::function<OptimizationReport()> handler;
    {
        auto& state = runtime_state();
        std::lock_guard<std::mutex> lock(state.mutex);
        handler = state.hooks.optimize;
    }

    if (!handler) {
        return {false, {}, "optimize hook is not configured"};
    }

    try {
        return handler();
    } catch (...) {
        return {false, {}, "optimize hook failed with an exception"};
    }
}

} // namespace gravity::ai
