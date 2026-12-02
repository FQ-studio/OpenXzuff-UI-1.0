#pragma once

#include <functional>
#include <string>

namespace gravity::ai {

// Results are deliberately descriptive: an absent backend is reported as
// unavailable rather than pretending that an OS action was performed.
struct Observation {
    bool available{false};
    std::string source;
    std::string details;
    std::string error;
};

struct AssistPlan {
    bool ready{false};
    std::string action;
    std::string rationale;
    std::string error;
};

struct ExecutionResult {
    bool executed{false};
    std::string message;
    std::string error;
};

struct OptimizationReport {
    bool optimized{false};
    std::string message;
    std::string error;
};

// Platform/UI subsystems provide these hooks. The Gravity AI API does not
// directly inject input, patch binaries, or modify protected system state.
struct ControlHooks {
    std::function<Observation()> observe;
    std::function<AssistPlan(const Observation&)> assist;
    std::function<ExecutionResult(const AssistPlan&)> execute;
    std::function<OptimizationReport()> optimize;
};

// Install or replace platform hooks. At least one hook must be supplied.
// Reconfiguration clears any pending plan and one-shot execution approval.
bool gravity_configure_control(ControlHooks hooks);
void gravity_reset_control();

// Called only by a trusted UI confirmation handler after the user approves
// the currently displayed pending plan. Approval is one-shot.
bool gravity_authorize_execution();

// The four public Gravity AI system-control APIs.
Observation gravity_observe();
AssistPlan gravity_Assist();
ExecutionResult gravity_execute();
OptimizationReport gravity_optimize();

} // namespace gravity::ai
