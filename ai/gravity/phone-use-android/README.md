# Gravity Phone Use Engine (Android)

Status: **initial source skeleton — not yet built, installed, or device-tested**.

Target: Android phones, with Redmi 14C / HyperOS 3 as an intended test device.

## Included
- Minimal Android application module.
- Accessibility service declaration and configuration.
- App screen with a shortcut to Android Accessibility settings.
- Exact-visible-text click helper, intended only for user-approved actions.

## Not implemented yet
- Gravity AI model / Agent connection.
- MediaProjection screen capture and foreground-service lifecycle.
- Voice input/output.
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
Add a user-visible approval flow and local-only UI inspection preview, then build and test on Redmi 14C before connecting Gravity AI.
