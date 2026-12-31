# Volt Lang on Android (Termux) — Quick Start

This guide builds the **host-side Volt Lang tools** on an Android device using Termux. It is a quick-start path for the currently implemented language subset, not a claim that all Volt language sections are complete.

## 1. Install build tools

In Termux:

```sh
pkg update
pkg install clang cmake ninja git
```

## 2. Get this Volt Lang branch

```sh
git clone --branch feat/volt-termux-quickstart https://github.com/FQ-studio/OpenXzuff-UI-1.0.git
cd OpenXzuff-UI-1.0
```

## 3. Build the host tools

```sh
bash language/volt-lang/tools/termux-build.sh
```

The script uses two parallel build jobs by default to limit memory use. To override it:

```sh
VOLT_JOBS=1 bash language/volt-lang/tools/termux-build.sh
```

The executables are placed in `build/termux-host/`:
- `volt` — project CLI
- `volt-check` — source checker
- `volt-compiler` — compiler
- `volt-game-check` — initial Game syntax checker

## 4. Create and compile a first project

```sh
mkdir -p ~/volt-projects
cd ~/volt-projects
~/OpenXzuff-UI-1.0/build/termux-host/volt create HelloVolt
cd HelloVolt
cat > src/main.xl <<'VOLT'
@main {
    return 42;
}
VOLT
~/OpenXzuff-UI-1.0/build/termux-host/volt check
~/OpenXzuff-UI-1.0/build/termux-host/volt build
```

A successful build creates `build/HelloVolt.exl` inside the project.

## Important execution boundary

Termux builds the **compiler tools for the Android host**. The current compiler output is a **Gravity Kernel RV64 `.exl` payload**, not an Android ARM64 executable or APK. It can be checked and compiled on Android, but it cannot be launched directly by Android. The current compiler language subset and backend limits are documented in [TOOLCHAIN-STATUS.md](../TOOLCHAIN-STATUS.md).

## Current supported first program

```volt
@main {
    return 42;
}
```

This is the supported integer-return entry-point subset. Full Basic runtime features, full AI/Hardware/Game integration, and general-purpose runtime code generation are still under development.
