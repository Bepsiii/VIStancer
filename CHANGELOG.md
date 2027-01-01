# Changelog

All notable changes to **VIStancer** (by **Bepsi**) are documented in this file.

> Disclaimer: VIStancer is an independent GTA VI mod created by Bepsi and is not affiliated with the original VStancer team.

## [1.5.0] - 2027-01-01

### Added
- **Real Adjustable Steering Angle (`Max Steering Angle` — affects handling & drift lock):**
  - Added per-vehicle-preset **Max Steering Angle** (`-20°` to `+35°`, clamped `12°–75°` total) in **STANCE → Camber & Steering Lock** (Advanced) and **QUICK TUNE → Stance & Steering** (Basic), plus live `Steer Lock` readout in **INFO**, `+18°` on the **Drift Spec** preset, and full `presets.ini` persistence (`steering_lock_delta_deg`).
  - Updates both `DriveHandlingData + 0x08` (`fSteeringLock`) and `+0x0C` (`fSteeringLockInv = 1 / fSteeringLock`) with structural validation and per-model stock caching, automatically restoring stock on vehicle exit, vehicle switch, reset to stock, or plugin unload.
- **Native DualSense / DualSense Edge / DualShock 4 & Multi-Runner Controller Stack:**
  - Upgraded the background gamepad poller to a 4-layer stack: **XInput** + **SDL3** (skipping `"VISE Virtual Controller"`) + **Direct Windows HID Sony Reader** (DualSense `0x0CE6`, DualSense Edge `0x0DF2`, DualShock 4 `0x05C4`/`0x09CC`/`0x0BA0` over both USB & Bluetooth, shared non-exclusive handle, zero static DLL imports) + **`GameInput` PE IAT / `larp_hal.dll` fallback** (safely skipped when `native_input.dll` is loaded).
- **Tidy Drill-Down Subcategories & Inline Section Headers:**
  - Reorganized every tab in both Basic (`QUICK TUNE`) and Advanced (`SUSP`, `WHEELS`, `STANCE`, `PRESETS`, `SETTINGS`) modes into clean drill-down subcategories (`>` folders with live value previews, breadcrumb bar, and inline section headers) so every view fits on screen with zero scrolling.
- **Auto-Match Shock Damping (`ON` / `OFF`, default `ON`):**
  - Added an **Auto-Match Shock Damping** toggle in **SUSP → Springs & Shocks**, **QUICK TUNE → Suspension**, and **SETTINGS → Behavior & Auto-Apply** (`auto_match_damping = true` in `VIStancer.ini`). Adjusting **Spring Stiffness** automatically scales **Shock Damping** by $\sqrt{k_{\text{eff}} / k_0}$ relative to each car's stock spring rate so stiff coilovers stay planted without bouncing while tires remain flush on the ground.

## [1.4.1] - 2026-12-28

### Added
- **Brake Disc & Caliper Customisation Toggle (`WHEELS` & `QUICK TUNE` tabs):**
  - Added a dedicated **`Brake Customisation` (`ON` / `OFF`)** toggle with **independent Brake Disc Size (`50%–220%`)** and **independent Brake Caliper Size (`50%–220%`)** sliders (separate Front & Rear axles in Advanced mode, synced all-wheel sliders in Basic mode).
  - Directly drives GTA VI's native `brakedisc_*` and `caliper_*` draw attachments (`FindAttachmentsByHash` + `CWheel+0x12A4`, now **18/18 verified RVAs**) so big-brake upgrades scale cleanly alongside custom rims, hold across wheel rebuilds, persist in `presets.ini`, and restore exact factory sizes immediately when toggled `OFF` or reset to stock.

### Fixed
- **Large Off-Road / Monster Tires Clipping Into Surfaces While Driving:** Triggers GTA VI's native physics-thread wheel `phBoundDisc` collider resizer (`WheelMgr+0x10 |= 0x100` → `ResizeWheelDiscBound`) together with the physics collider & cache rebuild so rolling wheel colliders resize dynamically in real time to match enlarged off-road tires without sinking into the road while driving.
- **Preserved Aftermarket / Large Custom Rims (e.g. 22" Rims):** Skips mutating wheel/rim dimensions and `DrawHandler_MarkDirty(0x40)` when wheel sizes are left stock (`100%`), scales relative to each vehicle's actual equipped wheels, and skips auto-applying all-stock saved entries — so custom 22" rims stay full-sized when pulled out of a garage or stanced.
- **Built-In Presets Floating & Bouncing on Apply:** Recalibrated all built-in presets against GTA VI's `CSuspension_RecalcLimits` so lifted and slammed presets preserve healthy compression/droop travel and stable spring damping, added a spring-rate collapse guard, and added an automatic gentle Z-clearance nudge whenever a preset jumps wheel radius upward so newly enlarged tyres kiss the pavement cleanly instead of bouncing.
- **Instant Live Ride Height Animation:** Automatically wakes sleeping rigid-body physics (`PHYSICS::ACTIVATE_PHYSICS`) whenever suspension or wheel edits are applied so **Ride Height** visibly lowers/raises parked cars right away without needing to touch Air Ride or Settle first.

## [1.4.0] - 2026-12-26

> **Thank you for 1,000+ combined downloads across GitHub, GTA6-Mods, and LibertyCity!**

### Added
- **Basic & Advanced UI Modes (`F` Key / `Y` / `Triangle` / `SETTINGS`):**
  - **Basic Mode (`QUICK TUNE` | `SETTINGS`):** Streamlined one-screen 12-row tuner (zero scrolling) with Quick Presets, synced all-wheel Ride Height, Air Ride/Slam, Wheel Size, **Rim Size**, Wheel Width, Track Width/Poke, Camber Angle, Save For THIS Car, Settle On Ground, Reset To Stock, and **Switch to Advanced Mode**.
  - **Advanced Mode (`SUSP` | `WHEELS` | `STANCE` | `PRESETS` | `INFO` | `SETTINGS`):** Unlocks all independent Front/Rear axle suspension, wheel/rim, stance, Custom Slots 1–5, and real-time wheel telemetry tabs.
  - Instant one-tap switching via **`F`** (keyboard), **`Y` / `Triangle`** (controller), or `SETTINGS`, with a live `BASIC` / `ADVANCED` badge in the header.
- **Menu Position Toggle (`Top-Left` | `Top-Right`):** Dock VIStancer to either top corner of the screen live inside `SETTINGS` (`menu_position = left | right`).
- **Full Last-Settings Persistence Across Restarts:** Automatically remembers and immediately flushes your last `ui_mode` (Basic/Advanced), `menu_position`, active tab, accent colour, hotkeys, controller bind, and toggles in `VIStancer.ini` — even across sudden exits.
- **VISE `1.0+` One-Folder Package Support (`vise.mod.json`):** Release ZIPs now include a `vise.mod.v1` manifest at the archive root for drag-and-drop VISE Manager installation while remaining 100% compatible with `Install-VIStancer.cmd` and manual `plugins\` installs.

### Improved & Fixed
- **Zero-Lock 60 Hz Cruising & Ultra-Low Idle Overlay CPU:** Added lock-free `pending_work_atomic_` gating on the script tick (zero mutex locks during normal driving), lock-free `needs_render()` fast-path in `ExternalOverlay` (skips all Win32 foreground/client queries and sleeps 160 ms when closed), stack UTF-16 buffers for text drawing, and `<1 ms` gamepad wake callbacks.
- **Fixed Accent Colour Swatch & Installer Script:** Fixed the `SETTINGS` accent colour preview swatch position for both Basic & Advanced modes, removed the outdated `enable_overlay = false` installer warning, and fixed a typo in `Install-VIStancer.ps1`.

## [1.3.2] - 2026-12-26

### Fixed
- **VI Persistence 60 Cars & Mod-Sync Fitment Persistence:**
  - Expanded the 0.50 s drift watchdog to check **all** wheel & fitment fields (`tyre_radius`, `rim_radius`, `vis_width`, `track_offset`, `hub_offset`, `camber_rad`, `susp_height`, and `hydraulic_raise`) on every wheel, so persistence mods that re-sync LSC mods right after spawn no longer wipe camber, poke, or wheel width.
  - Added an 8-second post-exit parked-vehicle watcher (polling every 0.50 s) that restores fitment if a persistence mod resets your vehicle upon exiting, and re-applies full tuning when re-entering any tuned vehicle.
- **DualSense / PlayStation SDL3 Controller Support Alongside XInput:** Removed the `if (!any_xi)` gate in the gamepad polling thread so DualSense / DualShock / Switch controllers over SDL3 are polled cleanly even when a virtual XInput device or VODKA/Steam XInput slot 0 is active.
- **Enlarged Monster Truck Tire Ground Clipping:** Upgraded `Settle Vehicle On Ground` and `Fix Burst Tyres & Refresh` to gently lift the vehicle slightly (`+0.18 m` plus tyre radius growth) and call `PHYSICS::ACTIVATE_PHYSICS` before `SET_VEHICLE_ON_GROUND_PROPERLY` so oversized front/rear tires settle cleanly from above the road without sinking into the pavement.
- **Other VISE Overlay / Homestead Guard:** VIStancer now checks `host->is_menu_open` before opening so it won't pop open on top of another active VISE overlay menu.

## [1.3.1] - 2026-12-25

### Fixed
- **Mod-Shop Off-Road Lift Kit & Wheel Swap Compatibility:** Fixed an issue where VIStancer's 0.50 s drift watchdog could overwrite newly equipped mod-shop Off-Road Lift Kits or wheel/tyre upgrades back to the pre-mod-shop baseline. Untouched (stock-tuned) cars now refresh their baseline automatically when upgraded in a mod shop, and already-tuned cars automatically adapt to newly swapped stock tyre/rim dimensions.

## [1.3.0] - 2026-12-24

### Added
- **Customizable Controller Menu Bind (`SETTINGS` tab & `VIStancer.ini`):**
  - Rebind the controller open/close trigger live in-game — press **Left / Right** to cycle 12 built-in combos (`LB+Down`, `LB+Up`, `LB+Left`, `LB+Right`, `RB+Down`, `RB+Up`, `RB+Left`, `RB+Right`, `LB+RB`, `L3+R3`, `Back+Down`, or `Disabled`), **or press Enter / A** to hold and bind **any single button or multi-button combo** on your Xbox (XInput) or PlayStation/Switch (SDL3) controller.
  - Auto-saved to `VIStancer.ini` as human-readable `pad_menu_bind = LB+Down` (and `Reset Binds to Defaults` restores both `Ctrl+[` and `LB+Down`).
- **Full 14-Button SDL3 Gamepad Support:** Added `Y`/`Triangle`, `Back`/`View`/`Share`, `Start`/`Options`, `L3`, and `R3` decoding to the SDL3 DualSense/DualShock/Switch polling path alongside XInput.

## [1.2.1] - 2026-12-24

### Fixed
- **Air-Suspension / Hydraulics Bounce-Back (Front & Rear):** Added a lightweight, zero-lock 60 Hz suspension hold (`seh_enforce_suspension`) whenever custom Ride Height or Air Ride / Slam is set, preventing GTA VI's built-in air-suspension controller from raising lowered/tucked vehicles back up to their parked height (with zero writes and zero `DrawHandler_MarkDirty` spam when nothing drifted).
- **All-Wheel Drift Watchdog:** Expanded the 0.50 s drift watchdog to check **every wheel** (front and rear) for tyre radius, ride height, and hydraulic air-ride offsets instead of only the front-left wheel.
- **Fresh-Install Default Hotkey:** Updated `StanceEngine`'s in-memory fallback default from `Ctrl+F7` to `Ctrl+[` so brand-new installs without an existing `VIStancer.ini` match the `Ctrl+[` default immediately.

## [1.2.0] - 2026-12-24

### Added
- **Overhauled Carbon Black UI:** Sleek compact `460px` smoked carbon black glass (`85%` mild transparency) with crisp white text, refined Regular/Semibold typography, subtle drop-shadows, and **8 live-switchable accent colours** (`Vice Magenta`, `Electric Cyan`, `Sunset Amber`, `Ice White`, `Emerald Mint`, `Crimson Red`, `Cobalt Blue`, `Royal Violet`), persisted to `VIStancer.ini`.
- **Dedicated `SETTINGS` Tab & Live Press-Any-Key Hotkey Rebinding:** Press `Enter` on `Menu Open / Close Hotkey` and press any key or `Ctrl`/`Shift`/`Alt` combo live in-game (`Esc` cancels), auto-saved to `VIStancer.ini` (default **`Ctrl + [`**, backwards-compatible with `toggle_vk`).

### Fixed
- **Multi-Plugin Keyboard Compatibility (`WH_KEYBOARD_LL`):** Switched external overlay keyboard input from per-process `RegisterRawInputDevices` to a lightweight, lock-free `WH_KEYBOARD_LL` hook chained via `CallNextHookEx` so VIStancer works seamlessly alongside VIInversePower and other external-overlay VISE plugins in Frame-Generation Safe Mode.

### Improved
- **Cleaner Layout & Scrollbar:** Compact row spacing, boxed status & `v1.2` pills, and a subtle right-edge scrollbar indicator on scrollable tabs.
- **External Overlay Performance:** Cached Direct2D gradient brushes (zero per-frame COM allocs) and adaptive low-CPU sleep (`28ms` visible / `80ms` hidden, waking in `<1ms` on keypress).

## [1.1.0] - 2026-12-24

### Added
- **Frame-Generation-Safe External Direct2D / DirectWrite Overlay (`overlay_mode = external`, default):** Renders VIStancer via a transparent click-through layered window (`UpdateLayeredWindow` + software Direct2D + DirectWrite Segoe UI) with zero D3D11/D3D12/DXGI device creation and zero in-process `Present` hooks. Allows VISE to remain in **Frame generation safe mode** so AMD FSR Frame Generation, NVIDIA DLSS-G, Intel XeSS-FG, and HDR10 stay 100% untouched.
- **Dirty-Hash & Tight-Bounds Caching:** Hides the overlay window completely when closed or Alt-Tabbed (0% idle overhead) and skips rasterization/compositing whenever the UI state hasn't changed.
- **Configurable `overlay_mode` in `VIStancer.ini`:** Choose `external` (default, Frame-Gen safe) or `vise_hud` (classic in-process VISE DX12 HUD for exclusive fullscreen or ReShade).

### Fixed
- **Mouse Camera Control Conflict (`F6` → `F7`):** Changed the default keyboard toggle key from `F6` (`0x75`) to `F7` (`0x76`) so opening VIStancer no longer triggers VODKA's built-in `F6` cursor-lock toggle (`unlocked=true`), keeping mouse camera orbit responsive at all times.
- **Dynamic Hotkey Footer:** The overlay footer now displays your configured `toggle_vk` key name dynamically instead of hardcoding `F6`.

## [1.0.2] - 2026-12-23

### Fixed
- **Eliminated Controller Disconnect / Reconnect CPU Freezes (5–10 s stalls):** Moved all XInput and SDL3 gamepad polling off GTA VI's script thread onto a dedicated background thread with lock-free atomic handoff (`UiMenu::tick_input()` makes zero OS/HID/SDL calls and acquires zero mutexes when idle).
- **Eliminated Disconnected XInput Slot Stalls:** Polls only active XInput slots each cycle, re-probing disconnected slots once every 2.5 s, and skips SDL3 fallback completely whenever an XInput controller is active.

### Improved
- **Non-Blocking Async INI Saves:** Offloaded `VIStancer.ini` and `presets.ini` writes to a dedicated background I/O worker with write coalescing and clean shutdown flush (never blocks the script thread, WndProc, or `StanceEngine::mtx_`).
- **Fast-Pathed On-Foot Vehicle Scanning:** Skips on-foot last-vehicle checks completely (`0` native calls) when `auto_apply_cars` is disabled or no car presets exist, and caches already-checked parked vehicles.
- **Zero-Allocation HUD Rendering & Telemetry Snapshots:** Replaced per-frame heap allocations in `UiMenu::render()` and `StanceEngine::snapshot_for_ui()` with fixed inline buffers and lock-free `lock_controls()` checks.

## [1.0.1] - 2026-12-23

### Fixed
- **VISE 0.9.8+ Launch Hang:** Added a 60-tick (~2 s) boot-settle guard and clamped `dt_seconds` so `VIStancer` waits for GTA VI to finish spawning and VISE's script-thread bridge to settle before touching game natives, vehicle memory, XInput, or SDL3.
- **Thread-Safe SDL3 Gamepad Polling:** Guarded SDL3 gamepad reads with `SDL_WasInit(SDL_INIT_GAMEPAD)`, `SDL_LockJoysticks()` / `SDL_UnlockJoysticks()`, and `SDL_GamepadConnected()`.
- **Eliminated `.tls` Section:** Removed dynamic `thread_local` storage from the HUD render path for a cleaner, zero-TLS PE binary.

### Improved
- **Stronger In-Game Typography & Contrast:** Upgraded overlay font weights (`Semibold`/`Bold`), added a crisp 1 px drop-shadow on all text, and increased panel/row opacity so text stays razor-sharp against bright daylight skies and HDR scenes.
- **Startup Diagnostics:** Added one-shot lifecycle logs (`First script tick received`, `World settled`, `Overlay HUD attached`) to `vise.log`.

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
