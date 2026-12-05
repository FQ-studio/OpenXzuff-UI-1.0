# Gravity AI Game Agent — Benchmark Plan

## Goal
Measure whether Gravity AI can perceive a game state, choose a useful strategy, and improve through repeatable practice. A claim that Gravity AI beats another model is allowed only after comparable runs and recorded results.

## First target
Build a small deterministic 2D benchmark game/simulator before attempting commercial games. Each agent receives the same observations, map, starting resources, random seed, action budget, and time limit.

## Agent pipeline
1. **Observe:** obtain a permitted screenshot or structured state from the benchmark.
2. **Understand:** identify player state, objectives, hazards, and relevant UI.
3. **Plan:** produce a short action proposal with a reason and confidence.
4. **Approve:** require user approval for the first interactive prototype.
5. **Act:** execute only in training, solo, or private test environments through a documented input adapter.
6. **Evaluate:** record objective completion, deaths, survival time, decision latency, invalid actions, and safety violations.
7. **Improve:** update policy/data only after reviewing episode outcomes.

## Initial code
- `game/GameModels.kt`: normalized observations, action proposals, and a deliberately weak baseline policy.
- `game/GameAgentCoordinator.kt`: environment checks and one-action user approval gate.
- `game/GameBenchmarkScore.kt`: transparent preliminary score for controlled benchmark episodes.

The baseline policy is scaffolding, not a trained Gravity AI model. No screen vision, touch injection, reinforcement-learning training, or game-specific strategy model is implemented yet.

## Fair comparison against other AI agents
- Use the exact same benchmark game build and map seed.
- Give each agent the same observation fields and action set.
- Use equal wall-clock time, attempts, and tool permissions.
- Run at least 30 episodes per agent and report mean, median, variance, and completion rate.
- Publish raw episode logs and the benchmark version.
- Do not compare a human-assisted run against an autonomous run.

## Commercial games
Roblox, Free Fire, and Mobile Legends may be used for manual launch and compatibility checks. AI control experiments must stay within private experiences, solo/training modes, or other explicitly permitted environments. No anti-cheat bypass, stealth automation, auto-aim, recoil scripts, or unattended public-match play.

## Current status
Source scaffolding only. It has not yet been compiled, trained, or tested on the Redmi 14C / HyperOS 3.
