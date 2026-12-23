# Changelog

All notable changes to **VIStancer** (by **Bepsi**) are documented in this file.

> Disclaimer: VIStancer is an independent GTA VI mod created by Bepsi and is not affiliated with the original VStancer team.

## [1.0.0] - 2026-12-23

### Added
- **Full Suspension Control (Front & Rear):** Ride height, hydraulic air-ride/slam, lower droop/travel extension, per-instance spring stiffness, shock damping multiplier, axle sync, and settle-on-ground.
- **Full Wheel Size Control (Front & Rear):** Outer tyre radius, rim diameter / sidewall profile with optional rim-to-tyre ratio lock, physics & visual tyre width, burst-tyre repair, and stock wheel reset.
- **Full Stance & Fitment Control (Front & Rear):** Track width / poke, hub / spacer offset, camber angle (`-45°` to `+45°`), copy Front → Rear, and full stock snapshot capture & restore.
- **Specific-Car Saving (`model + license plate`):** Reads GTA VI `1.0.2.1` `CVehiclePlateComponent` (`+0x508`) to save and auto-restore stances exclusively for your personal/plated cars (`[car:MODELHASH:PLATE]`), including automatic restore on enter and when walking up to your last vehicle on foot.
- **Presets & Persistence:** 8 built-in presets, model-wide fallback presets, 5 custom slots (`plugins\VIStancer\presets.ini`), and configurable hotkeys/options (`plugins\VIStancer.ini`).
- **Camera-Friendly Control Lock:** Blocks keyboard (Win32 + VODKA polled `GetAsyncKeyState` via ViceHook), XInput buttons (`0xF3FF`), and verified GTA VI `PAD::DISABLE_CONTROL_ACTION` gameplay/UI controls while keeping Right Stick and Mouse camera orbit 100% free.
- **Universal Controller & Keyboard UI:** Vice-City themed DX12 VISE overlay supporting Keyboard, Xbox (XInput ports `0..3`), and PlayStation DualSense/DualShock / Switch (SDL3), with live wheel telemetry and Bepsi credits/disclaimer.
- **Release Tooling:** Embedded Windows `VERSIONINFO` resource, LTCG (`/O2 /GL /LTCG`) release build with `KERNEL32.dll`-only import, 1-click VODKA installer (`Install-VIStancer.cmd` / `.ps1`), and SHA-256 verification sums.
