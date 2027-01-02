# VIStancer v1.5.0

**Full real-time Suspension, Wheel Size, and Stance Tuner for Grand Theft Auto VI**  
**Created by Bepsi**

> **Thank you for 1,000+ combined downloads** across GitHub, GTA6-Mods, and LibertyCity! Your feedback, clips, and bug reports directly shaped v1.4.0.
>
> **Disclaimer:** VIStancer is an independent mod for Grand Theft Auto VI created by **Bepsi**. It is **not affiliated with, endorsed by, or associated with the original VStancer team** or Rockstar Games.

---

## Requirements

- **Game Build:** GTA VI (`1.0.2.1`)
- **Runner:** Works with **VODKA** or **any Windows x64 / Linux Proton runner** running VISE `0.9.7+` (all runner-specific helpers such as `SDL3.dll` and `ViceHook.dll` are probed dynamically at runtime with clean fallbacks)
- **Script Extender:** **VI Script Extender (VISE) `0.9.7` or newer** (ABI `1.4`+)
  - Runs in **Frame-Generation Safe Mode** by default (`overlay_mode = external`), leaving AMD FSR Frame Generation, NVIDIA DLSS-G, Intel XeSS-FG, and HDR untouched (`enable_overlay = true` is only needed if you switch to `overlay_mode = vise_hud`)
- **OS:** Windows 10 / 11 (64-bit)
- **External Dependencies:** **None** — statically linked (`/MT`), standard Windows system DLLs only (`KERNEL32`, `USER32`, `GDI32`; `d2d1.dll` / `dwrite.dll` loaded on demand, no Visual C++ Redistributable required and zero conflict with VISE's `xinput1_4.dll` proxy)

---

## Installation

### Option A — One-Click Installer (Recommended for VODKA)
1. Download **`VIStancer-v1.5.0-windows-x64.zip`** from [Releases](https://github.com/Bepsiii/VIStancer/releases/latest) and extract it to any temporary folder.
2. Double-click **`Install-VIStancer.cmd`** (or run `powershell -ExecutionPolicy Bypass -File Install-VIStancer.ps1`).
3. The installer auto-detects your VODKA / VISE folder, checks `vise_core.dll` and `vise.ini`, preserves any existing `VIStancer.ini` / `presets.ini`, and installs `plugins\VIStancer.asi`.

> To specify a custom runner directory manually:
> ```powershell
> powershell -ExecutionPolicy Bypass -File Install-VIStancer.ps1 -TargetDir "C:\Path\To\VODKA"
> ```
> To uninstall cleanly (keeps your saved presets unless you also pass `-RemoveData`):
> ```powershell
> powershell -ExecutionPolicy Bypass -File Install-VIStancer.ps1 -Uninstall
> ```

### Option B — VISE `1.0+` Manager (Drag & Drop)
1. Download **`VIStancer-v1.5.0-windows-x64.zip`** from [Releases](https://github.com/Bepsiii/VIStancer/releases/latest).
2. Drag and drop the ZIP straight into **VISE Manager** — the included `vise.mod.json` (`vise.mod.v1`) installs VIStancer cleanly as a single toggleable package.

### Option C — Manual Installation
1. Copy the contents of the **`plugins\`** folder into your VODKA / VISE **`plugins\`** directory (typically `%LOCALAPPDATA%\VODKA\plugins\`):
   - `plugins\VIStancer.asi`
   - `plugins\VIStancer.ini` *(skip if upgrading so your settings stay intact)*
   - `plugins\VIStancer\presets.ini` *(skip if upgrading so your saved cars stay intact)*
2. Launch GTA VI through **VODKA** (with VISE enabled under **Mods → VISE**).
3. Press **`Ctrl + [`** (or **`LB / L1 + D-Pad Down`** on controller) in-game to open VIStancer.

---

## Features

### Basic & Advanced UI Modes + Tidy Subcategories (`F` Key / `Y` / `Triangle` / `SETTINGS`)
- **Tidy Subcategories & Breadcrumbs:** Every tab is organized into clean drill-down subcategories (`>` folders with live value previews and inline section headers) — zero scrolling on every view, with **`Enter / Right / A`** to open and **`Backspace / Esc / B`** to return.
- **Basic Mode (`QUICK TUNE` | `SETTINGS`):** Streamlined stance tuner with Quick Presets, **`Suspension >`**, **`Wheels & Brakes >`**, **`Stance & Steering >`**, Save For THIS Car, Settle On Ground, Reset To Stock, and **Switch to Advanced Mode**.
- **Advanced Mode (`SUSP` | `WHEELS` | `STANCE` | `PRESETS` | `INFO` | `SETTINGS`):** Full independent Front & Rear axle suspension, rim/tyre ratios, hub offsets, spring stiffness with **Auto-Match Shock Damping**, real **Max Steering Angle**, Custom Slots 1–5, and live per-wheel telemetry.
- **4-Layer Controller Support (Xbox, DualSense, DualSense Edge, DualShock 4 & Multi-Runner):** XInput + SDL3 + direct Windows HID Sony DualSense/DS4 (USB & Bluetooth) + `GameInput` IAT / `larp_hal.dll` fallback — all dynamically loaded on a background thread with zero extra DLL imports.
- **Full Last-Settings Persistence:** Press **`F`** (keyboard), **`Y` / `Triangle`** (controller), or toggle **`UI Mode`** in Quick Tune / Settings anytime — VIStancer automatically remembers your last UI mode (`Basic` or `Advanced`), menu position (`Top-Left` or `Top-Right`), last active tab, accent colour, hotkeys, and controller bind across game restarts.

### 1. Suspension Tab (Independent Front & Rear Axles + Axle Sync)
- **Height & Air Ride:** **Ride Height** (`-0.35 m` to `+0.50 m`), **Air Ride / Slam** (`-0.35 m` to `+0.50 m`), and **Travel / Droop Extension** (`-0.20 m` to `+0.40 m`).
- **Springs & Shocks:** **Spring Stiffness** (`-5.00` to `+15.00`), **Shock Damping** (`0.10x` to `4.00x`), and **Auto-Match Shock Damping** (automatically scales shock damping with spring stiffness to keep stiff setups planted without bouncing).
- **Settle Vehicle On Ground** — snaps suspension cleanly onto the road surface after big height changes.

### 2. Wheels Tab (Independent Front & Rear Axles)
- **Wheel Size** (`45%` to `250%` of stock) — scales both visual wheel mesh and dynamic rolling `phBoundDisc` physics collider radius (zero ground clipping on oversized off-road tires).
- **Rim Size / Sidewall Profile** (`45%` to `250%` of stock) — raise for low-profile rubber, lower for meaty drag/off-road sidewalls; preserves aftermarket 22" rims automatically when untouched.
- **Lock Rim-to-Tyre Ratio** — optionally scales rim diameter proportionally when resizing outer wheel size.
- **Wheel Width** (`40%` to `250%` of stock) — scales both visual and physics tyre/rim width (supports staggered drag/muscle setups).
- **Brake Customisation Toggle (`ON` / `OFF`) + Separate Disc & Caliper Scaling** — independently scale Front/Rear **Brake Disc Size** (`50%` to `220%`) and **Brake Caliper Size** (`50%` to `220%`), persisted in presets and cleanly restored to stock when toggled off.
- **Fix Burst Tyres & Refresh** / **Reset Wheel & Brake Sizes**.

### 3. Stance Tab (Independent Front & Rear Axles)
- **Track Width / Poke** (`-0.40 m` to `+0.40 m`) — push wheels outward or tuck inward (auto-mirrored left/right).
- **Hub / Spacer Offset** (`-0.30 m` to `+0.30 m`) — fine-tune rim/hub offset relative to brake calipers (auto-mirrored left/right).
- **Camber Angle** (`-45.0°` to `+45.0°`) — negative stance camber or positive tilt (auto-mirrored left/right).
- **Max Steering Angle** (`-20°` to `+35°`, clamped `12°–75°`) — real handling front-wheel steering lock (tightens turning radius and unlocks deep drift angle; automatically restores stock on exit/switch/reset).
- **Copy Front → Rear Axle** & **Reset Full Vehicle to Stock**.

### 4. Presets & Specific-Car Persistence
- **Save For THIS Car (Plate):** Saves your setup to **`[car:MODELHASH:PLATE]`** in `plugins\VIStancer\presets.ini`. Because personal/saved cars keep their unique license plate across saves and restarts, **only that specific car** gets the saved stance — NPC traffic cars of the same model remain stock.
- **Auto-Restore on Enter & On Foot:** Automatically restores saved personal cars when you get in **and** checks your last/personal vehicle while on foot so your parked car sits stanced when you load a save or walk back up to it.
- **Model-Wide Presets:** Optionally save a fallback preset for all vehicles sharing a model hash (`Save For All Of This Model`).
- **8 Built-in Presets:** `Stock`, `Flush Street`, `Slammed / Stance`, `Drift Spec`, `Track / Time Attack`, `Donk / Big Rims`, `Off-Road / Crawler`, and `Carolina Squat`.
- **5 Custom Slots:** Save (`Right`) and load (`Enter` / `Left`) portable setups to apply to any vehicle.

### 5. Overhauled Carbon Black UI & Live Hotkey Rebinding (`SETTINGS` Tab)
- **Compact Carbon Black Glass (`460px`):** Mild transparency (`85%`) with crisp white text, refined Regular/Semibold typography, **Top-Left / Top-Right docking (`Menu Position`)**, right-edge scrollbar, and **8 live-switchable accent colours** (`Vice Magenta`, `Electric Cyan`, `Sunset Amber`, `Ice White`, `Emerald Mint`, `Crimson Red`, `Cobalt Blue`, `Royal Violet`) auto-saved to `VIStancer.ini`.
- **Live Press-Any-Key & Controller Rebinding:** Rebind both your **Keyboard Menu Hotkey** (`Ctrl + [` default) and **Controller Menu Bind** (`LB + Down` / `L1 + Down` default — supports single buttons, any multi-button combo, 11 quick presets, or `Disabled`) directly inside **SETTINGS** (`Esc` cancels), auto-saved to `VIStancer.ini`.
- **Camera-Friendly Control Lock:** Blocks driving, actions, phone, and pause menu while VIStancer is open — **while keeping Mouse and Right Stick camera orbit 100% free** so you can inspect fitment from any angle.
- **Frame-Generation & Multi-Plugin Safe:** External Direct2D + DirectWrite overlay with cached brushes, zero DX12 `Present` hooks, and chained lock-free `WH_KEYBOARD_LL` keyboard input so VIStancer runs seamlessly alongside [VIInversePower](https://github.com/Bepsiii/VIInversePower) and other external-overlay VISE plugins.

### 6. Live Info Tab
- Real-time per-wheel telemetry (`FL`/`FR`/`RL`/`RR` tyre radius, rim radius, width, camber, ride height, air-ride, track offset, live suspension compression bar, and damping) plus VIStancer credits and disclaimer.

---

## Controls

| Action | Keyboard | Xbox Controller | PlayStation (SDL3) |
|---|---|---|---|
| **Open / Close Menu** | `Ctrl + [` *(rebindable in SETTINGS)* | `LB + D-Pad Down` *(rebindable in SETTINGS)* | `L1 + D-Pad Down` *(rebindable in SETTINGS)* |
| **Switch Tabs** | `Q` / `E` or `Tab` | `LB` / `RB` | `L1` / `R1` |
| **Navigate Rows** | `Up` / `Down` or Num `8` / `2` | `D-Pad` or `Left Stick` | `D-Pad` or `Left Stick` |
| **Adjust Slider** | `Left` / `Right` or Num `4` / `6` | `D-Pad` or `Left Stick` | `D-Pad` or `Left Stick` |
| **Fine Step (0.2x)** | Hold `Shift` | Hold `LT` | Hold `L2` |
| **Fast Step (3.0x)** | Hold `Ctrl` | Hold `RT` | Hold `R2` |
| **Switch Basic / Advanced Mode** | `F` | `Y` | `Triangle` |
| **Reset Selected Slider** | `R` | `X` | `Square` |
| **Accept / Toggle** | `Enter` / `Space` / Num `5` | `A` | `Cross` |
| **Close Menu** | `Backspace` / `Esc` / `Ctrl + [` | `B` | `Circle` |
| **Orbit Camera** | `Mouse` | `Right Stick` | `Right Stick` |

---

## Configuration (`plugins\VIStancer.ini`)

```ini
[vistancer]
ui_mode = basic
menu_position = left
menu_key = Ctrl+[
pad_menu_bind = LB+Down
accent_color = magenta
overlay_mode = external
auto_apply_cars = true
auto_apply_models = true
lock_sidewall = true
auto_match_damping = true
lock_controls = true
```

- **`menu_key`:** Any keyboard key or modifier combo (default `Ctrl+[`; rebindable live in **SETTINGS**, backwards-compatible with legacy `toggle_vk`).
- **`pad_menu_bind`:** Any single controller button, multi-button combo (`LB+Down`, `RB+Left`, `LB+RB`, `L3+R3`, `Back+Down`, etc.), or `Disabled` (rebindable live in **SETTINGS** via Left/Right preset cycling or Enter/A live capture).
- **`accent_color`:** `cyan`, `magenta`, `amber`, `white`, `mint`, `red`, `blue`, or `violet` (live-switchable in **SETTINGS**).
- **`overlay_mode`:** `external` *(default — Frame-Generation-safe transparent Direct2D/DirectWrite overlay)* or `vise_hud` *(in-process VISE DX12 HUD hook for exclusive fullscreen or ReShade)*.

---

## VISE Event Bus API (For Other Mods / Luau Scripts)

VIStancer subscribes to three VISE host events:
- `vistancer:toggle` — toggles the overlay menu open/closed
- `vistancer:reset` — resets the current vehicle back to its captured stock snapshot
- `vistancer:preset` — payload `"0"`..`"7"` applies the matching built-in preset

---

## Troubleshooting

- **Menu doesn't appear when pressing `Ctrl + [`:**
  1. Confirm VISE is enabled in VODKA (**Mods → VISE**). If you play in exclusive fullscreen or with ReShade, try setting `overlay_mode = vise_hud` in `plugins\VIStancer.ini` (and ensure `enable_overlay = true` in `vise.ini`).
  2. Open `vise.log` in your VODKA folder and look for `[VIStancer] Loaded v1.5.0 by Bepsi` and `multi-plugin WH_KEYBOARD_LL input ready`.
  3. Make sure no older `VStancerVI.asi` remains alongside `VIStancer.asi`.
- **"Build mismatch" in `INFO` / `vise.log`:**
  - VIStancer verifies all 18 GTA VI `1.0.2.1` function prologues before touching any game memory so it will never crash on an unsupported game update.
- **Want to verify your download?**
  - Compare `VIStancer.asi` against `SHA256SUMS.txt` using `certutil -hashfile plugins\VIStancer.asi SHA256`.

---

## Credits & Disclaimer

- **Author:** **Bepsi** ([GitHub](https://github.com/Bepsiii) | [LibertyCity](https://libertycity.net/user/Bepsi/))
- **Official Downloads:** Hosted exclusively on **GitHub**, **GTA6-Mods**, **LibertyCity**, and the authorized **[Launcher VI Workshop](https://vi.ramirinko.top/workshop/community.vistancer/?lang=en)** mirror ([Launcher VI](https://github.com/YunxiRamito/LauncherVI)). Unauthorized reuploads or mirrors on other third-party websites are not permitted.
- **Built for:** VI Script Extender (VISE) & VODKA
- **Disclaimer:** VIStancer is an independent project by **Bepsi** and is **not affiliated with, endorsed by, or associated with the original VStancer team** or Rockstar Games.
- **License:** MIT License (see `LICENSE.txt`).
