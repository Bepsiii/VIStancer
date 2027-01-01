#include "ui_menu.hpp"
#include "pad_input.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

namespace vstancer {

namespace {

constexpr uint16_t kPadUp     = PAD_UP;
constexpr uint16_t kPadDown   = PAD_DOWN;
constexpr uint16_t kPadLeft   = PAD_LEFT;
constexpr uint16_t kPadRight  = PAD_RIGHT;
constexpr uint16_t kPadStart  = PAD_START;
constexpr uint16_t kPadBack   = PAD_BACK;
constexpr uint16_t kPadL3     = PAD_L3;
constexpr uint16_t kPadR3     = PAD_R3;
constexpr uint16_t kPadLB     = PAD_LB;
constexpr uint16_t kPadRB     = PAD_RB;
constexpr uint16_t kPadA      = PAD_A;
constexpr uint16_t kPadB      = PAD_B;
constexpr uint16_t kPadX      = PAD_X;
constexpr uint16_t kPadY      = PAD_Y;

static bool is_modifier_vk(uint32_t vk) noexcept {
    return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
           vk == VK_LWIN || vk == VK_RWIN;
}

static uint8_t vise_mods_to_mask(uint32_t mods) noexcept {
    uint8_t m = MOD_NONE;
    if (mods & VISE_KEY_MOD_CTRL)  m |= MOD_CTRL;
    if (mods & VISE_KEY_MOD_SHIFT) m |= MOD_SHIFT;
    if (mods & VISE_KEY_MOD_ALT)   m |= MOD_ALT;
    return m;
}

static bool matches_hotkey(HotkeyBinding b, uint32_t vk, uint32_t mods) noexcept {
    if (!b.valid()) return false;
    return (vk == b.vk) && (vise_mods_to_mask(mods) == b.mods);
}

static inline vise_str_view_t sv(const char* s) {
    return vise_str_view_t{ s, s ? std::strlen(s) : 0 };
}
static inline float clampf(float v, float lo, float hi) {
    if (!std::isfinite(v)) return lo;
    return std::max(lo, std::min(hi, v));
}

enum class RowId : uint16_t {
    None = 0,
    OpenSubmenu,

    // Shared toggles & actions
    SyncAxles,
    LockSidewall,
    AutoMatchDamping,
    CustomBrakes,
    SettleVehicle,
    FixTyres,
    ResetWheelsBrakes,
    CopyFrontToRear,
    ResetFullStock,

    // Basic combined sliders (apply to both axles)
    QuickPreset,
    AllRideHeight,
    AllAirRide,
    AllSpringStiff,
    AllWheelSize,
    AllRimSize,
    AllWheelWidth,
    AllTrackWidth,
    AllCamber,
    AllBrakeDisc,
    AllBrakeCaliper,

    // Independent Front / Rear sliders
    FrontRideHeight,
    RearRideHeight,
    FrontAirRide,
    RearAirRide,
    FrontTravel,
    RearTravel,
    FrontSpringStiff,
    RearSpringStiff,
    FrontDamping,
    RearDamping,

    FrontWheelSize,
    RearWheelSize,
    FrontRimSize,
    RearRimSize,
    FrontWheelWidth,
    RearWheelWidth,
    FrontBrakeDisc,
    RearBrakeDisc,
    FrontBrakeCaliper,
    RearBrakeCaliper,

    FrontTrackWidth,
    RearTrackWidth,
    FrontHubOffset,
    RearHubOffset,
    FrontCamber,
    RearCamber,
    MaxSteeringAngle,

    // Presets
    BuiltinPreset,
    SaveCarPreset,
    DeleteCarPreset,
    AutoApplyCars,
    SaveModelPreset,
    DeleteModelPreset,
    AutoApplyModels,
    CustomSlot,

    // Settings
    UiMode,
    MenuPosition,
    AccentColor,
    MenuHotkey,
    PadMenuBind,
    LockControls,
    ResetBinds,
};

struct RowDef {
    enum class Kind : uint8_t { Header, Submenu, Slider, Toggle, Action, Cycle, Hotkey };
    Kind        kind;
    RowId       id;
    int         arg;
    const char* label;
    const char* desc;
    float       val;
    float       lo;
    float       hi;
    float       step;
    float       def_val;
    char        val_text[44];
    bool        toggle_val;
    bool        capturing;
};

static inline RowDef make_header(const char* title) {
    RowDef r{};
    r.kind  = RowDef::Kind::Header;
    r.id    = RowId::None;
    r.label = title;
    r.desc  = "";
    return r;
}

static inline RowDef make_submenu(int sub_id, const char* label, const char* desc, const char* preview) {
    RowDef r{};
    r.kind  = RowDef::Kind::Submenu;
    r.id    = RowId::OpenSubmenu;
    r.arg   = sub_id;
    r.label = label;
    r.desc  = desc;
    if (preview && *preview) {
        std::snprintf(r.val_text, sizeof(r.val_text), "%s  >", preview);
    } else {
        std::snprintf(r.val_text, sizeof(r.val_text), ">");
    }
    return r;
}

static inline RowDef make_row(
    RowDef::Kind kind, RowId id, const char* label, const char* desc,
    float val, float lo, float hi, float step, float def_val,
    const char* val_text, bool toggle_val, bool capturing = false, int arg = 0)
{
    RowDef r{};
    r.kind       = kind;
    r.id         = id;
    r.arg        = arg;
    r.label      = label;
    r.desc       = desc;
    r.val        = val;
    r.lo         = lo;
    r.hi         = hi;
    r.step       = step;
    r.def_val    = def_val;
    r.toggle_val = toggle_val;
    r.capturing  = capturing;
    if (val_text) {
        std::snprintf(r.val_text, sizeof(r.val_text), "%s", val_text);
    }
    return r;
}

static bool has_px_text(const vise_draw_api_v1* d) {
    return d && d->size >= offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*) && d->draw_text_px != nullptr;
}

static void draw_txt(
    const vise_draw_api_v1* d,
    float x, float y,
    const char* text,
    float px,
    int32_t weight,
    float r, float g, float b, float a,
    int32_t align = VISE_TEXT_ALIGN_LEFT)
{
    if (!text || !*text) return;
    vise_str_view_t s = sv(text);
    if (has_px_text(d)) {
        d->draw_text_px(d->ctx, x + 0.7f, y + 0.8f, s, px, weight, 0.0f, 0.0f, 0.0f, a * 0.28f, align);
        d->draw_text_px(d->ctx, x, y, s, px, weight, r, g, b, a, align);
    } else if (d && d->draw_text) {
        d->draw_text(d->ctx, x + 0.7f, y + 0.8f, s, px / 16.0f, 0.0f, 0.0f, 0.0f, a * 0.28f, align);
        d->draw_text(d->ctx, x, y, s, px / 16.0f, r, g, b, a, align);
    }
}

static const char* fmt_m(char (&buf)[40], float v) {
    std::snprintf(buf, sizeof(buf), "%+.3f m", v);
    return buf;
}

static const char* fmt_deg(char (&buf)[40], float v) {
    std::snprintf(buf, sizeof(buf), "%+.1f deg", v);
    return buf;
}

static const char* fmt_scale_m(char (&buf)[40], float scale, float stock_m) {
    std::snprintf(buf, sizeof(buf), "%.0f%% (%.3fm)", scale * 100.0f, scale * stock_m);
    return buf;
}

static const char* fmt_x(char (&buf)[40], float v) {
    std::snprintf(buf, sizeof(buf), "%.2fx", v);
    return buf;
}

static const char* fmt_stiff(char (&buf)[40], float v) {
    std::snprintf(buf, sizeof(buf), "%+.2f", v);
    return buf;
}

static const char* fmt_pct(char (&buf)[40], float scale) {
    std::snprintf(buf, sizeof(buf), "%.0f%%", scale * 100.0f);
    return buf;
}

static float compute_matched_damping(const UiTelemetrySnapshot& snap, bool is_rear, float spring_delta) noexcept {
    float k0 = 2.5f;
    for (int i = 0; i < snap.stock_wheel_count; ++i) {
        const auto& w = snap.stock_wheels[i];
        if (w.is_rear == is_rear && w.spring_base > 0.25f) {
            k0 = w.spring_base;
            break;
        }
    }
    if (std::fabs(spring_delta) < 0.005f) return 1.0f;
    float k_eff = std::max(k0 * 0.35f, k0 + spring_delta);
    // Critically-matched shock damping scales with sqrt(k_eff / k_0) so stiff springs stay planted instead of bouncing!
    return clampf(std::sqrt(k_eff / k0), 0.55f, 3.00f);
}

static const char* fmt_steer_lock(char (&buf)[40], const UiTelemetrySnapshot& snap) {
    float delta = snap.tuning.steering_lock_delta_deg;
    if (snap.has_steer_lock) {
        float eff = clampf(snap.stock_steer_deg + delta, 12.0f, 75.0f);
        if (std::fabs(delta) < 0.05f) {
            std::snprintf(buf, sizeof(buf), "%.1f deg (Stock)", eff);
        } else {
            std::snprintf(buf, sizeof(buf), "%.1f deg (%+.0f)", eff, delta);
        }
    } else {
        std::snprintf(buf, sizeof(buf), "%+.1f deg", delta);
    }
    return buf;
}

struct RowList {
    RowDef items[28]{};
    int    count = 0;
    void clear() noexcept { count = 0; }
    void push_back(const RowDef& r) noexcept {
        if (count < 28) items[count++] = r;
    }
    int size() const noexcept { return count; }
    const RowDef& operator[](int i) const noexcept { return items[i]; }
};

static bool is_settings_submenu(uint8_t sub) noexcept {
    return sub == 15 || sub == 16 || sub == 17;
}

static const char* submenu_breadcrumb_name(uint8_t sub) noexcept {
    switch (sub) {
    case 1:  return "QUICK TUNE  /  Suspension";
    case 2:  return "QUICK TUNE  /  Wheels & Brakes";
    case 3:  return "QUICK TUNE  /  Stance & Steering";
    case 4:  return "SUSP  /  Height & Air Ride";
    case 5:  return "SUSP  /  Springs & Shocks";
    case 7:  return "WHEELS  /  Tyres & Rims";
    case 8:  return "WHEELS  /  Brakes (Discs & Calipers)";
    case 9:  return "STANCE  /  Track & Hub Spacers";
    case 10: return "STANCE  /  Camber & Steering Lock";
    case 11: return "PRESETS  /  Built-in Presets";
    case 12: return "PRESETS  /  This Car (Plate Save)";
    case 13: return "PRESETS  /  Vehicle Model Presets";
    case 14: return "PRESETS  /  Custom Slots (1-5)";
    case 15: return "SETTINGS  /  Appearance & Layout";
    case 16: return "SETTINGS  /  Keybinds & Controller";
    case 17: return "SETTINGS  /  Behavior & Auto-Apply";
    default: return "";
    }
}

static void build_settings_view(
    uint8_t sub,
    const UiTelemetrySnapshot& snap,
    bool capturing_hk,
    bool capturing_pad,
    RowList& rows)
{
    rows.clear();
    if (sub == 0) {
        char look_prev[40];
        std::snprintf(look_prev, sizeof(look_prev), "%s | %s",
            snap.advanced_mode ? "Adv" : "Basic", accent_info(snap.accent_color).name);
        std::string bind_prev = format_hotkey(snap.menu_key);
        rows.push_back(make_submenu(15, "Appearance & Layout", "Switch Basic/Advanced UI mode, corner position & accent colour", look_prev));
        rows.push_back(make_submenu(16, "Keybinds & Controller", "Rebind keyboard hotkey & controller combo (DualSense / Xbox / HID)", bind_prev.c_str()));
        rows.push_back(make_submenu(17, "Behavior & Auto-Apply", "Control locking, saved car/model auto-apply & rim ratio lock",
            snap.lock_controls ? "Locked" : "Unlocked"));
        return;
    }

    if (sub == 15) { // Appearance & Layout
        char mode_val[44];
        std::snprintf(mode_val, sizeof(mode_val), "< %s >", snap.advanced_mode ? "Advanced" : "Basic");
        char pos_val[44];
        std::snprintf(pos_val, sizeof(pos_val), "< %s >", snap.menu_pos_right ? "Top-Right" : "Top-Left");
        char acc_val[44];
        std::snprintf(acc_val, sizeof(acc_val), "< %s >", accent_info(snap.accent_color).name);
        rows.push_back(make_row(RowDef::Kind::Cycle, RowId::UiMode, "UI Mode", "Switch between Basic (Quick Tune) and Advanced (per-axle tabs)", 0, 0, 1, 1, 0, mode_val, false));
        rows.push_back(make_row(RowDef::Kind::Cycle, RowId::MenuPosition, "Menu Position", "Dock menu on Top-Left or Top-Right corner of the screen (auto-saved)", 0, 0, 1, 1, 0, pos_val, false));
        rows.push_back(make_row(RowDef::Kind::Cycle, RowId::AccentColor, "UI Accent Colour", "Left/Right or Enter to change accent colour (auto-saved)", 0, 0, 7, 1, 1, acc_val, false));
    } else if (sub == 16) { // Keybinds & Controller
        std::string hk = capturing_hk  ? "PRESS ANY KEY..."   : format_hotkey(snap.menu_key);
        std::string pb = capturing_pad ? "PRESS PAD COMBO..." : format_pad_binding(snap.pad_menu_bind);
        rows.push_back(make_row(RowDef::Kind::Hotkey, RowId::MenuHotkey, "Keyboard Menu Hotkey", "Enter then press ANY key or Ctrl/Shift/Alt combo (Esc cancels)", 0, 0, 0, 0, 0, hk.c_str(), false, capturing_hk));
        rows.push_back(make_row(RowDef::Kind::Hotkey, RowId::PadMenuBind, "Controller Menu Bind", "Left/Right to cycle presets, or Enter/A to press any pad combo (Esc cancels)", 0, 0, 0, 0, 0, pb.c_str(), false, capturing_pad));
        rows.push_back(make_row(RowDef::Kind::Action, RowId::ResetBinds, "Reset Binds to Defaults", "Restore default Ctrl+[ keyboard & LB+Down controller binds", 0, 0, 0, 0, 0, "RESET", false));
    } else if (sub == 17) { // Behavior & Auto-Apply
        rows.push_back(make_row(RowDef::Kind::Toggle, RowId::LockControls, "Lock Controls While Open", "Block driving, actions & pause while keeping camera orbit free", 0, 0, 1, 1, 1, snap.lock_controls ? "ON" : "OFF", snap.lock_controls));
        rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoApplyCars, "Auto-Apply Saved Cars", "Auto-restore stance on saved personal/plated cars", 0, 0, 1, 1, 1, snap.auto_apply_cars ? "ON" : "OFF", snap.auto_apply_cars));
        rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoApplyModels, "Auto-Apply Saved Models", "Fallback: apply model preset to all cars of same model", 0, 0, 1, 1, 1, snap.auto_apply_models ? "ON" : "OFF", snap.auto_apply_models));
        rows.push_back(make_row(RowDef::Kind::Toggle, RowId::LockSidewall, "Lock Rim-to-Tyre Ratio", "Scale rim proportionally when resizing wheel", 0, 0, 1, 1, 1, snap.lock_sidewall ? "ON" : "OFF", snap.lock_sidewall));
        rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoMatchDamping, "Auto-Match Shock Damping", "Automatically scale shock damping with spring stiffness to prevent bouncing", 0, 0, 1, 1, 1, snap.auto_match_damping ? "ON" : "OFF", snap.auto_match_damping));
    }
}

static void build_current_rows(
    bool adv,
    int tab_idx,
    int basic_tab,
    uint8_t sub,
    const UiTelemetrySnapshot& snap,
    int preset_idx,
    bool capturing_hk,
    bool capturing_pad,
    RowList& rows)
{
    rows.clear();
    const VehicleTuning& t = snap.tuning;
    char tb[40];
    char prev[40];

    // Pick representative stock dimensions for Front & Rear meter readouts
    float f_tyre_r = 0.35f, f_rim_r = 0.22f, f_width = 0.24f;
    float r_tyre_r = 0.35f, r_rim_r = 0.22f, r_width = 0.24f;
    bool got_f = false, got_r = false;
    for (int i = 0; i < snap.stock_wheel_count; ++i) {
        const auto& w = snap.stock_wheels[i];
        float tr = w.tyre_radius > 0.05f ? w.tyre_radius : w.stock_tyre_radius;
        float rr = w.rim_radius  > 0.04f ? w.rim_radius  : w.stock_rim_radius;
        float tw = w.tyre_width  > 0.05f ? w.tyre_width  : w.stock_tyre_width;
        if (!w.is_rear && !got_f) { f_tyre_r = tr; f_rim_r = rr; f_width = tw; got_f = true; }
        if ( w.is_rear && !got_r) { r_tyre_r = tr; r_rim_r = rr; r_width = tw; got_r = true; }
    }
    if (!got_r) { r_tyre_r = f_tyre_r; r_rim_r = f_rim_r; r_width = f_width; }

    // Shared Settings tab (Basic tab 1 or Advanced tab 5)
    if ((!adv && basic_tab == 1) || (adv && tab_idx == 5)) {
        build_settings_view(sub, snap, capturing_hk, capturing_pad, rows);
        return;
    }

    // ==================== BASIC MODE (QUICK TUNE) ====================
    if (!adv) {
        if (sub == 0) {
            int pc = 0;
            const NamedPreset* presets = builtin_presets(&pc);
            int pi = (pc > 0) ? ((preset_idx % pc + pc) % pc) : 0;
            char pr_val[44];
            std::snprintf(pr_val, sizeof(pr_val), "< %s >", (presets && pc > 0) ? presets[pi].name : "Stock");

            // Suspension preview
            if (std::fabs(t.front.ride_height_m) >= 0.001f || std::fabs(t.front.air_ride_m) >= 0.001f) {
                std::snprintf(prev, sizeof(prev), "%+.3fm", t.front.ride_height_m + t.front.air_ride_m);
            } else if (std::fabs(t.front.spring_stiff) >= 0.01f) {
                std::snprintf(prev, sizeof(prev), "Stiff %+.1f", t.front.spring_stiff);
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string susp_prev(prev);

            // Wheels & Brakes preview
            if (std::fabs(t.front.wheel_size_scale - 1.0f) >= 0.005f ||
                std::fabs(t.front.rim_size_scale - 1.0f) >= 0.005f ||
                std::fabs(t.front.wheel_width_scale - 1.0f) >= 0.005f) {
                std::snprintf(prev, sizeof(prev), "%.0f%% / %.0f%%", t.front.wheel_size_scale * 100.0f, t.front.rim_size_scale * 100.0f);
            } else if (t.custom_brakes) {
                std::snprintf(prev, sizeof(prev), "Brakes ON");
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string whl_prev(prev);

            // Stance & Steering preview
            if (std::fabs(t.front.camber_deg) >= 0.1f || std::fabs(t.steering_lock_delta_deg) >= 0.1f) {
                std::snprintf(prev, sizeof(prev), "%+.1fd | %+.0fd", t.front.camber_deg, t.steering_lock_delta_deg);
            } else if (std::fabs(t.front.track_width_m) >= 0.001f) {
                std::snprintf(prev, sizeof(prev), "%+.3fm", t.front.track_width_m);
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string stn_prev(prev);

            rows.push_back(make_row(RowDef::Kind::Cycle, RowId::QuickPreset, "Quick Preset", "Left/Right to pick a preset, Enter/A to apply instantly", 0, 0, static_cast<float>(std::max(1, pc - 1)), 1, 0, pr_val, false));
            rows.push_back(make_submenu(1, "Suspension", "Ride height, air ride slam & auto-damped spring stiffness", susp_prev.c_str()));
            rows.push_back(make_submenu(2, "Wheels & Brakes", "Wheel size, rim size, width, brake discs & calipers", whl_prev.c_str()));
            rows.push_back(make_submenu(3, "Stance & Steering", "Track width poke, camber angle & real max steering lock", stn_prev.c_str()));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::SaveCarPreset, "Save For THIS Car (Plate)", "Save stance ONLY to this specific car (model + plate)", 0, 0, 0, 0, 0,
                snap.plate[0] == '\0' ? "NO PLATE" : (snap.has_car_preset ? "OVERWRITE" : "SAVE"), false));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::SettleVehicle, "Settle Vehicle On Ground", "Lift & settle tyres cleanly onto the road surface", 0, 0, 0, 0, 0, "[ENTER]", false));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::ResetFullStock, "Reset Full Vehicle to Stock", "Restore factory suspension, wheel size, stance & steering", 0, 0, 0, 0, 0, "[ENTER]", false));
            rows.push_back(make_row(RowDef::Kind::Cycle, RowId::UiMode, "Switch to Advanced Mode", "Unlock all 6 tabs (independent Front/Rear, presets & live telemetry) or press F / Y", 0, 0, 1, 1, 0, "< Basic >", false));
        } else if (sub == 1) { // Basic Suspension
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllRideHeight, "Ride Height (All)", "Lower (-) or raise (+) all four corners together", t.front.ride_height_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.ride_height_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllAirRide, "Air Ride / Slam (All)", "Hydraulic slam or monster lift across all wheels", t.front.air_ride_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.air_ride_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllSpringStiff, "Spring Stiffness (All)", "Stiffen (+) or soften (-) coils; auto-matches shock damping when enabled", t.front.spring_stiff, -5.0f, 15.0f, 0.25f, 0.0f, fmt_stiff(tb, t.front.spring_stiff), false));
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoMatchDamping, "Auto-Match Shock Damping", "Automatically scale shock damping with spring stiffness to prevent bouncing", 0, 0, 1, 1, 1, snap.auto_match_damping ? "ON" : "OFF", snap.auto_match_damping));
        } else if (sub == 2) { // Basic Wheels & Brakes
            rows.push_back(make_header("WHEELS & TYRES"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllWheelSize, "Wheel Size (All)", "Scale outer tyre & wheel size across all wheels", t.front.wheel_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.wheel_size_scale, f_tyre_r), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllRimSize, "Rim Size (All)", "Rim diameter / sidewall profile across all wheels", t.front.rim_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.rim_size_scale, f_rim_r), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllWheelWidth, "Wheel Width (All)", "Scale tyre & rim width across all wheels", t.front.wheel_width_scale, 0.40f, 2.50f, 0.03f, 1.0f, fmt_scale_m(tb, t.front.wheel_width_scale, f_width), false));
            rows.push_back(make_header("BRAKES"));
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::CustomBrakes, "Brake Customisation", "Toggle custom brake disc & caliper scaling (OFF restores stock)", 0, 0, 1, 1, 0, t.custom_brakes ? "ON" : "OFF", t.custom_brakes));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllBrakeDisc, "Brake Disc Size (All)", "Scale all brake discs independently (50%-220%)", t.front.brake_disc_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_disc_scale), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllBrakeCaliper, "Brake Caliper Size (All)", "Scale all brake calipers independently (50%-220%)", t.front.brake_caliper_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_caliper_scale), false));
        } else if (sub == 3) { // Basic Stance & Steering
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllTrackWidth, "Track Width / Poke (All)", "Push all wheels outward (+) or tuck inward (-)", t.front.track_width_m, -0.40f, 0.40f, 0.005f, 0.0f, fmt_m(tb, t.front.track_width_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::AllCamber, "Camber Angle (All)", "Negative tilts tops inward (stance) on all wheels", t.front.camber_deg, -45.0f, 45.0f, 0.5f, 0.0f, fmt_deg(tb, t.front.camber_deg), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::MaxSteeringAngle, "Max Steering Angle", "Real max front-wheel steering lock (affects turning radius & drift angle)", t.steering_lock_delta_deg, -20.0f, 35.0f, 1.0f, 0.0f, fmt_steer_lock(tb, snap), false));
        }
        return;
    }

    // ==================== ADVANCED MODE ====================
    if (tab_idx == 0) { // SUSPENSION
        if (sub == 0) {
            // Height preview
            bool h_mod = std::fabs(t.front.ride_height_m) >= 0.001f || std::fabs(t.rear.ride_height_m) >= 0.001f ||
                         std::fabs(t.front.air_ride_m) >= 0.001f    || std::fabs(t.rear.air_ride_m) >= 0.001f ||
                         std::fabs(t.front.travel_ext_m) >= 0.001f  || std::fabs(t.rear.travel_ext_m) >= 0.001f;
            if (h_mod) {
                std::snprintf(prev, sizeof(prev), "F:%+.2f R:%+.2f",
                    t.front.ride_height_m + t.front.air_ride_m, t.rear.ride_height_m + t.rear.air_ride_m);
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string h_prev(prev);

            // Physics springs/shocks preview
            bool p_mod = std::fabs(t.front.spring_stiff) >= 0.01f || std::fabs(t.rear.spring_stiff) >= 0.01f ||
                         std::fabs(t.front.damping_scale - 1.0f) >= 0.01f || std::fabs(t.rear.damping_scale - 1.0f) >= 0.01f;
            if (p_mod) {
                std::snprintf(prev, sizeof(prev), "%+.1f | %.2fx", t.front.spring_stiff, t.front.damping_scale);
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string p_prev(prev);

            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::SyncAxles, "Sync Front & Rear Axles", "Mirror front suspension edits to rear axle", 0, 0, 1, 1, 0, t.sync_axles ? "ON" : "OFF", t.sync_axles));
            rows.push_back(make_submenu(4, "Height & Air Ride", "Front/Rear ride height, air ride slam & suspension travel", h_prev.c_str()));
            rows.push_back(make_submenu(5, "Springs & Shocks", "Front/Rear spring stiffness, shock damping & auto-damping match", p_prev.c_str()));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::SettleVehicle, "Settle Vehicle On Ground", "Snap suspension cleanly onto the road surface", 0, 0, 0, 0, 0, "[ENTER]", false));
        } else if (sub == 4) { // Height & Air Ride
            rows.push_back(make_header("RIDE HEIGHT"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontRideHeight, "Front Ride Height", "Spring ride height offset (- lowers, + raises)", t.front.ride_height_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.ride_height_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearRideHeight, "Rear Ride Height", "Rear spring ride height offset (- lowers, + raises)", t.rear.ride_height_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.rear.ride_height_m), false));
            rows.push_back(make_header("AIR RIDE / SLAM"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontAirRide, "Front Air Ride / Slam", "Hydraulic bypass offset for extreme slam or lift", t.front.air_ride_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.air_ride_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearAirRide, "Rear Air Ride / Slam", "Rear hydraulic bypass offset for extreme slam or lift", t.rear.air_ride_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.rear.air_ride_m), false));
            rows.push_back(make_header("TRAVEL / DROOP"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontTravel, "Front Travel / Droop", "Lower travel extension (+ more droop for lift, - tighter)", t.front.travel_ext_m, -0.20f, 0.40f, 0.010f, 0.0f, fmt_m(tb, t.front.travel_ext_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearTravel, "Rear Travel / Droop", "Rear lower travel extension (+ more droop, - tighter)", t.rear.travel_ext_m, -0.20f, 0.40f, 0.010f, 0.0f, fmt_m(tb, t.rear.travel_ext_m), false));
        } else if (sub == 5) { // Springs & Shocks
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoMatchDamping, "Auto-Match Shock Damping", "Scale shock damping automatically with spring stiffness to prevent bouncing", 0, 0, 1, 1, 1, snap.auto_match_damping ? "ON" : "OFF", snap.auto_match_damping));
            rows.push_back(make_header("SPRING STIFFNESS"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontSpringStiff, "Front Spring Stiffness", "Per-instance spring rate offset (+ stiffer, - softer)", t.front.spring_stiff, -5.0f, 15.0f, 0.25f, 0.0f, fmt_stiff(tb, t.front.spring_stiff), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearSpringStiff, "Rear Spring Stiffness", "Rear spring rate offset (+ stiffer, - softer)", t.rear.spring_stiff, -5.0f, 15.0f, 0.25f, 0.0f, fmt_stiff(tb, t.rear.spring_stiff), false));
            rows.push_back(make_header("SHOCK DAMPING"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontDamping, "Front Shock Damping", "Compression & rebound damping multiplier (1.00x stock)", t.front.damping_scale, 0.10f, 4.00f, 0.05f, 1.0f, fmt_x(tb, t.front.damping_scale), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearDamping, "Rear Shock Damping", "Rear compression & rebound damping multiplier", t.rear.damping_scale, 0.10f, 4.00f, 0.05f, 1.0f, fmt_x(tb, t.rear.damping_scale), false));
        }
    } else if (tab_idx == 1) { // WHEELS
        if (sub == 0) {
            bool d_mod = std::fabs(t.front.wheel_size_scale - 1.0f) >= 0.005f  || std::fabs(t.rear.wheel_size_scale - 1.0f) >= 0.005f ||
                         std::fabs(t.front.rim_size_scale - 1.0f) >= 0.005f    || std::fabs(t.rear.rim_size_scale - 1.0f) >= 0.005f ||
                         std::fabs(t.front.wheel_width_scale - 1.0f) >= 0.005f || std::fabs(t.rear.wheel_width_scale - 1.0f) >= 0.005f;
            if (d_mod) {
                std::snprintf(prev, sizeof(prev), "%.0f%% | %.0f%%", t.front.wheel_size_scale * 100.0f, t.front.rim_size_scale * 100.0f);
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string d_prev(prev);

            if (t.custom_brakes) {
                std::snprintf(prev, sizeof(prev), "ON %.0f%%", t.front.brake_disc_scale * 100.0f);
            } else {
                std::snprintf(prev, sizeof(prev), "OFF");
            }
            std::string b_prev(prev);

            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::SyncAxles, "Sync Front & Rear Axles", "Mirror front wheel & brake dimensions to rear axle", 0, 0, 1, 1, 0, t.sync_axles ? "ON" : "OFF", t.sync_axles));
            rows.push_back(make_submenu(7, "Tyres & Rims", "Front/Rear wheel size, rim size, width & sidewall ratio lock", d_prev.c_str()));
            rows.push_back(make_submenu(8, "Brakes (Discs & Calipers)", "Toggle custom brakes + independent Front/Rear disc & caliper size", b_prev.c_str()));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::FixTyres, "Fix Burst Tyres & Refresh", "Repair all tyres and force visual wheel mesh sync", 0, 0, 0, 0, 0, "[ENTER]", false));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::ResetWheelsBrakes, "Reset Wheel & Brake Sizes", "Restore factory tyre, rim, width, brake disc & caliper sizes", 0, 0, 0, 0, 0, "[ENTER]", false));
        } else if (sub == 7) { // Tyres & Rims
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::LockSidewall, "Lock Rim-to-Tyre Ratio", "Scale rim proportionally when resizing wheel", 0, 0, 1, 1, 0, snap.lock_sidewall ? "ON" : "OFF", snap.lock_sidewall));
            rows.push_back(make_header("WHEEL SIZE"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontWheelSize, "Front Wheel Size", "Outer tyre + wheel radius (visual & physics collider)", t.front.wheel_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.wheel_size_scale, f_tyre_r), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearWheelSize, "Rear Wheel Size", "Rear outer tyre + wheel radius (staggered big/little)", t.rear.wheel_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.rear.wheel_size_scale, r_tyre_r), false));
            rows.push_back(make_header("RIM SIZE"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontRimSize, "Front Rim Size", "Rim diameter / sidewall profile (higher = low-profile)", t.front.rim_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.rim_size_scale, f_rim_r), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearRimSize, "Rear Rim Size", "Rear rim diameter / sidewall profile", t.rear.rim_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.rear.rim_size_scale, r_rim_r), false));
            rows.push_back(make_header("WHEEL WIDTH"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontWheelWidth, "Front Wheel Width", "Front tyre & rim visual + physics width", t.front.wheel_width_scale, 0.40f, 2.50f, 0.03f, 1.0f, fmt_scale_m(tb, t.front.wheel_width_scale, f_width), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearWheelWidth, "Rear Wheel Width", "Rear tyre & rim visual + physics width (fat drag slicks)", t.rear.wheel_width_scale, 0.40f, 2.50f, 0.03f, 1.0f, fmt_scale_m(tb, t.rear.wheel_width_scale, r_width), false));
        } else if (sub == 8) { // Brakes
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::CustomBrakes, "Brake Customisation", "Toggle custom brake disc & caliper scaling (OFF restores stock)", 0, 0, 1, 1, 0, t.custom_brakes ? "ON" : "OFF", t.custom_brakes));
            rows.push_back(make_header("BRAKE DISC SIZE"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontBrakeDisc, "Front Brake Disc Size", "Independent front brake rotor diameter scale (50%-220%)", t.front.brake_disc_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_disc_scale), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearBrakeDisc, "Rear Brake Disc Size", "Independent rear brake rotor diameter scale (50%-220%)", t.rear.brake_disc_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.rear.brake_disc_scale), false));
            rows.push_back(make_header("BRAKE CALIPER SIZE"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontBrakeCaliper, "Front Brake Caliper Size", "Independent front caliper scale & radial fit (50%-220%)", t.front.brake_caliper_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_caliper_scale), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearBrakeCaliper, "Rear Brake Caliper Size", "Independent rear caliper scale & radial fit (50%-220%)", t.rear.brake_caliper_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.rear.brake_caliper_scale), false));
        }
    } else if (tab_idx == 2) { // STANCE
        if (sub == 0) {
            bool trk_mod = std::fabs(t.front.track_width_m) >= 0.001f || std::fabs(t.rear.track_width_m) >= 0.001f ||
                           std::fabs(t.front.hub_offset_m) >= 0.001f  || std::fabs(t.rear.hub_offset_m) >= 0.001f;
            if (trk_mod) {
                std::snprintf(prev, sizeof(prev), "F:%+.2f R:%+.2f", t.front.track_width_m, t.rear.track_width_m);
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string trk_prev(prev);

            bool cmb_mod = std::fabs(t.front.camber_deg) >= 0.1f || std::fabs(t.rear.camber_deg) >= 0.1f ||
                           std::fabs(t.steering_lock_delta_deg) >= 0.1f;
            if (cmb_mod) {
                if (snap.has_steer_lock && std::fabs(t.steering_lock_delta_deg) >= 0.1f) {
                    std::snprintf(prev, sizeof(prev), "%+.1fd | %.0fd", t.front.camber_deg,
                        clampf(snap.stock_steer_deg + t.steering_lock_delta_deg, 12.0f, 75.0f));
                } else {
                    std::snprintf(prev, sizeof(prev), "F:%+.1f R:%+.1f", t.front.camber_deg, t.rear.camber_deg);
                }
            } else {
                std::snprintf(prev, sizeof(prev), "Stock");
            }
            std::string cmb_prev(prev);

            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::SyncAxles, "Sync Front & Rear Axles", "Mirror front stance values to rear axle", 0, 0, 1, 1, 0, t.sync_axles ? "ON" : "OFF", t.sync_axles));
            rows.push_back(make_submenu(9, "Track & Hub Spacers", "Front/Rear track width poke & hub spacer offset", trk_prev.c_str()));
            rows.push_back(make_submenu(10, "Camber & Steering Lock", "Front/Rear camber angle & real max front-wheel steering angle", cmb_prev.c_str()));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::CopyFrontToRear, "Copy Front -> Rear Axle", "Duplicate all Front suspension, wheel & stance values", 0, 0, 0, 0, 0, "[ENTER]", false));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::ResetFullStock, "Reset Full Vehicle to Stock", "Restore every suspension, wheel, stance & steering field", 0, 0, 0, 0, 0, "[ENTER]", false));
        } else if (sub == 9) { // Track & Hub Spacers
            rows.push_back(make_header("TRACK WIDTH"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontTrackWidth, "Front Track Width", "Push front wheels outward (+) or tuck inward (-)", t.front.track_width_m, -0.40f, 0.40f, 0.005f, 0.0f, fmt_m(tb, t.front.track_width_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearTrackWidth, "Rear Track Width", "Push rear wheels outward (+) or tuck inward (-)", t.rear.track_width_m, -0.40f, 0.40f, 0.005f, 0.0f, fmt_m(tb, t.rear.track_width_m), false));
            rows.push_back(make_header("HUB / SPACER OFFSET"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontHubOffset, "Front Hub / Spacer Offset", "Fine-tune rim/hub spacer offset relative to brakes", t.front.hub_offset_m, -0.30f, 0.30f, 0.005f, 0.0f, fmt_m(tb, t.front.hub_offset_m), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearHubOffset, "Rear Hub / Spacer Offset", "Fine-tune rear rim/hub spacer offset", t.rear.hub_offset_m, -0.30f, 0.30f, 0.005f, 0.0f, fmt_m(tb, t.rear.hub_offset_m), false));
        } else if (sub == 10) { // Camber & Steering Lock
            rows.push_back(make_header("CAMBER ANGLE"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::FrontCamber, "Front Camber Angle", "Negative tilts top inward (stance), positive tilts out", t.front.camber_deg, -45.0f, 45.0f, 0.5f, 0.0f, fmt_deg(tb, t.front.camber_deg), false));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::RearCamber, "Rear Camber Angle", "Rear wheel camber angle in degrees", t.rear.camber_deg, -45.0f, 45.0f, 0.5f, 0.0f, fmt_deg(tb, t.rear.camber_deg), false));
            rows.push_back(make_header("STEERING ANGLE (HANDLING)"));
            rows.push_back(make_row(RowDef::Kind::Slider, RowId::MaxSteeringAngle, "Max Steering Angle", "Real max front-wheel steering lock (affects turning radius & drift angle)", t.steering_lock_delta_deg, -20.0f, 35.0f, 1.0f, 0.0f, fmt_steer_lock(tb, snap), false));
        }
    } else if (tab_idx == 3) { // PRESETS
        if (sub == 0) {
            int pcount = 0;
            builtin_presets(&pcount);
            char bp_prev[40];
            std::snprintf(bp_prev, sizeof(bp_prev), "%d Presets", pcount);
            int used_slots = 0;
            for (int s = 0; s < 5; ++s) if (snap.custom_slot_used[s]) ++used_slots;
            char sl_prev[40];
            std::snprintf(sl_prev, sizeof(sl_prev), "%d / 5 Used", used_slots);

            rows.push_back(make_submenu(11, "Built-in Presets", "One-click stance builds (Flush, Slammed, Drift Spec, Track, Donk, Off-Road, Squat)", bp_prev));
            rows.push_back(make_submenu(12, "This Car (Plate Save)", "Save, delete & auto-apply stance tied ONLY to this car's plate",
                snap.has_car_preset ? "SAVED" : (snap.plate[0] ? snap.plate : "None")));
            rows.push_back(make_submenu(13, "Vehicle Model Presets", "Save, delete & auto-apply stance for all cars sharing this model",
                snap.has_model_preset ? "SAVED" : "None"));
            rows.push_back(make_submenu(14, "Custom Slots (1-5)", "Save & recall up to 5 universal stance builds across any vehicle", sl_prev));
        } else if (sub == 11) { // Built-in Presets
            int pcount = 0;
            const NamedPreset* presets = builtin_presets(&pcount);
            for (int i = 0; i < pcount; ++i) {
                rows.push_back(make_row(RowDef::Kind::Action, RowId::BuiltinPreset, presets[i].name, presets[i].desc, 0, 0, 0, 0, 0, "APPLY", false, false, i));
            }
        } else if (sub == 12) { // This Car (Plate Save)
            rows.push_back(make_row(RowDef::Kind::Action, RowId::SaveCarPreset, "Save For THIS Car (Plate)", "Save stance ONLY to this specific car (model + license plate)", 0, 0, 0, 0, 0,
                snap.plate[0] == '\0' ? "NO PLATE" : (snap.has_car_preset ? "OVERWRITE" : "SAVE"), false));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::DeleteCarPreset, "Delete THIS Car Preset", "Remove saved stance for this specific car plate", 0, 0, 0, 0, 0,
                snap.has_car_preset ? "DELETE" : "NONE", false));
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoApplyCars, "Auto-Apply Saved Cars", "Auto-restore stance on saved personal/plated cars", 0, 0, 1, 1, 1, snap.auto_apply_cars ? "ON" : "OFF", snap.auto_apply_cars));
        } else if (sub == 13) { // Vehicle Model Presets
            rows.push_back(make_row(RowDef::Kind::Action, RowId::SaveModelPreset, "Save For All Of This Model", "Persist setup for EVERY vehicle sharing this model hash", 0, 0, 0, 0, 0, snap.has_model_preset ? "OVERWRITE" : "SAVE", false));
            rows.push_back(make_row(RowDef::Kind::Action, RowId::DeleteModelPreset, "Delete This Model Preset", "Remove saved all-model preset for this vehicle hash", 0, 0, 0, 0, 0, snap.has_model_preset ? "DELETE" : "NONE", false));
            rows.push_back(make_row(RowDef::Kind::Toggle, RowId::AutoApplyModels, "Auto-Apply Saved Models", "Fallback: apply model preset to all cars of same model", 0, 0, 1, 1, 1, snap.auto_apply_models ? "ON" : "OFF", snap.auto_apply_models));
        } else if (sub == 14) { // Custom Slots
            static const char* kSlotLabels[5] = { "Custom Slot 1", "Custom Slot 2", "Custom Slot 3", "Custom Slot 4", "Custom Slot 5" };
            for (int s = 0; s < 5; ++s) {
                rows.push_back(make_row(
                    RowDef::Kind::Action, RowId::CustomSlot,
                    kSlotLabels[s],
                    "ENTER to Load | RIGHT to Save current tuning into slot",
                    0, 0, 0, 0, 0,
                    snap.custom_slot_used[s] ? "LOAD / >SAVE" : "EMPTY / >SAVE",
                    false, false, s));
            }
        }
    }
}

static int first_interactive_row(const RowList& rows) noexcept {
    for (int i = 0; i < rows.size(); ++i) {
        if (rows[i].kind != RowDef::Kind::Header) return i;
    }
    return 0;
}

static int step_interactive_row(const RowList& rows, int cur, int dir) noexcept {
    const int n = rows.size();
    if (n <= 0) return 0;
    for (int tries = 0; tries < n; ++tries) {
        cur = (cur + dir + n) % n;
        if (rows[cur].kind != RowDef::Kind::Header) return cur;
    }
    return 0;
}

} // namespace

UiMenu::UiMenu(StanceEngine& engine) : engine_(engine) {}

UiMenu::~UiMenu() {
    shutdown();
}

void UiMenu::start_pad_thread() {
    std::lock_guard<std::mutex> lk(pad_stop_mtx_);
    if (pad_started_ || pad_stop_) return;
    pad_started_ = true;
    pad_thread_ = std::thread(&UiMenu::pad_thread_main, this);
}

void UiMenu::shutdown() {
    {
        std::lock_guard<std::mutex> lk(pad_stop_mtx_);
        pad_stop_ = true;
    }
    pad_cv_.notify_all();
    if (pad_thread_.joinable()) {
        pad_thread_.join();
    }
}

void UiMenu::sync_from_engine() {
    std::lock_guard<std::mutex> lk(mtx_);
    int lt = engine_.last_tab();
    if (lt >= 0 && lt < static_cast<int>(Tab::Count)) {
        tab_ = static_cast<Tab>(lt);
    }
    int bt = engine_.last_basic_tab();
    if (bt >= 0 && bt < 2) {
        basic_tab_ = bt;
    }
    submenu_       = Submenu::None;
    parent_row_    = 0;
    selected_row_  = 0;
    scroll_offset_ = 0;
}

void UiMenu::toggle() {
    std::lock_guard<std::mutex> lk(mtx_);
    open_ = !open_;
    capturing_hotkey_  = false;
    capturing_pad_     = false;
    pad_capture_armed_ = false;
    pad_capture_peak_  = 0;
    open_atomic_.store(open_, std::memory_order_relaxed);
    engine_.set_menu_open_hint(open_);
    held_left_ = held_right_ = held_up_ = held_down_ = false;
    wake_overlay();
}

bool UiMenu::is_open() const {
    return open_atomic_.load(std::memory_order_relaxed);
}

void UiMenu::clamp_selection_to_interactive() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    RowList rows;
    build_current_rows(snap.advanced_mode, static_cast<int>(tab_), basic_tab_,
        static_cast<uint8_t>(submenu_), snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
    if (rows.size() <= 0) {
        selected_row_ = 0;
        return;
    }
    if (selected_row_ < 0 || selected_row_ >= rows.size() || rows[selected_row_].kind == RowDef::Kind::Header) {
        selected_row_ = first_interactive_row(rows);
    }
}

void UiMenu::enter_submenu(Submenu sub) {
    parent_row_    = selected_row_;
    submenu_       = sub;
    selected_row_  = 0;
    scroll_offset_ = 0;
    clamp_selection_to_interactive();
}

void UiMenu::exit_submenu() {
    submenu_       = Submenu::None;
    selected_row_  = parent_row_;
    scroll_offset_ = 0;
    clamp_selection_to_interactive();
}

void UiMenu::handle_action_back() {
    if (capturing_hotkey_) {
        capturing_hotkey_ = false;
        engine_.show_toast("Hotkey capture cancelled", 1.8);
        return;
    }
    if (capturing_pad_) {
        capturing_pad_     = false;
        pad_capture_armed_ = false;
        pad_capture_peak_  = 0;
        engine_.show_toast("Controller bind capture cancelled", 1.8);
        return;
    }
    if (submenu_ != Submenu::None) {
        exit_submenu();
        return;
    }
    open_ = false;
    open_atomic_.store(false, std::memory_order_relaxed);
    engine_.set_menu_open_hint(false);
    held_left_ = held_right_ = held_up_ = held_down_ = false;
}

void UiMenu::handle_toggle_ui_mode() {
    capturing_hotkey_  = false;
    capturing_pad_     = false;
    pad_capture_armed_ = false;
    pad_capture_peak_  = 0;
    bool next_adv = !engine_.advanced_mode();
    engine_.set_advanced_mode(next_adv);

    const bool stay_in_settings_sub = is_settings_submenu(static_cast<uint8_t>(submenu_));
    if (next_adv) {
        tab_ = (basic_tab_ == 1 || stay_in_settings_sub) ? Tab::Settings : Tab::Suspension;
    } else {
        basic_tab_ = (tab_ == Tab::Settings || stay_in_settings_sub) ? 1 : 0;
    }
    engine_.set_last_tabs(static_cast<int>(tab_), basic_tab_);
    if (!stay_in_settings_sub) {
        submenu_       = Submenu::None;
        parent_row_    = 0;
        selected_row_  = 0;
        scroll_offset_ = 0;
    }
    clamp_selection_to_interactive();
}

void UiMenu::handle_tab_delta(int delta) {
    capturing_hotkey_  = false;
    capturing_pad_     = false;
    pad_capture_armed_ = false;
    pad_capture_peak_  = 0;
    submenu_           = Submenu::None;
    parent_row_        = 0;
    if (!engine_.advanced_mode()) {
        basic_tab_ = (basic_tab_ + delta) % 2;
        if (basic_tab_ < 0) basic_tab_ += 2;
        engine_.set_last_tabs(static_cast<int>(tab_), basic_tab_);
        selected_row_  = 0;
        scroll_offset_ = 0;
        return;
    }
    int n = static_cast<int>(Tab::Count);
    int next = (static_cast<int>(tab_) + delta) % n;
    if (next < 0) next += n;
    tab_ = static_cast<Tab>(next);
    engine_.set_last_tabs(static_cast<int>(tab_), basic_tab_);
    selected_row_  = 0;
    scroll_offset_ = 0;
}

void UiMenu::handle_action_up() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    RowList rows;
    build_current_rows(snap.advanced_mode, static_cast<int>(tab_), basic_tab_,
        static_cast<uint8_t>(submenu_), snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
    if (rows.size() <= 0) return;
    selected_row_ = step_interactive_row(rows, selected_row_, -1);
}

void UiMenu::handle_action_down() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    RowList rows;
    build_current_rows(snap.advanced_mode, static_cast<int>(tab_), basic_tab_,
        static_cast<uint8_t>(submenu_), snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
    if (rows.size() <= 0) return;
    selected_row_ = step_interactive_row(rows, selected_row_, +1);
}

void UiMenu::handle_action_adjust(int dir, bool fine, bool coarse) {
    if (dir == 0) return;
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    RowList rows;
    build_current_rows(snap.advanced_mode, static_cast<int>(tab_), basic_tab_,
        static_cast<uint8_t>(submenu_), snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
    if (selected_row_ < 0 || selected_row_ >= rows.size()) return;
    const RowDef& r = rows[selected_row_];

    if (r.kind == RowDef::Kind::Submenu) {
        if (dir > 0) enter_submenu(static_cast<Submenu>(r.arg));
        return;
    }

    VehicleTuning t = snap.tuning;
    float mult  = fine ? 0.20f : (coarse ? 3.0f : 1.0f);
    float delta = static_cast<float>(dir) * r.step * mult;

    auto apply_wheel_size = [&](AxleTuning& ax) {
        float prev = ax.wheel_size_scale;
        ax.wheel_size_scale = clampf(ax.wheel_size_scale + delta, r.lo, r.hi);
        if (snap.lock_sidewall && prev > 0.01f) {
            float ratio = ax.wheel_size_scale / prev;
            ax.rim_size_scale = clampf(ax.rim_size_scale * ratio, 0.45f, 2.50f);
        }
    };

    switch (r.id) {
    // Toggles & Cycles
    case RowId::SyncAxles:
        t.sync_axles = !t.sync_axles;
        if (t.sync_axles) t.rear = t.front;
        engine_.set_tuning(t, true);
        return;
    case RowId::LockSidewall:
        engine_.set_lock_sidewall(!snap.lock_sidewall);
        return;
    case RowId::AutoMatchDamping:
        engine_.set_auto_match_damping(!snap.auto_match_damping);
        return;
    case RowId::CustomBrakes:
        t.custom_brakes = !t.custom_brakes;
        engine_.set_tuning(t, true);
        engine_.show_toast(t.custom_brakes ? "Brake Customisation: ON" : "Brake Customisation: OFF (stock restored)", 1.8);
        return;
    case RowId::QuickPreset: {
        int pc = 0;
        builtin_presets(&pc);
        if (pc > 0) basic_preset_ = (basic_preset_ + (dir > 0 ? 1 : -1) + pc) % pc;
        return;
    }
    case RowId::UiMode:          handle_toggle_ui_mode(); return;
    case RowId::MenuPosition:    engine_.toggle_menu_pos(); return;
    case RowId::AccentColor:     engine_.cycle_accent_color(dir); return;
    case RowId::PadMenuBind:     engine_.cycle_pad_menu_bind(dir); return;
    case RowId::LockControls:    engine_.set_lock_controls(!snap.lock_controls); return;
    case RowId::AutoApplyCars:   engine_.set_auto_apply_cars(!snap.auto_apply_cars); return;
    case RowId::AutoApplyModels: engine_.set_auto_apply_models(!snap.auto_apply_models); return;
    case RowId::CustomSlot:
        if (dir > 0) engine_.save_custom_slot(r.arg);
        else         engine_.load_custom_slot(r.arg);
        return;

    // Basic combined sliders
    case RowId::AllRideHeight:    t.front.ride_height_m    = t.rear.ride_height_m    = clampf(t.front.ride_height_m    + delta, r.lo, r.hi); break;
    case RowId::AllAirRide:       t.front.air_ride_m       = t.rear.air_ride_m       = clampf(t.front.air_ride_m       + delta, r.lo, r.hi); break;
    case RowId::AllSpringStiff:
        t.front.spring_stiff = t.rear.spring_stiff = clampf(t.front.spring_stiff + delta, r.lo, r.hi);
        if (snap.auto_match_damping) {
            t.front.damping_scale = compute_matched_damping(snap, false, t.front.spring_stiff);
            t.rear.damping_scale  = compute_matched_damping(snap, true,  t.rear.spring_stiff);
        }
        break;
    case RowId::AllWheelSize: {
        float prev = t.front.wheel_size_scale;
        float nv   = clampf(prev + delta, r.lo, r.hi);
        t.front.wheel_size_scale = t.rear.wheel_size_scale = nv;
        if (snap.lock_sidewall && prev > 0.01f) {
            float nr = clampf(t.front.rim_size_scale * (nv / prev), 0.45f, 2.50f);
            t.front.rim_size_scale = t.rear.rim_size_scale = nr;
        }
        break;
    }
    case RowId::AllRimSize:       t.front.rim_size_scale    = t.rear.rim_size_scale    = clampf(t.front.rim_size_scale    + delta, r.lo, r.hi); break;
    case RowId::AllWheelWidth:    t.front.wheel_width_scale = t.rear.wheel_width_scale = clampf(t.front.wheel_width_scale + delta, r.lo, r.hi); break;
    case RowId::AllTrackWidth:    t.front.track_width_m     = t.rear.track_width_m     = clampf(t.front.track_width_m     + delta, r.lo, r.hi); break;
    case RowId::AllCamber:        t.front.camber_deg        = t.rear.camber_deg        = clampf(t.front.camber_deg        + delta, r.lo, r.hi); break;
    case RowId::AllBrakeDisc:
        if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
        t.front.brake_disc_scale = t.rear.brake_disc_scale = clampf(t.front.brake_disc_scale + delta, r.lo, r.hi);
        break;
    case RowId::AllBrakeCaliper:
        if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
        t.front.brake_caliper_scale = t.rear.brake_caliper_scale = clampf(t.front.brake_caliper_scale + delta, r.lo, r.hi);
        break;

    // Advanced independent sliders
    case RowId::FrontRideHeight:  t.front.ride_height_m    = clampf(t.front.ride_height_m    + delta, r.lo, r.hi); break;
    case RowId::RearRideHeight:   t.rear.ride_height_m     = clampf(t.rear.ride_height_m     + delta, r.lo, r.hi); if (t.sync_axles) t.front.ride_height_m    = t.rear.ride_height_m;    break;
    case RowId::FrontAirRide:     t.front.air_ride_m       = clampf(t.front.air_ride_m       + delta, r.lo, r.hi); break;
    case RowId::RearAirRide:      t.rear.air_ride_m        = clampf(t.rear.air_ride_m        + delta, r.lo, r.hi); if (t.sync_axles) t.front.air_ride_m       = t.rear.air_ride_m;       break;
    case RowId::FrontTravel:      t.front.travel_ext_m     = clampf(t.front.travel_ext_m     + delta, r.lo, r.hi); break;
    case RowId::RearTravel:       t.rear.travel_ext_m      = clampf(t.rear.travel_ext_m      + delta, r.lo, r.hi); if (t.sync_axles) t.front.travel_ext_m     = t.rear.travel_ext_m;     break;
    case RowId::FrontSpringStiff:
        t.front.spring_stiff = clampf(t.front.spring_stiff + delta, r.lo, r.hi);
        if (snap.auto_match_damping) {
            t.front.damping_scale = compute_matched_damping(snap, false, t.front.spring_stiff);
        }
        break;
    case RowId::RearSpringStiff:
        t.rear.spring_stiff = clampf(t.rear.spring_stiff + delta, r.lo, r.hi);
        if (snap.auto_match_damping) {
            t.rear.damping_scale = compute_matched_damping(snap, true, t.rear.spring_stiff);
        }
        if (t.sync_axles) {
            t.front.spring_stiff  = t.rear.spring_stiff;
            t.front.damping_scale = t.rear.damping_scale;
        }
        break;
    case RowId::FrontDamping:     t.front.damping_scale    = clampf(t.front.damping_scale    + delta, r.lo, r.hi); break;
    case RowId::RearDamping:      t.rear.damping_scale     = clampf(t.rear.damping_scale     + delta, r.lo, r.hi); if (t.sync_axles) t.front.damping_scale    = t.rear.damping_scale;    break;

    case RowId::FrontWheelSize:   apply_wheel_size(t.front); break;
    case RowId::RearWheelSize:    apply_wheel_size(t.rear); if (t.sync_axles) t.front = t.rear; break;
    case RowId::FrontRimSize:     t.front.rim_size_scale    = clampf(t.front.rim_size_scale    + delta, r.lo, r.hi); break;
    case RowId::RearRimSize:      t.rear.rim_size_scale     = clampf(t.rear.rim_size_scale     + delta, r.lo, r.hi); if (t.sync_axles) t.front.rim_size_scale    = t.rear.rim_size_scale;    break;
    case RowId::FrontWheelWidth:  t.front.wheel_width_scale = clampf(t.front.wheel_width_scale + delta, r.lo, r.hi); break;
    case RowId::RearWheelWidth:   t.rear.wheel_width_scale  = clampf(t.rear.wheel_width_scale  + delta, r.lo, r.hi); if (t.sync_axles) t.front.wheel_width_scale = t.rear.wheel_width_scale; break;
    case RowId::FrontBrakeDisc:
        if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
        t.front.brake_disc_scale = clampf(t.front.brake_disc_scale + delta, r.lo, r.hi);
        break;
    case RowId::RearBrakeDisc:
        if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
        t.rear.brake_disc_scale = clampf(t.rear.brake_disc_scale + delta, r.lo, r.hi);
        if (t.sync_axles) t.front.brake_disc_scale = t.rear.brake_disc_scale;
        break;
    case RowId::FrontBrakeCaliper:
        if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
        t.front.brake_caliper_scale = clampf(t.front.brake_caliper_scale + delta, r.lo, r.hi);
        break;
    case RowId::RearBrakeCaliper:
        if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
        t.rear.brake_caliper_scale = clampf(t.rear.brake_caliper_scale + delta, r.lo, r.hi);
        if (t.sync_axles) t.front.brake_caliper_scale = t.rear.brake_caliper_scale;
        break;

    case RowId::FrontTrackWidth:  t.front.track_width_m = clampf(t.front.track_width_m + delta, r.lo, r.hi); break;
    case RowId::RearTrackWidth:   t.rear.track_width_m  = clampf(t.rear.track_width_m  + delta, r.lo, r.hi); if (t.sync_axles) t.front.track_width_m = t.rear.track_width_m; break;
    case RowId::FrontHubOffset:   t.front.hub_offset_m  = clampf(t.front.hub_offset_m  + delta, r.lo, r.hi); break;
    case RowId::RearHubOffset:    t.rear.hub_offset_m   = clampf(t.rear.hub_offset_m   + delta, r.lo, r.hi); if (t.sync_axles) t.front.hub_offset_m  = t.rear.hub_offset_m;  break;
    case RowId::FrontCamber:      t.front.camber_deg    = clampf(t.front.camber_deg    + delta, r.lo, r.hi); break;
    case RowId::RearCamber:       t.rear.camber_deg     = clampf(t.rear.camber_deg     + delta, r.lo, r.hi); if (t.sync_axles) t.front.camber_deg    = t.rear.camber_deg;    break;
    case RowId::MaxSteeringAngle: t.steering_lock_delta_deg = clampf(t.steering_lock_delta_deg + delta, r.lo, r.hi); break;

    default: return;
    }

    engine_.set_tuning(t, true);
}

void UiMenu::handle_action_accept() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    RowList rows;
    build_current_rows(snap.advanced_mode, static_cast<int>(tab_), basic_tab_,
        static_cast<uint8_t>(submenu_), snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
    if (selected_row_ < 0 || selected_row_ >= rows.size()) return;
    const RowDef& r = rows[selected_row_];

    if (r.kind == RowDef::Kind::Submenu) {
        enter_submenu(static_cast<Submenu>(r.arg));
        return;
    }

    VehicleTuning t = snap.tuning;
    switch (r.id) {
    case RowId::SyncAxles:
        t.sync_axles = !t.sync_axles;
        if (t.sync_axles) t.rear = t.front;
        engine_.set_tuning(t, true);
        break;
    case RowId::LockSidewall:
        engine_.set_lock_sidewall(!snap.lock_sidewall);
        break;
    case RowId::AutoMatchDamping:
        engine_.set_auto_match_damping(!snap.auto_match_damping);
        break;
    case RowId::CustomBrakes:
        t.custom_brakes = !t.custom_brakes;
        engine_.set_tuning(t, true);
        engine_.show_toast(t.custom_brakes ? "Brake Customisation: ON" : "Brake Customisation: OFF (stock restored)", 1.8);
        break;
    case RowId::SettleVehicle:
        engine_.settle_vehicle_on_ground();
        break;
    case RowId::FixTyres:
        engine_.repair_and_clean_wheels();
        break;
    case RowId::ResetWheelsBrakes:
        t.custom_brakes             = false;
        t.front.wheel_size_scale    = 1.0f; t.rear.wheel_size_scale    = 1.0f;
        t.front.rim_size_scale      = 1.0f; t.rear.rim_size_scale      = 1.0f;
        t.front.wheel_width_scale   = 1.0f; t.rear.wheel_width_scale   = 1.0f;
        t.front.brake_disc_scale    = 1.0f; t.rear.brake_disc_scale    = 1.0f;
        t.front.brake_caliper_scale = 1.0f; t.rear.brake_caliper_scale = 1.0f;
        engine_.set_tuning(t, true);
        engine_.show_toast("Reset wheel & brake sizes to stock");
        break;
    case RowId::CopyFrontToRear:
        t.rear = t.front;
        engine_.set_tuning(t, true);
        engine_.show_toast("Copied Front axle settings to Rear");
        break;
    case RowId::ResetFullStock:
        engine_.reset_current_to_stock();
        break;
    case RowId::QuickPreset:
        engine_.apply_builtin_preset(basic_preset_);
        break;
    case RowId::BuiltinPreset:
        engine_.apply_builtin_preset(r.arg);
        break;
    case RowId::SaveCarPreset:
        engine_.save_car_preset();
        break;
    case RowId::DeleteCarPreset:
        engine_.delete_car_preset();
        break;
    case RowId::AutoApplyCars:
        engine_.set_auto_apply_cars(!snap.auto_apply_cars);
        break;
    case RowId::SaveModelPreset:
        engine_.save_model_preset();
        break;
    case RowId::DeleteModelPreset:
        engine_.delete_model_preset();
        break;
    case RowId::AutoApplyModels:
        engine_.set_auto_apply_models(!snap.auto_apply_models);
        break;
    case RowId::CustomSlot:
        engine_.load_custom_slot(r.arg);
        break;
    case RowId::UiMode:
        handle_toggle_ui_mode();
        break;
    case RowId::MenuPosition:
        engine_.toggle_menu_pos();
        break;
    case RowId::AccentColor:
        engine_.cycle_accent_color(+1);
        break;
    case RowId::MenuHotkey:
        capturing_pad_    = false;
        capturing_hotkey_ = true;
        break;
    case RowId::PadMenuBind:
        capturing_hotkey_  = false;
        capturing_pad_     = true;
        pad_capture_armed_ = false;
        pad_capture_peak_  = 0;
        break;
    case RowId::LockControls:
        engine_.set_lock_controls(!snap.lock_controls);
        break;
    case RowId::ResetBinds:
        engine_.set_menu_key({ 0xDB, MOD_CTRL });
        engine_.set_pad_menu_bind({ static_cast<uint16_t>(PAD_LB | PAD_DOWN) });
        engine_.show_toast("Reset binds to Ctrl+[ & LB+Down", 2.4);
        break;
    default:
        break;
    }
}

void UiMenu::handle_action_reset_item() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    RowList rows;
    build_current_rows(snap.advanced_mode, static_cast<int>(tab_), basic_tab_,
        static_cast<uint8_t>(submenu_), snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
    if (selected_row_ < 0 || selected_row_ >= rows.size()) return;
    const RowDef& r = rows[selected_row_];

    VehicleTuning t = snap.tuning;
    switch (r.id) {
    case RowId::MenuPosition: engine_.set_menu_pos_right(false); return;
    case RowId::MenuHotkey:   engine_.set_menu_key({ 0xDB, MOD_CTRL }); return;
    case RowId::PadMenuBind:  engine_.set_pad_menu_bind({ static_cast<uint16_t>(PAD_LB | PAD_DOWN) }); return;

    case RowId::AllRideHeight:    t.front.ride_height_m    = t.rear.ride_height_m    = 0.0f; break;
    case RowId::AllAirRide:       t.front.air_ride_m       = t.rear.air_ride_m       = 0.0f; break;
    case RowId::AllSpringStiff:
        t.front.spring_stiff = t.rear.spring_stiff = 0.0f;
        if (snap.auto_match_damping) t.front.damping_scale = t.rear.damping_scale = 1.0f;
        break;
    case RowId::AllWheelSize:
        t.front.wheel_size_scale = t.rear.wheel_size_scale = 1.0f;
        if (snap.lock_sidewall) t.front.rim_size_scale = t.rear.rim_size_scale = 1.0f;
        break;
    case RowId::AllRimSize:       t.front.rim_size_scale      = t.rear.rim_size_scale      = 1.0f; break;
    case RowId::AllWheelWidth:    t.front.wheel_width_scale   = t.rear.wheel_width_scale   = 1.0f; break;
    case RowId::AllTrackWidth:    t.front.track_width_m       = t.rear.track_width_m       = 0.0f; break;
    case RowId::AllCamber:        t.front.camber_deg          = t.rear.camber_deg          = 0.0f; break;
    case RowId::CustomBrakes:     t.custom_brakes             = false; break;
    case RowId::AllBrakeDisc:     t.front.brake_disc_scale    = t.rear.brake_disc_scale    = 1.0f; break;
    case RowId::AllBrakeCaliper:  t.front.brake_caliper_scale = t.rear.brake_caliper_scale = 1.0f; break;

    case RowId::FrontRideHeight:  t.front.ride_height_m       = 0.0f; break;
    case RowId::RearRideHeight:   t.rear.ride_height_m        = 0.0f; break;
    case RowId::FrontAirRide:     t.front.air_ride_m          = 0.0f; break;
    case RowId::RearAirRide:      t.rear.air_ride_m           = 0.0f; break;
    case RowId::FrontTravel:      t.front.travel_ext_m        = 0.0f; break;
    case RowId::RearTravel:       t.rear.travel_ext_m         = 0.0f; break;
    case RowId::FrontSpringStiff:
        t.front.spring_stiff = 0.0f;
        if (snap.auto_match_damping) t.front.damping_scale = 1.0f;
        break;
    case RowId::RearSpringStiff:
        t.rear.spring_stiff = 0.0f;
        if (snap.auto_match_damping) t.rear.damping_scale = 1.0f;
        break;
    case RowId::FrontDamping:     t.front.damping_scale       = 1.0f; break;
    case RowId::RearDamping:      t.rear.damping_scale        = 1.0f; break;

    case RowId::FrontWheelSize:   t.front.wheel_size_scale    = 1.0f; break;
    case RowId::RearWheelSize:    t.rear.wheel_size_scale     = 1.0f; break;
    case RowId::FrontRimSize:     t.front.rim_size_scale      = 1.0f; break;
    case RowId::RearRimSize:      t.rear.rim_size_scale       = 1.0f; break;
    case RowId::FrontWheelWidth:  t.front.wheel_width_scale   = 1.0f; break;
    case RowId::RearWheelWidth:   t.rear.wheel_width_scale    = 1.0f; break;
    case RowId::FrontBrakeDisc:   t.front.brake_disc_scale    = 1.0f; break;
    case RowId::RearBrakeDisc:    t.rear.brake_disc_scale     = 1.0f; break;
    case RowId::FrontBrakeCaliper:t.front.brake_caliper_scale = 1.0f; break;
    case RowId::RearBrakeCaliper: t.rear.brake_caliper_scale  = 1.0f; break;

    case RowId::FrontTrackWidth:  t.front.track_width_m       = 0.0f; break;
    case RowId::RearTrackWidth:   t.rear.track_width_m        = 0.0f; break;
    case RowId::FrontHubOffset:   t.front.hub_offset_m        = 0.0f; break;
    case RowId::RearHubOffset:    t.rear.hub_offset_m         = 0.0f; break;
    case RowId::FrontCamber:      t.front.camber_deg          = 0.0f; break;
    case RowId::RearCamber:       t.rear.camber_deg           = 0.0f; break;
    case RowId::MaxSteeringAngle: t.steering_lock_delta_deg   = 0.0f; break;

    default: return;
    }

    engine_.set_tuning(t, true);
    engine_.show_toast("Reset parameter to stock", 1.4);
}

void UiMenu::on_key(uint32_t vk_code, int32_t down, uint32_t modifiers) {
    bool is_down   = (down != 0);
    bool is_repeat = (modifiers & VISE_KEY_MOD_REPEAT) != 0;
    bool shift     = (modifiers & VISE_KEY_MOD_SHIFT) != 0;
    bool ctrl      = (modifiers & VISE_KEY_MOD_CTRL) != 0;

    std::lock_guard<std::mutex> lk(mtx_);
    mod_shift_ = shift;
    mod_ctrl_  = ctrl;

    // Live hotkey rebinding capture mode
    if (open_ && capturing_hotkey_) {
        if (!is_down || is_repeat || is_modifier_vk(vk_code)) {
            return;
        }
        capturing_hotkey_ = false;
        uint8_t mod_mask = vise_mods_to_mask(modifiers);
        if (vk_code == VK_ESCAPE && mod_mask == MOD_NONE) {
            engine_.show_toast("Hotkey capture cancelled", 1.8);
            return;
        }
        engine_.set_menu_key({ vk_code, mod_mask });
        return;
    }

    // Esc cancels controller bind capture from keyboard
    if (open_ && capturing_pad_) {
        if (is_down && !is_repeat && vk_code == VK_ESCAPE) {
            capturing_pad_     = false;
            pad_capture_armed_ = false;
            pad_capture_peak_  = 0;
            engine_.show_toast("Controller bind capture cancelled", 1.8);
        }
        return;
    }

    if (matches_hotkey(engine_.menu_key(), vk_code, modifiers)) {
        if (is_down && !is_repeat) {
            if (!open_ && engine_.is_other_vise_menu_open()) {
                return;
            }
            open_ = !open_;
            capturing_hotkey_ = false;
            capturing_pad_    = false;
            open_atomic_.store(open_, std::memory_order_relaxed);
            engine_.set_menu_open_hint(open_);
            held_left_ = held_right_ = held_up_ = held_down_ = false;
        }
        return;
    }

    if (!open_) {
        held_left_ = held_right_ = held_up_ = held_down_ = false;
        return;
    }

    if (vk_code == VK_LEFT || vk_code == VK_NUMPAD4) {
        held_left_ = is_down;
        if (is_down && !is_repeat) {
            repeat_delay_ = 0.28;
            repeat_timer_ = 0.0;
            handle_action_adjust(-1, shift, ctrl);
        }
    } else if (vk_code == VK_RIGHT || vk_code == VK_NUMPAD6) {
        held_right_ = is_down;
        if (is_down && !is_repeat) {
            repeat_delay_ = 0.28;
            repeat_timer_ = 0.0;
            handle_action_adjust(+1, shift, ctrl);
        }
    } else if (vk_code == VK_UP || vk_code == VK_NUMPAD8) {
        held_up_ = is_down;
        if (is_down && !is_repeat) {
            repeat_delay_ = 0.28;
            repeat_timer_ = 0.0;
            handle_action_up();
        }
    } else if (vk_code == VK_DOWN || vk_code == VK_NUMPAD2) {
        held_down_ = is_down;
        if (is_down && !is_repeat) {
            repeat_delay_ = 0.28;
            repeat_timer_ = 0.0;
            handle_action_down();
        }
    } else if (is_down && !is_repeat) {
        if (vk_code == VK_RETURN || vk_code == VK_NUMPAD5 || vk_code == VK_SPACE) {
            handle_action_accept();
        } else if (vk_code == VK_BACK || vk_code == VK_ESCAPE || vk_code == VK_NUMPAD0) {
            handle_action_back();
        } else if (vk_code == 'Q' || (vk_code == VK_TAB && shift)) {
            handle_tab_delta(-1);
        } else if (vk_code == 'E' || (vk_code == VK_TAB && !shift)) {
            handle_tab_delta(+1);
        } else if (vk_code == 'R') {
            handle_action_reset_item();
        } else if (vk_code == 'F') {
            handle_toggle_ui_mode();
        }
    }
}

void UiMenu::pad_thread_main() {
    // Unified 4-layer gamepad polling (XInput + SDL3 + Direct Sony DualSense/DS4 HID + GameInput IAT/larp_hal)
    // strictly on this background worker thread so device discovery can never stall GTA VI's script thread.
    pad_input::PadPoller poller(engine_.target_image_base());
    poller.init();

    for (;;) {
        const auto res = poller.poll();
        pad_atomic_state_.store(res.pack(), std::memory_order_relaxed);

        // Poll at ~60 Hz while menu is open, ~33 Hz while closed (wakes immediately on shutdown)
        auto sleep_ms = open_atomic_.load(std::memory_order_relaxed) ? 16 : 30;
        std::unique_lock<std::mutex> lk(pad_stop_mtx_);
        if (pad_cv_.wait_for(lk, std::chrono::milliseconds(sleep_ms), [this] { return pad_stop_; })) {
            break;
        }
    }

    poller.shutdown();
}

void UiMenu::process_gamepad_state(double dt_seconds, uint64_t packed) {
    bool any_pad = (packed & (1ull << 34)) != 0;
    if (!any_pad) {
        prev_pad_btns_ = 0;
        prev_nav_dirs_ = 0;
        return;
    }

    uint16_t cur      = static_cast<uint16_t>(packed & 0xFFFFu) & 0xF3FFu;
    uint16_t stick_d  = static_cast<uint16_t>((packed >> 16) & 0xFFFFu);
    bool     fine     = (packed & (1ull << 32)) != 0;
    bool     coarse   = (packed & (1ull << 33)) != 0;

    uint16_t prev     = prev_pad_btns_;
    uint16_t edge     = static_cast<uint16_t>(cur & ~prev);
    uint16_t released = static_cast<uint16_t>(prev & ~cur);
    prev_pad_btns_ = cur;

    // Live controller bind capture mode (waits for clean release first, then commits peak button/combo on release!)
    if (open_ && capturing_pad_) {
        if (!pad_capture_armed_) {
            if (cur == 0) {
                pad_capture_armed_ = true;
            }
            return;
        }
        if (cur != 0) {
            pad_capture_peak_ |= cur;
        }
        if (pad_capture_peak_ != 0 && released != 0) {
            uint16_t bound = pad_capture_peak_;
            capturing_pad_     = false;
            pad_capture_armed_ = false;
            pad_capture_peak_  = 0;
            prev_nav_dirs_ = static_cast<uint16_t>((cur | stick_d) & (kPadUp | kPadDown | kPadLeft | kPadRight));
            engine_.set_pad_menu_bind(PadBinding{ bound });
        }
        return;
    }

    // Customizable controller open/close bind (supports single button OR multi-button combo, or Disabled = 0)
    uint16_t bind_mask = engine_.pad_menu_bind_mask();
    if (bind_mask != 0 && ((cur & bind_mask) == bind_mask) && ((edge & bind_mask) != 0)) {
        if (!open_ && engine_.is_other_vise_menu_open()) {
            return;
        }
        open_ = !open_;
        capturing_hotkey_ = false;
        capturing_pad_    = false;
        open_atomic_.store(open_, std::memory_order_relaxed);
        engine_.set_menu_open_hint(open_);
        prev_nav_dirs_ = static_cast<uint16_t>((cur | stick_d) & (kPadUp | kPadDown | kPadLeft | kPadRight));
        pad_repeat_t_ = 0.0;
        wake_overlay();
        return;
    }
    if (!open_) {
        prev_nav_dirs_ = 0;
        return;
    }

    // Merge D-Pad + Left Stick for navigation while open
    uint16_t nav_dirs = static_cast<uint16_t>((cur | stick_d) & (kPadUp | kPadDown | kPadLeft | kPadRight));
    uint16_t nav_edge = static_cast<uint16_t>(nav_dirs & ~prev_nav_dirs_);
    prev_nav_dirs_ = nav_dirs;

    if (edge & kPadB) {
        handle_action_back();
        wake_overlay();
        return;
    }
    if (capturing_hotkey_) return;
    bool did_action = false;
    if (edge & kPadLB)        { handle_tab_delta(-1); did_action = true; }
    if (edge & kPadRB)        { handle_tab_delta(+1); did_action = true; }
    if (nav_edge & kPadUp)    { handle_action_up(); pad_repeat_t_ = -0.25; did_action = true; }
    if (nav_edge & kPadDown)  { handle_action_down(); pad_repeat_t_ = -0.25; did_action = true; }
    if (nav_edge & kPadLeft)  { handle_action_adjust(-1, fine, coarse); pad_repeat_t_ = -0.25; did_action = true; }
    if (nav_edge & kPadRight) { handle_action_adjust(+1, fine, coarse); pad_repeat_t_ = -0.25; did_action = true; }
    if (edge & kPadA)         { handle_action_accept(); did_action = true; }
    if (edge & kPadX)         { handle_action_reset_item(); did_action = true; }
    if (edge & kPadY)         { handle_toggle_ui_mode(); did_action = true; }

    if (nav_dirs != 0) {
        pad_repeat_t_ += dt_seconds;
        if (pad_repeat_t_ >= 0.055) {
            pad_repeat_t_ = 0.0;
            if (nav_dirs & kPadLeft)  { handle_action_adjust(-1, fine, coarse); did_action = true; }
            if (nav_dirs & kPadRight) { handle_action_adjust(+1, fine, coarse); did_action = true; }
            if (nav_dirs & kPadUp)    { handle_action_up(); did_action = true; }
            if (nav_dirs & kPadDown)  { handle_action_down(); did_action = true; }
        }
    } else {
        pad_repeat_t_ = 0.0;
    }
    if (did_action) wake_overlay();
}

void UiMenu::tick_input(double dt_seconds) {
    // Strictly lock-free read of latest gamepad state from background thread (zero OS/HID/SDL calls!)
    uint64_t packed = pad_atomic_state_.load(std::memory_order_relaxed);
    bool is_open_now = open_atomic_.load(std::memory_order_relaxed);

    // Fast path when closed and none of the configured controller bind buttons are held
    uint16_t bind_mask = engine_.pad_menu_bind_mask();
    bool pad_hit_bind = ((packed & (1ull << 34)) != 0) && (bind_mask != 0) &&
                        ((static_cast<uint16_t>(packed & 0xFFFFu) & bind_mask) != 0);
    if (is_open_now || pad_hit_bind || prev_pad_btns_ != 0) {
        std::lock_guard<std::mutex> lk(mtx_);
        process_gamepad_state(dt_seconds, packed);
        is_open_now = open_;

        if (open_ && (held_left_ || held_right_ || held_up_ || held_down_)) {
            if (repeat_delay_ > 0.0) {
                repeat_delay_ -= dt_seconds;
            } else {
                repeat_timer_ += dt_seconds;
                if (repeat_timer_ >= 0.045) {
                    repeat_timer_ = 0.0;
                    if (held_left_)  handle_action_adjust(-1, mod_shift_, mod_ctrl_);
                    if (held_right_) handle_action_adjust(+1, mod_shift_, mod_ctrl_);
                    if (held_up_)    handle_action_up();
                    if (held_down_)  handle_action_down();
                }
            }
        }
    }

    // Lock game controls while open, with a short 180ms post-close grace period so
    // releasing Esc / Backspace / B doesn't leak into GTA VI's pause or camera button.
    bool want_lock = false;
    if (engine_.lock_controls()) {
        if (is_open_now) {
            lock_release_cooldown_s_ = 0.18;
            want_lock = true;
        } else if (lock_release_cooldown_s_ > 0.0) {
            lock_release_cooldown_s_ -= dt_seconds;
            if (lock_release_cooldown_s_ < 0.0) lock_release_cooldown_s_ = 0.0;
            want_lock = (lock_release_cooldown_s_ > 0.0);
        }
    } else {
        lock_release_cooldown_s_ = 0.0;
        want_lock = false;
    }
    engine_.set_game_controls_locked(want_lock);
}

void UiMenu::render(const vise_draw_api_v1* d) {
    if (!d || !d->draw_rect) return;

    if (!open_atomic_.load(std::memory_order_relaxed) && !engine_.has_active_toast()) {
        return;
    }

    bool    is_open_local      = false;
    Tab     tab_local          = Tab::Suspension;
    int     basic_tab_local    = 0;
    int     basic_preset_local = 0;
    uint8_t sub_local          = 0;
    int     sel_local          = 0;
    bool    cap_hk_local       = false;
    bool    cap_pad_local      = false;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        is_open_local      = open_;
        tab_local          = tab_;
        basic_tab_local    = basic_tab_;
        basic_preset_local = basic_preset_;
        sub_local          = static_cast<uint8_t>(submenu_);
        sel_local          = selected_row_;
        cap_hk_local       = capturing_hotkey_;
        cap_pad_local      = capturing_pad_;
    }

    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    const AccentRgb& ac = accent_info(snap.accent_color);
    const float vw = d->viewport_width  > 100.0f ? d->viewport_width  : 1920.0f;
    const float vh = d->viewport_height > 100.0f ? d->viewport_height : 1080.0f;
    const float sc = clampf(vh / 1080.0f, 0.85f, 1.85f);

    // Unified Carbon Black Theme (mild transparency smoked glass + pure white text + changeable accent)
    constexpr float kCarbR = 0.038f, kCarbG = 0.041f, kCarbB = 0.050f;
    constexpr float kHeadR = 0.055f, kHeadG = 0.059f, kHeadB = 0.070f;
    constexpr float kDeepR = 0.026f, kDeepG = 0.029f, kDeepB = 0.036f;

    // Toast notification banner (compact)
    if (snap.toast_timer_s > 0.0 && snap.toast_text[0] != '\0') {
        float alpha = clampf(static_cast<float>(snap.toast_timer_s * 2.0), 0.0f, 1.0f);
        float tw = 400.0f * sc;
        float th = 31.0f * sc;
        float tx = (vw - tw) * 0.5f;
        float ty = 22.0f * sc;
        d->draw_rect(d->ctx, tx, ty, tw, th, kCarbR, kCarbG, kCarbB, 0.86f * alpha, 6.0f * sc);
        d->draw_rect(d->ctx, tx, ty, 3.0f * sc, th, ac.r, ac.g, ac.b, 0.96f * alpha, 1.5f * sc);
        if (d->draw_rect_outline) {
            d->draw_rect_outline(d->ctx, tx, ty, tw, th, 1.0f, 1.0f, 1.0f, 0.12f * alpha, 6.0f * sc, 1.0f * sc);
        }
        char toast_buf[192];
        std::snprintf(toast_buf, sizeof(toast_buf), "VIStancer  |  %s", snap.toast_text);
        draw_txt(d, tx + 14.0f * sc, ty + 7.5f * sc, toast_buf, 12.2f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, alpha);
    }

    if (!is_open_local) return;

    // Sleek Compact Carbon Black Panel (460px wide, dockable Top-Left or Top-Right)
    const float panel_w = 460.0f * sc;
    const float panel_x = snap.menu_pos_right ? (vw - panel_w - 28.0f * sc) : (28.0f * sc);
    const float panel_y = 42.0f * sc;
    const float hdr_h   = 58.0f * sc;
    const float tab_h   = 30.0f * sc;
    const float row_h   = 31.0f * sc;
    const float sec_h   = 21.0f * sc;
    const float ftr_h   = 48.0f * sc;
    const int   max_vis = 12;

    const bool adv_local = snap.advanced_mode;
    const bool is_live_info = (adv_local && tab_local == Tab::LiveInfo);
    const bool has_crumb = (!is_live_info && sub_local != 0);
    const float crumb_h  = has_crumb ? (24.0f * sc) : 0.0f;

    RowList rows;
    if (!is_live_info) {
        build_current_rows(adv_local, static_cast<int>(tab_local), basic_tab_local, sub_local,
            snap, basic_preset_local, cap_hk_local, cap_pad_local, rows);
    }
    int total_rows = rows.size();

    // Clamp display selection to an interactive row if needed
    if (!is_live_info && total_rows > 0) {
        if (sel_local < 0 || sel_local >= total_rows || rows[sel_local].kind == RowDef::Kind::Header) {
            sel_local = first_interactive_row(rows);
        }
    }

    int scroll = 0;
    int vis_rows = std::min(total_rows, max_vis);
    if (total_rows > max_vis) {
        scroll = std::max(0, std::min(sel_local - max_vis / 2, total_rows - max_vis));
    }

    float body_h = 0.0f;
    if (is_live_info) {
        int wc = std::max(4, std::min(snap.wheel_count, 8));
        body_h = (36.0f + wc * 39.0f + 68.0f) * sc;
    } else {
        float acc_h = 0.0f;
        for (int vi = 0; vi < vis_rows; ++vi) {
            int idx = scroll + vi;
            if (idx >= total_rows) break;
            acc_h += (rows[idx].kind == RowDef::Kind::Header) ? sec_h : row_h;
        }
        body_h = acc_h + 14.0f * sc;
    }
    const float panel_h = hdr_h + tab_h + crumb_h + body_h + ftr_h;

    // Main panel body (Carbon Black @ 85% mild transparency)
    d->draw_rect(d->ctx, panel_x, panel_y, panel_w, panel_h, kCarbR, kCarbG, kCarbB, 0.85f, 8.0f * sc);
    if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, panel_x, panel_y, panel_w, panel_h, 1.0f, 1.0f, 1.0f, 0.12f, 8.0f * sc, 1.0f * sc);
    }

    // Header (Smoked Carbon + sleek 2.5px accent top bar)
    d->draw_rect(d->ctx, panel_x, panel_y, panel_w, hdr_h, kHeadR, kHeadG, kHeadB, 0.89f, 0.0f);
    d->draw_rect(d->ctx, panel_x, panel_y, panel_w, 2.5f * sc, ac.r, ac.g, ac.b, 0.96f, 0.0f);
    d->draw_rect(d->ctx, panel_x, panel_y + hdr_h - 1.0f * sc, panel_w, 1.0f * sc, 1.0f, 1.0f, 1.0f, 0.09f, 0.0f);

    draw_txt(d, panel_x + 14.0f * sc, panel_y + 10.0f * sc, "VISTANCER", 17.5f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.98f);
    float vpx = panel_x + 124.0f * sc;
    float vpy = panel_y + 12.0f * sc;
    d->draw_rect(d->ctx, vpx, vpy, 36.0f * sc, 17.0f * sc, ac.r, ac.g, ac.b, 0.20f, 4.0f * sc);
    if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, vpx, vpy, 36.0f * sc, 17.0f * sc, ac.r, ac.g, ac.b, 0.60f, 4.0f * sc, 1.0f * sc);
    }
    draw_txt(d, vpx + 18.0f * sc, vpy + 1.5f * sc, "v1.5", 10.2f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.96f, VISE_TEXT_ALIGN_CENTER);

    float mpx = vpx + 42.0f * sc;
    float mpw = adv_local ? 66.0f * sc : 46.0f * sc;
    d->draw_rect(d->ctx, mpx, vpy, mpw, 17.0f * sc, 1.0f, 1.0f, 1.0f, 0.07f, 4.0f * sc);
    if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, mpx, vpy, mpw, 17.0f * sc, ac.r, ac.g, ac.b, 0.45f, 4.0f * sc, 1.0f * sc);
    }
    draw_txt(d, mpx + mpw * 0.5f, vpy + 1.5f * sc, adv_local ? "ADVANCED" : "BASIC", 9.6f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, ac.r, ac.g, ac.b, 0.96f, VISE_TEXT_ALIGN_CENTER);
    draw_txt(d, mpx + mpw + 8.0f * sc, panel_y + 13.5f * sc, "by Bepsi", 11.0f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.78f, 0.82f, 0.88f, 0.92f);

    char badge[128];
    if (!snap.bridge_ready) {
        std::snprintf(badge, sizeof(badge), "OFFLINE");
    } else if (snap.in_vehicle) {
        if (snap.plate[0] != '\0') {
            std::snprintf(badge, sizeof(badge), "PLATE %s%s  |  %dW (%dF/%dR)",
                snap.plate, snap.has_car_preset ? " [SAVED]" : "",
                snap.wheel_count, snap.front_count, snap.rear_count);
        } else {
            std::snprintf(badge, sizeof(badge), "0x%08X  |  %dW (%dF/%dR)",
                snap.model_hash, snap.wheel_count, snap.front_count, snap.rear_count);
        }
    } else {
        std::snprintf(badge, sizeof(badge), "ON FOOT (ENTER A VEHICLE)");
    }
    draw_txt(d, panel_x + 14.0f * sc, panel_y + 36.0f * sc, badge, 11.2f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.82f, 0.86f, 0.92f, 0.94f);

    float spw = 86.0f * sc;
    float sph = 20.0f * sc;
    float spx = panel_x + panel_w - spw - 14.0f * sc;
    float spy = panel_y + 12.0f * sc;
    d->draw_rect(d->ctx, spx, spy, spw, sph, 1.0f, 1.0f, 1.0f, 0.06f, 5.0f * sc);
    if (d->draw_rect_outline) {
        d->draw_rect_outline(d->ctx, spx, spy, spw, sph, ac.r, ac.g, ac.b, 0.50f, 5.0f * sc, 1.0f * sc);
    }
    draw_txt(d, spx + spw * 0.5f, spy + 3.0f * sc,
        snap.controls_locked ? "CTRL LOCKED" : "VISE 1.0.2.1",
        10.2f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.95f, VISE_TEXT_ALIGN_CENTER);

    // Tab bar (2 clean tabs in Basic Mode, 6 full tabs in Advanced Mode)
    const float tab_y = panel_y + hdr_h;
    d->draw_rect(d->ctx, panel_x, tab_y, panel_w, tab_h, kDeepR, kDeepG, kDeepB, 0.88f, 0.0f);
    if (adv_local) {
        static const char* kTabNames[6] = { "SUSP", "WHEELS", "STANCE", "PRESETS", "INFO", "SETTINGS" };
        const float single_tw = panel_w / 6.0f;
        for (int i = 0; i < 6; ++i) {
            bool active = (i == static_cast<int>(tab_local));
            float tx = panel_x + i * single_tw;
            if (active) {
                d->draw_rect(d->ctx, tx + 2.0f * sc, tab_y + 2.5f * sc, single_tw - 4.0f * sc, tab_h - 5.0f * sc, ac.r, ac.g, ac.b, 0.14f, 4.0f * sc);
                d->draw_rect(d->ctx, tx + 7.0f * sc, tab_y + tab_h - 2.0f * sc, single_tw - 14.0f * sc, 2.0f * sc, ac.r, ac.g, ac.b, 0.98f, 1.0f * sc);
            }
            draw_txt(d, tx + single_tw * 0.5f, tab_y + 7.5f * sc, kTabNames[i], 10.4f * sc,
                active ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                1.0f, 1.0f, 1.0f, active ? 0.98f : 0.62f, VISE_TEXT_ALIGN_CENTER);
        }
    } else {
        static const char* kBasicTabNames[2] = { "QUICK TUNE", "SETTINGS" };
        const float single_tw = panel_w * 0.5f;
        for (int i = 0; i < 2; ++i) {
            bool active = (i == basic_tab_local);
            float tx = panel_x + i * single_tw;
            if (active) {
                d->draw_rect(d->ctx, tx + 4.0f * sc, tab_y + 2.5f * sc, single_tw - 8.0f * sc, tab_h - 5.0f * sc, ac.r, ac.g, ac.b, 0.14f, 4.0f * sc);
                d->draw_rect(d->ctx, tx + 14.0f * sc, tab_y + tab_h - 2.0f * sc, single_tw - 28.0f * sc, 2.0f * sc, ac.r, ac.g, ac.b, 0.98f, 1.0f * sc);
            }
            draw_txt(d, tx + single_tw * 0.5f, tab_y + 7.5f * sc, kBasicTabNames[i], 10.8f * sc,
                active ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                1.0f, 1.0f, 1.0f, active ? 0.98f : 0.62f, VISE_TEXT_ALIGN_CENTER);
        }
    }

    // Subcategory breadcrumb bar
    if (has_crumb) {
        const float cy = tab_y + tab_h;
        d->draw_rect(d->ctx, panel_x, cy, panel_w, crumb_h, ac.r, ac.g, ac.b, 0.08f, 0.0f);
        d->draw_rect(d->ctx, panel_x, cy, 3.0f * sc, crumb_h, ac.r, ac.g, ac.b, 0.92f, 0.0f);
        d->draw_rect(d->ctx, panel_x, cy + crumb_h - 1.0f * sc, panel_w, 1.0f * sc, 1.0f, 1.0f, 1.0f, 0.08f, 0.0f);
        char crumb_txt[96];
        std::snprintf(crumb_txt, sizeof(crumb_txt), "<  %s", submenu_breadcrumb_name(sub_local));
        draw_txt(d, panel_x + 14.0f * sc, cy + 5.0f * sc, crumb_txt, 10.6f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, ac.r, ac.g, ac.b, 0.98f);
        draw_txt(d, panel_x + panel_w - 14.0f * sc, cy + 5.5f * sc, "Back / B: Return", 9.8f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.72f, 0.76f, 0.84f, 0.88f, VISE_TEXT_ALIGN_RIGHT);
    }

    const float body_y = tab_y + tab_h + crumb_h + 7.0f * sc;

    if (is_live_info) {
        char status_line[160];
        if (snap.has_steer_lock) {
            std::snprintf(status_line, sizeof(status_line), "Steer Lock: %.1f deg (Stock %.1f)  |  %s",
                snap.live_steer_deg, snap.stock_steer_deg, snap.status_message);
        } else {
            std::snprintf(status_line, sizeof(status_line), "Status: %s", snap.status_message);
        }
        draw_txt(d, panel_x + 14.0f * sc, body_y, status_line, 11.2f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, ac.r, ac.g, ac.b, 0.96f);
        float wy = body_y + 24.0f * sc;
        if (!snap.in_vehicle || snap.live_wheel_count <= 0) {
            draw_txt(d, panel_x + 14.0f * sc, body_y + 26.0f * sc, "Enter any vehicle to inspect live wheel & suspension telemetry.", 11.4f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.84f, 0.88f, 0.94f, 0.94f);
        } else {
            int lim = std::min(snap.live_wheel_count, 8);
            for (int i = 0; i < lim; ++i) {
                const auto& w = snap.live_wheels[i];
                const char* pos_tag = (!w.is_rear && !w.is_right) ? "FL" :
                                      (!w.is_rear &&  w.is_right) ? "FR" :
                                      ( w.is_rear && !w.is_right) ? "RL" : "RR";
                d->draw_rect(d->ctx, panel_x + 12.0f * sc, wy, panel_w - 24.0f * sc, 34.0f * sc, 1.0f, 1.0f, 1.0f, 0.04f, 5.0f * sc);
                char line1[128];
                std::snprintf(line1, sizeof(line1), "W%d [%s]  Rad:%.3f  Rim:%.3f  W:%.3f  Cmb:%+.1f",
                    w.index, pos_tag, w.tyre_radius, w.rim_radius, w.vis_width, w.camber_rad * kRadToDeg);
                draw_txt(d, panel_x + 20.0f * sc, wy + 4.0f * sc, line1, 11.0f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.96f);

                char line2[128];
                std::snprintf(line2, sizeof(line2), "H:%+.3f  Air:%+.3f  Trk:%+.3f  Comp:%.2f  Dmp:%.2fx",
                    w.susp_height, w.hydraulic_raise, w.track_offset, w.live_compression, w.damping_scale);
                draw_txt(d, panel_x + 20.0f * sc, wy + 18.0f * sc, line2, 10.2f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.78f, 0.82f, 0.88f, 0.92f);

                float bx = panel_x + panel_w - 76.0f * sc;
                float by = wy + 13.0f * sc;
                float bw = 54.0f * sc;
                float bh = 6.0f * sc;
                d->draw_rect(d->ctx, bx, by, bw, bh, 1.0f, 1.0f, 1.0f, 0.12f, 3.0f * sc);
                float comp_norm = clampf(w.live_compression, 0.0f, 1.0f);
                if (comp_norm > 0.01f) {
                    d->draw_rect(d->ctx, bx, by, bw * comp_norm, bh, ac.r, ac.g, ac.b, 0.94f, 3.0f * sc);
                }
                wy += 39.0f * sc;
            }
        }

        const float cred_y = panel_y + panel_h - ftr_h - 62.0f * sc;
        d->draw_rect(d->ctx, panel_x + 12.0f * sc, cred_y, panel_w - 24.0f * sc, 54.0f * sc, 1.0f, 1.0f, 1.0f, 0.04f, 5.0f * sc);
        d->draw_rect(d->ctx, panel_x + 12.0f * sc, cred_y, 3.0f * sc, 54.0f * sc, ac.r, ac.g, ac.b, 0.96f, 1.5f * sc);
        draw_txt(d, panel_x + 24.0f * sc, cred_y + 6.0f * sc, "VIStancer v1.5.0  -  Created by Bepsi", 11.6f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.98f);
        draw_txt(d, panel_x + 24.0f * sc, cred_y + 22.5f * sc, "Disclaimer: Independent GTA VI mod by Bepsi (Frame-Gen Safe).", 10.3f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.78f, 0.82f, 0.88f, 0.92f);
        draw_txt(d, panel_x + 24.0f * sc, cred_y + 36.5f * sc, "Not affiliated with or endorsed by the original VStancer team.", 10.1f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.78f, 0.82f, 0.88f, 0.92f);
    } else {
        const char* active_desc = "";
        float ry = body_y;
        float rx = panel_x + 10.0f * sc;
        float rw = panel_w - 20.0f * sc;
        int   alt_idx = 0;

        for (int vi = 0; vi < vis_rows; ++vi) {
            int idx = scroll + vi;
            if (idx >= total_rows) break;
            const RowDef& r = rows[idx];

            if (r.kind == RowDef::Kind::Header) {
                draw_txt(d, rx + 10.0f * sc, ry + 4.5f * sc, r.label,
                    9.8f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, ac.r, ac.g, ac.b, 0.90f);
                d->draw_rect(d->ctx, rx + 10.0f * sc, ry + sec_h - 2.5f * sc, rw - 20.0f * sc, 1.0f * sc, 1.0f, 1.0f, 1.0f, 0.08f, 0.0f);
                ry += sec_h;
                alt_idx = 0;
                continue;
            }

            bool selected = (idx == sel_local);
            if (selected) active_desc = r.desc;

            if (selected) {
                d->draw_rect(d->ctx, rx, ry, rw, row_h - 3.0f * sc, ac.r, ac.g, ac.b, 0.15f, 5.0f * sc);
                d->draw_rect(d->ctx, rx, ry + 3.0f * sc, 3.0f * sc, row_h - 9.0f * sc, ac.r, ac.g, ac.b, 0.98f, 1.5f * sc);
            } else if ((alt_idx % 2) == 1) {
                d->draw_rect(d->ctx, rx, ry, rw, row_h - 3.0f * sc, 1.0f, 1.0f, 1.0f, 0.028f, 4.0f * sc);
            }
            ++alt_idx;

            draw_txt(d, rx + 12.0f * sc, ry + 6.5f * sc, r.label,
                selected ? 12.6f * sc : 12.2f * sc,
                selected ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                1.0f, 1.0f, 1.0f, selected ? 0.99f : 0.88f);

            if (r.kind == RowDef::Kind::Submenu) {
                draw_txt(d, rx + rw - 10.0f * sc, ry + 7.0f * sc, r.val_text, 11.4f * sc,
                    selected ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                    selected ? ac.r : 0.82f, selected ? ac.g : 0.86f, selected ? ac.b : 0.92f,
                    selected ? 0.98f : 0.78f, VISE_TEXT_ALIGN_RIGHT);
            } else if (r.kind == RowDef::Kind::Slider) {
                float bar_w = 100.0f * sc;
                float bar_h = 4.5f * sc;
                float bar_x = rx + rw - bar_w - 110.0f * sc;
                float bar_y = ry + (row_h - 3.0f * sc - bar_h) * 0.5f;
                d->draw_rect(d->ctx, bar_x, bar_y, bar_w, bar_h, 1.0f, 1.0f, 1.0f, 0.14f, 2.5f * sc);

                float norm = (r.hi > r.lo) ? clampf((r.val - r.lo) / (r.hi - r.lo), 0.0f, 1.0f) : 0.0f;
                float def_norm = (r.hi > r.lo) ? clampf((r.def_val - r.lo) / (r.hi - r.lo), 0.0f, 1.0f) : 0.0f;
                float fill_x0 = bar_x + std::min(norm, def_norm) * bar_w;
                float fill_x1 = bar_x + std::max(norm, def_norm) * bar_w;
                if (fill_x1 - fill_x0 > 1.0f) {
                    d->draw_rect(d->ctx, fill_x0, bar_y, fill_x1 - fill_x0, bar_h, ac.r, ac.g, ac.b, selected ? 0.96f : 0.74f, 2.5f * sc);
                }
                float kx = bar_x + norm * bar_w - 2.5f * sc;
                d->draw_rect(d->ctx, kx, bar_y - 2.5f * sc, 5.0f * sc, bar_h + 5.0f * sc, 1.0f, 1.0f, 1.0f, 0.98f, 2.0f * sc);

                draw_txt(d, rx + rw - 10.0f * sc, ry + 7.0f * sc, r.val_text, 11.6f * sc,
                    selected ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                    1.0f, 1.0f, 1.0f, selected ? 0.98f : 0.82f, VISE_TEXT_ALIGN_RIGHT);
            } else if (r.kind == RowDef::Kind::Toggle) {
                float pill_w = 46.0f * sc;
                float pill_h = 18.0f * sc;
                float px = rx + rw - pill_w - 10.0f * sc;
                float py = ry + (row_h - 3.0f * sc - pill_h) * 0.5f;
                if (r.toggle_val) {
                    d->draw_rect(d->ctx, px, py, pill_w, pill_h, ac.r, ac.g, ac.b, 0.86f, 9.0f * sc);
                    bool light_accent = (ac.r * 0.3f + ac.g * 0.6f + ac.b * 0.1f) > 0.82f;
                    draw_txt(d, px + pill_w * 0.5f, py + 2.5f * sc, "ON", 10.5f * sc, VISE_TEXT_WEIGHT_SEMIBOLD,
                        light_accent ? 0.08f : 1.0f, light_accent ? 0.09f : 1.0f, light_accent ? 0.12f : 1.0f, 1.0f,
                        VISE_TEXT_ALIGN_CENTER);
                } else {
                    d->draw_rect(d->ctx, px, py, pill_w, pill_h, 1.0f, 1.0f, 1.0f, 0.10f, 9.0f * sc);
                    draw_txt(d, px + pill_w * 0.5f, py + 2.5f * sc, "OFF", 10.5f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.80f, 0.84f, 0.90f, 0.90f, VISE_TEXT_ALIGN_CENTER);
                }
            } else if (r.kind == RowDef::Kind::Hotkey) {
                float bw = 128.0f * sc;
                float bh = 20.0f * sc;
                float bx = rx + rw - bw - 10.0f * sc;
                float by = ry + (row_h - 3.0f * sc - bh) * 0.5f;
                d->draw_rect(d->ctx, bx, by, bw, bh, ac.r, ac.g, ac.b, r.capturing ? 0.32f : 0.12f, 5.0f * sc);
                if (d->draw_rect_outline) {
                    d->draw_rect_outline(d->ctx, bx, by, bw, bh, ac.r, ac.g, ac.b, r.capturing ? 0.96f : 0.42f, 5.0f * sc, 1.0f * sc);
                }
                draw_txt(d, bx + bw * 0.5f, by + 3.0f * sc, r.val_text, 10.8f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.98f, VISE_TEXT_ALIGN_CENTER);
            } else if (r.kind == RowDef::Kind::Cycle) {
                if (r.id == RowId::AccentColor) {
                    float sw = 11.0f * sc;
                    d->draw_rect(d->ctx, rx + rw - 142.0f * sc, ry + 9.0f * sc, sw, sw, ac.r, ac.g, ac.b, 0.98f, 3.0f * sc);
                }
                draw_txt(d, rx + rw - 10.0f * sc, ry + 7.0f * sc, r.val_text, 11.8f * sc,
                    selected ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                    selected ? ac.r : 1.0f, selected ? ac.g : 1.0f, selected ? ac.b : 1.0f, 0.96f, VISE_TEXT_ALIGN_RIGHT);
            } else {
                draw_txt(d, rx + rw - 10.0f * sc, ry + 7.0f * sc, r.val_text, 11.4f * sc,
                    selected ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                    selected ? ac.r : 1.0f, selected ? ac.g : 1.0f, selected ? ac.b : 1.0f,
                    selected ? 0.98f : 0.66f, VISE_TEXT_ALIGN_RIGHT);
            }

            ry += row_h;
        }

        if (total_rows > max_vis) {
            float track_x = panel_x + panel_w - 6.0f * sc;
            float track_y = body_y + 2.0f * sc;
            float track_h = body_h - 16.0f * sc;
            float thumb_h = std::max(24.0f * sc, track_h * (static_cast<float>(vis_rows) / static_cast<float>(total_rows)));
            float thumb_y = track_y + (track_h - thumb_h) * (static_cast<float>(scroll) / static_cast<float>(total_rows - vis_rows));
            d->draw_rect(d->ctx, track_x, track_y, 2.5f * sc, track_h, 1.0f, 1.0f, 1.0f, 0.10f, 1.5f * sc);
            d->draw_rect(d->ctx, track_x, thumb_y, 2.5f * sc, thumb_h, ac.r, ac.g, ac.b, 0.88f, 1.5f * sc);
        }

        const float ftr_y = panel_y + panel_h - ftr_h;
        d->draw_rect(d->ctx, panel_x, ftr_y, panel_w, ftr_h, kDeepR, kDeepG, kDeepB, 0.88f, 0.0f);
        d->draw_rect(d->ctx, panel_x, ftr_y, panel_w, 1.0f * sc, 1.0f, 1.0f, 1.0f, 0.09f, 0.0f);
        const char* footer_msg = active_desc;
        if (cap_hk_local)       footer_msg = "Press ANY keyboard key or modifier combo to bind (Esc to cancel)...";
        else if (cap_pad_local) footer_msg = "Hold desired controller button or combo then release (Esc to cancel)...";
        draw_txt(d, panel_x + 14.0f * sc, ftr_y + 7.0f * sc,
            footer_msg,
            11.0f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.94f, 0.96f, 1.0f, 0.94f);
        char hint_line[160];
        if (has_crumb) {
            std::snprintf(hint_line, sizeof(hint_line),
                "Arrows Edit  |  R Reset  |  Back/B Return  |  %s Close",
                format_hotkey(snap.menu_key).c_str());
        } else {
            std::snprintf(hint_line, sizeof(hint_line),
                "Q/E Tabs  |  Enter/Right Open  |  F/Y Mode  |  %s Close",
                format_hotkey(snap.menu_key).c_str());
        }
        draw_txt(d, panel_x + 14.0f * sc, ftr_y + 26.0f * sc, hint_line, 10.2f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.70f, 0.75f, 0.82f, 0.90f);
        return;
    }

    const float ftr_y = panel_y + panel_h - ftr_h;
    d->draw_rect(d->ctx, panel_x, ftr_y, panel_w, ftr_h, kDeepR, kDeepG, kDeepB, 0.88f, 0.0f);
    d->draw_rect(d->ctx, panel_x, ftr_y, panel_w, 1.0f * sc, 1.0f, 1.0f, 1.0f, 0.09f, 0.0f);
    draw_txt(d, panel_x + 14.0f * sc, ftr_y + 7.0f * sc, "VIStancer by Bepsi  |  Real-time wheel & suspension telemetry", 11.0f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.94f, 0.96f, 1.0f, 0.94f);
    char info_hint[160];
    std::snprintf(info_hint, sizeof(info_hint),
        "Q/E Tabs  |  R Reset  |  Right Stick/Mouse Orbit  |  %s Close",
        format_hotkey(snap.menu_key).c_str());
    draw_txt(d, panel_x + 14.0f * sc, ftr_y + 26.0f * sc, info_hint, 10.2f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.70f, 0.75f, 0.82f, 0.90f);
}

} // namespace vstancer
