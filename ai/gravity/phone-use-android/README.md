# Gravity Phone Use Engine (Android)

Status: **initial source skeleton with Game Testing Mode launcher — not yet built, installed, or device-tested**.

Target: Android phones, with Redmi 14C / HyperOS 3 as an intended test device.

## Included
- Minimal Android application module.
- Accessibility service declaration and configuration.
- Shortcut to Android Accessibility settings.
- Game Testing Mode launcher profiles for Roblox, Free Fire / Free Fire MAX, and Mobile Legends.
- Exact-visible-text click helper, intended only for user-approved actions.

## Game Testing Mode
The launcher checks whether a supported game package is installed, then opens it using Android's launch intent. Package identifiers can differ by region, store version, or publisher update; verify them on the target phone if a game is not detected.

The launcher does **not** yet read gameplay frames, understand game state, or control a character. It is a test entry point for later, permission-based accessibility work.

## Game Agent foundation
- Game-agnostic observation and action proposal models are in `app/src/main/java/studio/fq/gravity/phoneuse/game/GameModels.kt`.
- `GameAgentCoordinator.kt` requires explicit approval for each proposed action and blocks public competitive automation.
- `GameBenchmarkScore.kt` records a preliminary score from controlled benchmark episodes.
- See `GAME_AGENT_BENCHMARK.md` for the fair-comparison protocol.

The included policy is only a weak plumbing baseline. It is not the trained Gravity AI and does not yet perceive or play any commercial game.

Initial testing scope:
- Launch the game and confirm it opens.
- Test UI observation and accessibility behavior where the game exposes accessible elements.
- Use training, solo, private, or developer test environments for future AI input experiments.
- Do not build auto-aim, recoil automation, auto-fire, anti-cheat evasion, or unattended competitive-play automation.

## Not implemented yet
- Gravity AI model / Agent connection.
- MediaProjection screen capture and foreground-service lifecycle.
- Voice input/output.
- Game-state vision and user-approved control pipeline.
- Trained game strategy policy and benchmark simulator.
- Task planner, permission manager, audit log, and safety confirmation UI.
- HyperOS-specific background behavior validation.
- Automated tests and GitHub Actions build verification.

## Build
Open this directory as an Android Gradle project in Android Studio with Android SDK 35 installed, then build the app module.

## Enable the service
Install the app, open it, select **Buka Tetapan Kebolehcapaian**, then enable **Gravity Phone Use** only after reviewing the permissions. Android may warn that accessibility services can inspect and interact with accessible UI.

## Safety
- No hidden screen recording or data transmission.
- Do not interact with passwords, payment screens, banking apps, or protected UI.
- Ask the user before consequential actions.
- Keep actions scoped to the user's explicit task.
- Do not claim device compatibility until tested on the actual HyperOS firmware.

## Next milestone
Build and install the launcher on Redmi 14C, verify each installed game opens, then add a user-visible approval flow and local-only UI inspection preview before connecting Gravity AI.
