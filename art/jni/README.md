# JNI subsystem

Planned components:

- JNI primitive/reference types and stable `JNIEnv` function table.
- Native method registration and lookup.
- Local/global/weak reference tables integrated with GC roots.
- Exception propagation between managed and native frames.
- String, array and direct-buffer access rules.
- Native library loading through the RV64 ELF linker.

JNI must not be marked enabled in RuntimeOptions until the ABI, reference lifetime rules and exception behavior are implemented and tested.
