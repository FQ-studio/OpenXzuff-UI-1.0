# Game Testing Mode

## Supported launcher profiles
- Roblox: `com.roblox.client`
- Free Fire: `com.dts.freefireth`
- Free Fire MAX: `com.dts.freefiremax`
- Mobile Legends: `com.mobile.legends`

Package names may change or vary by region/build. The app checks installed packages and reports when no supported package is found.

## Current behavior
The Android app can launch a detected game through its normal Android launch intent. It does not yet inspect gameplay, issue game inputs, or connect to Gravity AI.

## Planned test sequence
1. Install the Gravity Phone Use APK on Redmi 14C / HyperOS 3.
2. Open each installed game from Game Testing Mode.
3. Record launch success, crashes, screen rotation, and accessibility-service stability.
4. Add local-only screen inspection with explicit Android MediaProjection consent.
5. Add user-approved, limited input tests in solo/training/private environments.

## Fair-play and safety boundary
This module is for accessibility research, personal testing, and private/solo gameplay experiments. Do not implement anti-cheat bypass, stealth automation, auto-aim, recoil scripts, auto-fire, or unattended automation in public competitive matches.
