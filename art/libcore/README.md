# Java Core Library subset

Implement a documented subset in dependency order:

1. `java.lang.Object`, `Class`, `String`, `Throwable`, basic exceptions and primitive wrappers.
2. `java.lang.Thread`, `Runnable`, synchronization primitives and time abstractions.
3. Core `java.util` collections and iterators.
4. Basic `java.io` streams and file abstractions routed through GLCA.
5. Basic `java.net` interfaces routed through GLCA networking.

This is not full OpenJDK libcore. Every class and method must be tracked against the selected Android API compatibility level.
