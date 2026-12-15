# Managed garbage collector

Planned design:

- Managed heap with explicit object headers and alignment.
- Allocation API and out-of-memory behavior.
- Root discovery from VM stacks, registers, globals and JNI handles.
- Precise tracing collector for the initial implementation.
- Write barriers before generational or concurrent collection is considered.
- Weak/global/local JNI reference handling.

DEX object allocation must remain disabled until roots and object references can be enumerated safely. A placeholder allocator is not a garbage collector.
