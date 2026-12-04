# Gravity Phone Use Engine (Android)

Status: **Android app prototype; build and device verification are tracked separately.** The current source is not a trained Gravity AI model.

Target test device: Redmi 14C / HyperOS 3 (not yet device-verified).

## Included
- Android application and AccessibilityService declaration.\n- A first offline response pipeline: arithmetic handling, local SQLite knowledge storage, and keyword-based RAG retrieval.\n- Chat UI connected to that local response pipeline, with an explicit fallback when no knowledge matches.
- Shortcut to Android Accessibility settings.
- Game launcher profiles for Roblox, Free Fire / Free Fire MAX, and Mobile Legends.
- Explicitly user-approved exact-visible-text click helper.
- Game-agent observation/action data types, conservative baseline policy, action-approval coordinator, and benchmark scoring.
- JVM 17 alignment and JUnit unit tests for the baseline policy, approval gate, public-competitive block, and benchmark safety flag.

## Current capability boundary
The app can launch supported games and exposes an initial Android accessibility bridge. The current source does **not** yet capture gameplay frames, interpret game scenes, control a character autonomously, or include a trained neural Gravity AI model. The new SQL/RAG pipeline is real local retrieval and deterministic response logic, not neural language-model inference. Its starter knowledge entries are bundled project notes; no 0.5B model weights are present. The baseline policy is deterministic test scaffolding, not machine learning.

## Verification
GitHub Actions runs unit tests before assembling the debug APK. A successful cloud build proves compilation and packaging only; it does not prove installation or compatibility on a physical Redmi / HyperOS device. The APK is published as a seven-day Actions artifact when the workflow succeeds.

## Planned work
1. Add a user-visible permission and consent screen.
2. Add opt-in local screen observation using Android MediaProjection with the required Android foreground-service lifecycle.
3. Implement a local perception pipeline and game-agnostic state representation.
4. Connect a trained Gravity Brain neural inference runtime and a trained strategy policy; the current Android SQL/RAG milestone is only the retrieval layer.
5. Train and evaluate only in a controlled simulator or other environments where automation is permitted.
6. Run repeatable benchmark episodes and publish metrics; do not label the model trained or "perfect" without reproducible evidence.
7. Test installation, accessibility behavior, battery use, and HyperOS background restrictions on the actual target phone.

## Safety
- No anti-cheat bypass, stealth automation, auto-aim, recoil scripts, or unattended public competitive play.
- Do not interact with passwords, payments, banking apps, or protected UI.
- Require user consent for screen capture and consequential actions.
- Keep screen data local unless the user explicitly approves another data flow.
- Do not claim game-specific automation is permitted without confirmation from the platform/game developer.

## Build
From this directory, use Android Gradle Plugin 8.7.3, Gradle 8.9, JDK 17, and Android SDK 35. Run `gradle :app:testDebugUnitTest :app:assembleDebug`.


## Gravity Brain 0.5B integration status

The Gravity Brain 0.5B architecture specification is maintained in `ai/gravity/brain-0.5b/`. No trained checkpoint or neural tokenizer is available yet, so this Android app currently runs its local deterministic arithmetic and SQLite keyword-RAG fallback. A debug APK built from this source is a test package for the app shell and fallback only; it must not be described as containing or running the trained 0.5B Brain. Native C++ GAIL integration and trained-model inference must be validated before claiming Brain-powered chat.
