# OpenXzuff UI graphics boundary

The GUI layer is a user-space graphics subsystem. Its host-testable software framebuffer is separate from the hardware display driver and from OpenXzuff3D.

## Implemented GUI foundation

- `Framebuffer`: bounds-checked RGBA pixel buffer.
- `WindowManager`: window creation, closing, focus/z-order, move, resize, and point hit-testing.
- `Compositor`: software composition of desktop background, window borders, title bars, and client-area colors.
- `gui-compositor-test`: host-side regression coverage for window ordering, hit-testing, geometry changes, closing, and composition.

## Current limitations

This is the first functional compositor foundation, not a finished desktop shell. Text glyph rendering, pointer/keyboard event dispatch, decorations and controls, IPC-backed application surfaces, damage tracking, hardware display adapters, and the RV64 display path remain future integration work.

The framebuffer is still host memory. Passing host tests does not prove booting or display output on VisionFive 2 or other hardware.
