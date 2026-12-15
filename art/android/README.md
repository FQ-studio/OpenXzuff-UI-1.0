# Android runtime interfaces

This module contains Android-specific runtime contracts that are not provided by Linux/POSIX alone:

- System properties and property callbacks.
- Platform API-level reporting.
- Runtime/application lifecycle hooks.
- Android logging and diagnostics adapter.
- Native library and JNI integration points.
- Future Binder-facing boundary (Binder service implementation is outside ART itself).

Framework services such as Activity Manager, Package Manager, Binder driver/service, graphics and audio are separate platform subsystems.
