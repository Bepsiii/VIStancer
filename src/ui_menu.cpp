#include "ui_menu.hpp"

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

// Minimal XInput ABI (dynamically loaded so we never directly import xinput1_4.dll)
struct RawXInputGamepad {
    uint16_t wButtons;
    uint8_t  bLeftTrigger;
    uint8_t  bRightTrigger;
    int16_t  sThumbLX;
    int16_t  sThumbLY;
    int16_t  sThumbRX;
    int16_t  sThumbRY;
};
struct RawXInputState {
    uint32_t         dwPacketNumber;
    RawXInputGamepad Gamepad;
};
using FnXInputGetState = uint32_t (WINAPI*)(uint32_t dwUserIndex, RawXInputState* pState);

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

struct RowDef {
    enum class Kind { Slider, Toggle, Action, Cycle, Hotkey };
    Kind        kind;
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

static inline RowDef make_row(
    RowDef::Kind kind, const char* label, const char* desc,
    float val, float lo, float hi, float step, float def_val,
    const char* val_text, bool toggle_val, bool capturing = false)
{
    RowDef r{};
    r.kind       = kind;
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

static void build_rows(int tab_idx, const UiTelemetrySnapshot& snap, bool capturing_hk, bool capturing_pad, RowList& rows) {
    rows.clear();
    const VehicleTuning& t = snap.tuning;
    char tb[40];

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

    if (tab_idx == 0) { // SUSPENSION
        rows.push_back(make_row(RowDef::Kind::Toggle, "Sync Front & Rear Axles", "Mirror front suspension edits to rear axle", 0, 0, 1, 1, 0, t.sync_axles ? "ON" : "OFF", t.sync_axles));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Ride Height", "Spring ride height offset (- lowers, + raises)", t.front.ride_height_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.ride_height_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Ride Height", "Rear spring ride height offset (- lowers, + raises)", t.rear.ride_height_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.rear.ride_height_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Air Ride / Slam", "Hydraulic bypass offset for extreme slam or lift", t.front.air_ride_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.air_ride_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Air Ride / Slam", "Rear hydraulic bypass offset for extreme slam or lift", t.rear.air_ride_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.rear.air_ride_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Travel / Droop", "Lower travel extension (+ more droop for lift, - tighter)", t.front.travel_ext_m, -0.20f, 0.40f, 0.010f, 0.0f, fmt_m(tb, t.front.travel_ext_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Travel / Droop", "Rear lower travel extension (+ more droop, - tighter)", t.rear.travel_ext_m, -0.20f, 0.40f, 0.010f, 0.0f, fmt_m(tb, t.rear.travel_ext_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Spring Stiffness", "Per-instance spring rate offset (+ stiffer, - softer)", t.front.spring_stiff, -5.0f, 15.0f, 0.25f, 0.0f, fmt_stiff(tb, t.front.spring_stiff), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Spring Stiffness", "Rear spring rate offset (+ stiffer, - softer)", t.rear.spring_stiff, -5.0f, 15.0f, 0.25f, 0.0f, fmt_stiff(tb, t.rear.spring_stiff), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Shock Damping", "Compression & rebound damping multiplier (1.00x stock)", t.front.damping_scale, 0.10f, 4.00f, 0.05f, 1.0f, fmt_x(tb, t.front.damping_scale), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Shock Damping", "Rear compression & rebound damping multiplier", t.rear.damping_scale, 0.10f, 4.00f, 0.05f, 1.0f, fmt_x(tb, t.rear.damping_scale), false));
        rows.push_back(make_row(RowDef::Kind::Action, "Settle Vehicle On Ground", "Snap suspension cleanly onto the road surface", 0, 0, 0, 0, 0, "[ENTER]", false));
    } else if (tab_idx == 1) { // WHEELS
        rows.push_back(make_row(RowDef::Kind::Toggle, "Sync Front & Rear Axles", "Mirror front wheel dimensions to rear axle", 0, 0, 1, 1, 0, t.sync_axles ? "ON" : "OFF", t.sync_axles));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Lock Rim-to-Tyre Ratio", "Scale rim proportionally when resizing wheel", 0, 0, 1, 1, 0, snap.lock_sidewall ? "ON" : "OFF", snap.lock_sidewall));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Wheel Size", "Outer tyre + wheel radius (visual & physics collider)", t.front.wheel_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.wheel_size_scale, f_tyre_r), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Wheel Size", "Rear outer tyre + wheel radius (staggered big/little)", t.rear.wheel_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.rear.wheel_size_scale, r_tyre_r), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Rim Size", "Rim diameter / sidewall profile (higher = low-profile)", t.front.rim_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.rim_size_scale, f_rim_r), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Rim Size", "Rear rim diameter / sidewall profile", t.rear.rim_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.rear.rim_size_scale, r_rim_r), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Wheel Width", "Front tyre & rim visual + physics width", t.front.wheel_width_scale, 0.40f, 2.50f, 0.03f, 1.0f, fmt_scale_m(tb, t.front.wheel_width_scale, f_width), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Wheel Width", "Rear tyre & rim visual + physics width (fat drag slicks)", t.rear.wheel_width_scale, 0.40f, 2.50f, 0.03f, 1.0f, fmt_scale_m(tb, t.rear.wheel_width_scale, r_width), false));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Brake Customisation", "Toggle custom brake disc & caliper scaling (OFF restores stock)", 0, 0, 1, 1, 0, t.custom_brakes ? "ON" : "OFF", t.custom_brakes));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Brake Disc Size", "Independent front brake rotor diameter scale (50%-220%)", t.front.brake_disc_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_disc_scale), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Brake Disc Size", "Independent rear brake rotor diameter scale (50%-220%)", t.rear.brake_disc_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.rear.brake_disc_scale), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Brake Caliper Size", "Independent front caliper scale & radial fit (50%-220%)", t.front.brake_caliper_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_caliper_scale), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Brake Caliper Size", "Independent rear caliper scale & radial fit (50%-220%)", t.rear.brake_caliper_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.rear.brake_caliper_scale), false));
        rows.push_back(make_row(RowDef::Kind::Action, "Fix Burst Tyres & Refresh", "Repair all tyres and force visual wheel mesh sync", 0, 0, 0, 0, 0, "[ENTER]", false));
        rows.push_back(make_row(RowDef::Kind::Action, "Reset Wheel & Brake Sizes", "Restore factory tyre, rim, width, brake disc & caliper sizes", 0, 0, 0, 0, 0, "[ENTER]", false));
    } else if (tab_idx == 2) { // STANCE
        rows.push_back(make_row(RowDef::Kind::Toggle, "Sync Front & Rear Axles", "Mirror front stance values to rear axle", 0, 0, 1, 1, 0, t.sync_axles ? "ON" : "OFF", t.sync_axles));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Track Width", "Push front wheels outward (+) or tuck inward (-)", t.front.track_width_m, -0.40f, 0.40f, 0.005f, 0.0f, fmt_m(tb, t.front.track_width_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Track Width", "Push rear wheels outward (+) or tuck inward (-)", t.rear.track_width_m, -0.40f, 0.40f, 0.005f, 0.0f, fmt_m(tb, t.rear.track_width_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Hub / Spacer Offset", "Fine-tune rim/hub spacer offset relative to brakes", t.front.hub_offset_m, -0.30f, 0.30f, 0.005f, 0.0f, fmt_m(tb, t.front.hub_offset_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Hub / Spacer Offset", "Fine-tune rear rim/hub spacer offset", t.rear.hub_offset_m, -0.30f, 0.30f, 0.005f, 0.0f, fmt_m(tb, t.rear.hub_offset_m), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Front Camber Angle", "Negative tilts top inward (stance), positive tilts out", t.front.camber_deg, -45.0f, 45.0f, 0.5f, 0.0f, fmt_deg(tb, t.front.camber_deg), false));
        rows.push_back(make_row(RowDef::Kind::Slider, "Rear Camber Angle", "Rear wheel camber angle in degrees", t.rear.camber_deg, -45.0f, 45.0f, 0.5f, 0.0f, fmt_deg(tb, t.rear.camber_deg), false));
        rows.push_back(make_row(RowDef::Kind::Action, "Copy Front -> Rear Axle", "Duplicate all Front suspension, wheel & stance values", 0, 0, 0, 0, 0, "[ENTER]", false));
        rows.push_back(make_row(RowDef::Kind::Action, "Reset Full Vehicle to Stock", "Restore every suspension, wheel & stance field", 0, 0, 0, 0, 0, "[ENTER]", false));
    } else if (tab_idx == 3) { // PRESETS
        int pcount = 0;
        const NamedPreset* presets = builtin_presets(&pcount);
        for (int i = 0; i < pcount; ++i) {
            rows.push_back(make_row(RowDef::Kind::Action, presets[i].name, presets[i].desc, 0, 0, 0, 0, 0, "APPLY", false));
        }
        rows.push_back(make_row(RowDef::Kind::Action, "Save For THIS Car (Plate)", "Save stance ONLY to this specific car (model + license plate)", 0, 0, 0, 0, 0,
            snap.plate[0] == '\0' ? "NO PLATE" : (snap.has_car_preset ? "OVERWRITE" : "SAVE"), false));
        rows.push_back(make_row(RowDef::Kind::Action, "Delete THIS Car Preset", "Remove saved stance for this specific car plate", 0, 0, 0, 0, 0,
            snap.has_car_preset ? "DELETE" : "NONE", false));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Auto-Apply Saved Cars", "Auto-restore stance on saved personal/plated cars", 0, 0, 1, 1, 0, snap.auto_apply_cars ? "ON" : "OFF", snap.auto_apply_cars));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Lock Controls While Open", "Block driving, actions & pause while keeping camera orbit free", 0, 0, 1, 1, 0, snap.lock_controls ? "ON" : "OFF", snap.lock_controls));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Auto-Apply Saved Models", "Fallback: apply model preset to all cars of same model", 0, 0, 1, 1, 0, snap.auto_apply_models ? "ON" : "OFF", snap.auto_apply_models));
        rows.push_back(make_row(RowDef::Kind::Action, "Save For All Of This Model", "Persist setup for EVERY vehicle sharing this model hash", 0, 0, 0, 0, 0, snap.has_model_preset ? "OVERWRITE" : "SAVE", false));
        rows.push_back(make_row(RowDef::Kind::Action, "Delete This Model Preset", "Remove saved all-model preset for this vehicle hash", 0, 0, 0, 0, 0, snap.has_model_preset ? "DELETE" : "NONE", false));
        static const char* kSlotLabels[5] = { "Custom Slot 1", "Custom Slot 2", "Custom Slot 3", "Custom Slot 4", "Custom Slot 5" };
        for (int s = 0; s < 5; ++s) {
            rows.push_back(make_row(
                RowDef::Kind::Action,
                kSlotLabels[s],
                "ENTER to Load | RIGHT to Save current tuning into slot",
                0, 0, 0, 0, 0,
                snap.custom_slot_used[s] ? "LOAD / >SAVE" : "EMPTY / >SAVE",
                false));
        }
    } else if (tab_idx == 5) { // SETTINGS
        char mode_val[44];
        std::snprintf(mode_val, sizeof(mode_val), "< %s >", snap.advanced_mode ? "Advanced" : "Basic");
        char pos_val[44];
        std::snprintf(pos_val, sizeof(pos_val), "< %s >", snap.menu_pos_right ? "Top-Right" : "Top-Left");
        char acc_val[44];
        std::snprintf(acc_val, sizeof(acc_val), "< %s >", accent_info(snap.accent_color).name);
        std::string hk  = capturing_hk  ? "PRESS ANY KEY..."   : format_hotkey(snap.menu_key);
        std::string pb  = capturing_pad ? "PRESS PAD COMBO..." : format_pad_binding(snap.pad_menu_bind);
        rows.push_back(make_row(RowDef::Kind::Cycle,  "UI Mode", "Switch between Basic (Quick Tune) and Advanced (all per-axle tabs)", 0, 0, 1, 1, 0, mode_val, false));
        rows.push_back(make_row(RowDef::Kind::Cycle,  "Menu Position", "Dock menu on Top-Left or Top-Right corner of the screen (auto-saved)", 0, 0, 1, 1, 0, pos_val, false));
        rows.push_back(make_row(RowDef::Kind::Cycle,  "UI Accent Colour", "Left/Right or Enter to change accent colour (auto-saved)", 0, 0, 7, 1, 1, acc_val, false));
        rows.push_back(make_row(RowDef::Kind::Hotkey, "Keyboard Menu Hotkey", "Enter then press ANY key or Ctrl/Shift/Alt combo (Esc cancels)", 0, 0, 0, 0, 0, hk.c_str(), false, capturing_hk));
        rows.push_back(make_row(RowDef::Kind::Hotkey, "Controller Menu Bind", "Left/Right to cycle presets, or Enter/A to press any pad combo (Esc cancels)", 0, 0, 0, 0, 0, pb.c_str(), false, capturing_pad));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Lock Controls While Open", "Block driving, actions & pause while keeping camera orbit free", 0, 0, 1, 1, 1, snap.lock_controls ? "ON" : "OFF", snap.lock_controls));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Auto-Apply Saved Cars", "Auto-restore stance on saved personal/plated cars", 0, 0, 1, 1, 1, snap.auto_apply_cars ? "ON" : "OFF", snap.auto_apply_cars));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Auto-Apply Saved Models", "Fallback: apply model preset to all cars of same model", 0, 0, 1, 1, 1, snap.auto_apply_models ? "ON" : "OFF", snap.auto_apply_models));
        rows.push_back(make_row(RowDef::Kind::Toggle, "Lock Rim-to-Tyre Ratio", "Scale rim proportionally when resizing wheel", 0, 0, 1, 1, 1, snap.lock_sidewall ? "ON" : "OFF", snap.lock_sidewall));
        rows.push_back(make_row(RowDef::Kind::Action, "Reset Binds to Defaults", "Restore default Ctrl+[ keyboard & LB+Down controller binds", 0, 0, 0, 0, 0, "RESET", false));
    }
}

static void build_basic_rows(int basic_tab, const UiTelemetrySnapshot& snap, int preset_idx, bool capturing_hk, bool capturing_pad, RowList& rows) {
    if (basic_tab == 1) {
        build_rows(5, snap, capturing_hk, capturing_pad, rows);
        return;
    }
    rows.clear();
    const VehicleTuning& t = snap.tuning;
    char tb[40];

    float f_tyre_r = 0.35f, f_rim_r = 0.22f, f_width = 0.24f;
    for (int i = 0; i < snap.stock_wheel_count; ++i) {
        const auto& w = snap.stock_wheels[i];
        if (!w.is_rear) {
            f_tyre_r = w.tyre_radius > 0.05f ? w.tyre_radius : w.stock_tyre_radius;
            f_rim_r  = w.rim_radius  > 0.04f ? w.rim_radius  : w.stock_rim_radius;
            f_width  = w.tyre_width  > 0.05f ? w.tyre_width  : w.stock_tyre_width;
            break;
        }
    }

    int pc = 0;
    const NamedPreset* presets = builtin_presets(&pc);
    int pi = (pc > 0) ? ((preset_idx % pc + pc) % pc) : 0;
    char pr_val[44];
    std::snprintf(pr_val, sizeof(pr_val), "< %s >", (presets && pc > 0) ? presets[pi].name : "Stock");

    rows.push_back(make_row(RowDef::Kind::Cycle,  "Quick Preset", "Left/Right to pick a preset, Enter/A to apply instantly", 0, 0, static_cast<float>(std::max(1, pc - 1)), 1, 0, pr_val, false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Ride Height (All)", "Lower (-) or raise (+) all four corners together", t.front.ride_height_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.ride_height_m), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Air Ride / Slam (All)", "Hydraulic slam or monster lift across all wheels", t.front.air_ride_m, -0.35f, 0.50f, 0.005f, 0.0f, fmt_m(tb, t.front.air_ride_m), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Wheel Size (All)", "Scale outer tyre & wheel size across all wheels", t.front.wheel_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.wheel_size_scale, f_tyre_r), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Rim Size (All)", "Rim diameter / sidewall profile across all wheels", t.front.rim_size_scale, 0.45f, 2.50f, 0.02f, 1.0f, fmt_scale_m(tb, t.front.rim_size_scale, f_rim_r), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Wheel Width (All)", "Scale tyre & rim width across all wheels", t.front.wheel_width_scale, 0.40f, 2.50f, 0.03f, 1.0f, fmt_scale_m(tb, t.front.wheel_width_scale, f_width), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Track Width / Poke (All)", "Push all wheels outward (+) or tuck inward (-)", t.front.track_width_m, -0.40f, 0.40f, 0.005f, 0.0f, fmt_m(tb, t.front.track_width_m), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Camber Angle (All)", "Negative tilts tops inward (stance) on all wheels", t.front.camber_deg, -45.0f, 45.0f, 0.5f, 0.0f, fmt_deg(tb, t.front.camber_deg), false));
    rows.push_back(make_row(RowDef::Kind::Toggle, "Brake Customisation", "Toggle custom brake disc & caliper scaling (OFF restores stock)", 0, 0, 1, 1, 0, t.custom_brakes ? "ON" : "OFF", t.custom_brakes));
    rows.push_back(make_row(RowDef::Kind::Slider, "Brake Disc Size (All)", "Scale all brake discs independently (50%-220%)", t.front.brake_disc_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_disc_scale), false));
    rows.push_back(make_row(RowDef::Kind::Slider, "Brake Caliper Size (All)", "Scale all brake calipers independently (50%-220%)", t.front.brake_caliper_scale, 0.50f, 2.20f, 0.05f, 1.0f, fmt_pct(tb, t.front.brake_caliper_scale), false));
    rows.push_back(make_row(RowDef::Kind::Action, "Save For THIS Car (Plate)", "Save stance ONLY to this specific car (model + plate)", 0, 0, 0, 0, 0,
        snap.plate[0] == '\0' ? "NO PLATE" : (snap.has_car_preset ? "OVERWRITE" : "SAVE"), false));
    rows.push_back(make_row(RowDef::Kind::Action, "Settle Vehicle On Ground", "Lift & settle tyres cleanly onto the road surface", 0, 0, 0, 0, 0, "[ENTER]", false));
    rows.push_back(make_row(RowDef::Kind::Action, "Reset Full Vehicle to Stock", "Restore factory suspension, wheel size & stance", 0, 0, 0, 0, 0, "[ENTER]", false));
    rows.push_back(make_row(RowDef::Kind::Cycle,  "Switch to Advanced Mode", "Unlock all 6 tabs (independent Front/Rear, presets & live telemetry) or press F / Y", 0, 0, 1, 1, 0, "< Basic >", false));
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
    selected_row_ = 0;
    scroll_offset_ = 0;
}

void UiMenu::toggle() {
    std::lock_guard<std::mutex> lk(mtx_);
    open_ = !open_;
    capturing_hotkey_ = false;
    capturing_pad_    = false;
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

int UiMenu::current_tab_item_count() const {
    if (!engine_.advanced_mode()) {
        return (basic_tab_ == 0) ? 15 : 10;
    }
    switch (tab_) {
    case Tab::Suspension: return 12;
    case Tab::Wheels:     return 15;
    case Tab::Stance:     return 9;
    case Tab::Presets: {
        int pc = 0;
        builtin_presets(&pc);
        return pc + 7 + 5;
    }
    case Tab::LiveInfo:   return 0;
    case Tab::Settings:   return 10;
    default:              return 0;
    }
}

void UiMenu::handle_toggle_ui_mode() {
    capturing_hotkey_ = false;
    capturing_pad_    = false;
    pad_capture_armed_ = false;
    pad_capture_peak_  = 0;
    bool next_adv = !engine_.advanced_mode();
    engine_.set_advanced_mode(next_adv);
    if (next_adv) {
        tab_ = (basic_tab_ == 1) ? Tab::Settings : Tab::Suspension;
    } else {
        basic_tab_ = (tab_ == Tab::Settings) ? 1 : 0;
    }
    engine_.set_last_tabs(static_cast<int>(tab_), basic_tab_);
    selected_row_ = 0;
    scroll_offset_ = 0;
}

void UiMenu::handle_tab_delta(int delta) {
    capturing_hotkey_ = false;
    capturing_pad_    = false;
    pad_capture_armed_ = false;
    pad_capture_peak_  = 0;
    if (!engine_.advanced_mode()) {
        basic_tab_ = (basic_tab_ + delta) % 2;
        if (basic_tab_ < 0) basic_tab_ += 2;
        engine_.set_last_tabs(static_cast<int>(tab_), basic_tab_);
        selected_row_ = 0;
        scroll_offset_ = 0;
        return;
    }
    int n = static_cast<int>(Tab::Count);
    int next = (static_cast<int>(tab_) + delta) % n;
    if (next < 0) next += n;
    tab_ = static_cast<Tab>(next);
    engine_.set_last_tabs(static_cast<int>(tab_), basic_tab_);
    selected_row_ = 0;
    scroll_offset_ = 0;
}

void UiMenu::handle_action_up() {
    int count = current_tab_item_count();
    if (count <= 0) return;
    selected_row_ = (selected_row_ - 1 + count) % count;
}

void UiMenu::handle_action_down() {
    int count = current_tab_item_count();
    if (count <= 0) return;
    selected_row_ = (selected_row_ + 1) % count;
}

void UiMenu::handle_action_adjust(int dir, bool fine, bool coarse) {
    if (dir == 0) return;
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    VehicleTuning t = snap.tuning;
    float mult = fine ? 0.20f : (coarse ? 3.0f : 1.0f);

    const bool adv = snap.advanced_mode;
    const bool on_settings = adv ? (tab_ == Tab::Settings) : (basic_tab_ == 1);

    if (on_settings) {
        switch (selected_row_) {
        case 0: handle_toggle_ui_mode(); break;
        case 1: engine_.toggle_menu_pos(); break;
        case 2: engine_.cycle_accent_color(dir); break;
        case 4: engine_.cycle_pad_menu_bind(dir); break;
        case 5: engine_.set_lock_controls(!snap.lock_controls); break;
        case 6: engine_.set_auto_apply_cars(!snap.auto_apply_cars); break;
        case 7: engine_.set_auto_apply_models(!snap.auto_apply_models); break;
        case 8: engine_.set_lock_sidewall(!snap.lock_sidewall); break;
        default: break;
        }
        return;
    }

    if (!adv) { // BASIC QUICK TUNE
        int pc = 0;
        builtin_presets(&pc);
        if (selected_row_ == 0 && pc > 0) {
            basic_preset_ = (basic_preset_ + (dir > 0 ? 1 : -1) + pc) % pc;
            return;
        }
        if (selected_row_ == 8) {
            t.custom_brakes = !t.custom_brakes;
            engine_.set_tuning(t, true);
            engine_.show_toast(t.custom_brakes ? "Brake Customisation: ON" : "Brake Customisation: OFF (stock restored)", 1.8);
            return;
        }
        if (selected_row_ == 14) {
            handle_toggle_ui_mode();
            return;
        }
        RowList rows;
        build_basic_rows(0, snap, basic_preset_, capturing_hotkey_, capturing_pad_, rows);
        if (selected_row_ < 0 || selected_row_ >= rows.size()) return;
        const RowDef& r = rows[selected_row_];
        if (r.kind != RowDef::Kind::Slider) return;
        float delta = static_cast<float>(dir) * r.step * mult;
        switch (selected_row_) {
        case 1: t.front.ride_height_m = t.rear.ride_height_m = clampf(t.front.ride_height_m + delta, r.lo, r.hi); break;
        case 2: t.front.air_ride_m    = t.rear.air_ride_m    = clampf(t.front.air_ride_m    + delta, r.lo, r.hi); break;
        case 3: {
            float prev = t.front.wheel_size_scale;
            float nv   = clampf(prev + delta, r.lo, r.hi);
            t.front.wheel_size_scale = t.rear.wheel_size_scale = nv;
            if (snap.lock_sidewall && prev > 0.01f) {
                float nr = clampf(t.front.rim_size_scale * (nv / prev), 0.45f, 2.50f);
                t.front.rim_size_scale = t.rear.rim_size_scale = nr;
            }
            break;
        }
        case 4: t.front.rim_size_scale    = t.rear.rim_size_scale    = clampf(t.front.rim_size_scale    + delta, r.lo, r.hi); break;
        case 5: t.front.wheel_width_scale = t.rear.wheel_width_scale = clampf(t.front.wheel_width_scale + delta, r.lo, r.hi); break;
        case 6: t.front.track_width_m     = t.rear.track_width_m     = clampf(t.front.track_width_m     + delta, r.lo, r.hi); break;
        case 7: t.front.camber_deg        = t.rear.camber_deg        = clampf(t.front.camber_deg        + delta, r.lo, r.hi); break;
        case 9:
            if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
            t.front.brake_disc_scale = t.rear.brake_disc_scale = clampf(t.front.brake_disc_scale + delta, r.lo, r.hi);
            break;
        case 10:
            if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
            t.front.brake_caliper_scale = t.rear.brake_caliper_scale = clampf(t.front.brake_caliper_scale + delta, r.lo, r.hi);
            break;
        default: return;
        }
        engine_.set_tuning(t, true);
        return;
    }

    if (tab_ == Tab::Presets) {
        int pc = 0;
        builtin_presets(&pc);
        int row = selected_row_;
        if (row == pc + 2) {
            engine_.set_auto_apply_cars(!snap.auto_apply_cars);
            return;
        }
        if (row == pc + 3) {
            engine_.set_lock_controls(!snap.lock_controls);
            return;
        }
        if (row == pc + 4) {
            engine_.set_auto_apply_models(!snap.auto_apply_models);
            return;
        }
        int slot = row - (pc + 7);
        if (slot >= 0 && slot < 5) {
            if (dir > 0) engine_.save_custom_slot(slot);
            else         engine_.load_custom_slot(slot);
        }
        return;
    }

    RowList rows;
    build_rows(static_cast<int>(tab_), snap, capturing_hotkey_, capturing_pad_, rows);
    if (selected_row_ < 0 || selected_row_ >= rows.size()) return;
    const RowDef& r = rows[selected_row_];

    if (r.kind == RowDef::Kind::Toggle) {
        if (selected_row_ == 0) {
            t.sync_axles = !t.sync_axles;
            if (t.sync_axles) t.rear = t.front;
            engine_.set_tuning(t, true);
        } else if (tab_ == Tab::Wheels && selected_row_ == 1) {
            engine_.set_lock_sidewall(!snap.lock_sidewall);
        } else if (tab_ == Tab::Wheels && selected_row_ == 8) {
            t.custom_brakes = !t.custom_brakes;
            engine_.set_tuning(t, true);
            engine_.show_toast(t.custom_brakes ? "Brake Customisation: ON" : "Brake Customisation: OFF (stock restored)", 1.8);
        }
        return;
    }

    if (r.kind != RowDef::Kind::Slider) return;

    float delta = static_cast<float>(dir) * r.step * mult;
    auto apply_wheel_size = [&](AxleTuning& ax) {
        float prev = ax.wheel_size_scale;
        ax.wheel_size_scale = clampf(ax.wheel_size_scale + delta, r.lo, r.hi);
        if (snap.lock_sidewall && prev > 0.01f) {
            float ratio = ax.wheel_size_scale / prev;
            ax.rim_size_scale = clampf(ax.rim_size_scale * ratio, 0.45f, 2.50f);
        }
    };

    if (tab_ == Tab::Suspension) {
        switch (selected_row_) {
        case 1: t.front.ride_height_m = clampf(t.front.ride_height_m + delta, r.lo, r.hi); break;
        case 2: t.rear.ride_height_m  = clampf(t.rear.ride_height_m  + delta, r.lo, r.hi); if (t.sync_axles) t.front.ride_height_m = t.rear.ride_height_m; break;
        case 3: t.front.air_ride_m    = clampf(t.front.air_ride_m    + delta, r.lo, r.hi); break;
        case 4: t.rear.air_ride_m     = clampf(t.rear.air_ride_m     + delta, r.lo, r.hi); if (t.sync_axles) t.front.air_ride_m = t.rear.air_ride_m; break;
        case 5: t.front.travel_ext_m  = clampf(t.front.travel_ext_m  + delta, r.lo, r.hi); break;
        case 6: t.rear.travel_ext_m   = clampf(t.rear.travel_ext_m   + delta, r.lo, r.hi); if (t.sync_axles) t.front.travel_ext_m = t.rear.travel_ext_m; break;
        case 7: t.front.spring_stiff  = clampf(t.front.spring_stiff  + delta, r.lo, r.hi); break;
        case 8: t.rear.spring_stiff   = clampf(t.rear.spring_stiff   + delta, r.lo, r.hi); if (t.sync_axles) t.front.spring_stiff = t.rear.spring_stiff; break;
        case 9: t.front.damping_scale = clampf(t.front.damping_scale + delta, r.lo, r.hi); break;
        case 10: t.rear.damping_scale = clampf(t.rear.damping_scale  + delta, r.lo, r.hi); if (t.sync_axles) t.front.damping_scale = t.rear.damping_scale; break;
        default: return;
        }
    } else if (tab_ == Tab::Wheels) {
        switch (selected_row_) {
        case 2: apply_wheel_size(t.front); break;
        case 3: apply_wheel_size(t.rear); if (t.sync_axles) t.front = t.rear; break;
        case 4: t.front.rim_size_scale    = clampf(t.front.rim_size_scale    + delta, r.lo, r.hi); break;
        case 5: t.rear.rim_size_scale     = clampf(t.rear.rim_size_scale     + delta, r.lo, r.hi); if (t.sync_axles) t.front.rim_size_scale = t.rear.rim_size_scale; break;
        case 6: t.front.wheel_width_scale = clampf(t.front.wheel_width_scale + delta, r.lo, r.hi); break;
        case 7: t.rear.wheel_width_scale  = clampf(t.rear.wheel_width_scale  + delta, r.lo, r.hi); if (t.sync_axles) t.front.wheel_width_scale = t.rear.wheel_width_scale; break;
        case 9:
            if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
            t.front.brake_disc_scale = clampf(t.front.brake_disc_scale + delta, r.lo, r.hi);
            break;
        case 10:
            if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
            t.rear.brake_disc_scale = clampf(t.rear.brake_disc_scale + delta, r.lo, r.hi);
            if (t.sync_axles) t.front.brake_disc_scale = t.rear.brake_disc_scale;
            break;
        case 11:
            if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
            t.front.brake_caliper_scale = clampf(t.front.brake_caliper_scale + delta, r.lo, r.hi);
            break;
        case 12:
            if (!t.custom_brakes) { t.custom_brakes = true; engine_.show_toast("Brake Customisation: ON", 1.6); }
            t.rear.brake_caliper_scale = clampf(t.rear.brake_caliper_scale + delta, r.lo, r.hi);
            if (t.sync_axles) t.front.brake_caliper_scale = t.rear.brake_caliper_scale;
            break;
        default: return;
        }
    } else if (tab_ == Tab::Stance) {
        switch (selected_row_) {
        case 1: t.front.track_width_m = clampf(t.front.track_width_m + delta, r.lo, r.hi); break;
        case 2: t.rear.track_width_m  = clampf(t.rear.track_width_m  + delta, r.lo, r.hi); if (t.sync_axles) t.front.track_width_m = t.rear.track_width_m; break;
        case 3: t.front.hub_offset_m  = clampf(t.front.hub_offset_m  + delta, r.lo, r.hi); break;
        case 4: t.rear.hub_offset_m   = clampf(t.rear.hub_offset_m   + delta, r.lo, r.hi); if (t.sync_axles) t.front.hub_offset_m = t.rear.hub_offset_m; break;
        case 5: t.front.camber_deg    = clampf(t.front.camber_deg    + delta, r.lo, r.hi); break;
        case 6: t.rear.camber_deg     = clampf(t.rear.camber_deg     + delta, r.lo, r.hi); if (t.sync_axles) t.front.camber_deg = t.rear.camber_deg; break;
        default: return;
        }
    }

    engine_.set_tuning(t, true);
}

void UiMenu::handle_action_accept() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    VehicleTuning t = snap.tuning;

    const bool adv = snap.advanced_mode;
    const bool on_settings = adv ? (tab_ == Tab::Settings) : (basic_tab_ == 1);

    if (on_settings) {
        switch (selected_row_) {
        case 0: handle_toggle_ui_mode(); break;
        case 1: engine_.toggle_menu_pos(); break;
        case 2: engine_.cycle_accent_color(+1); break;
        case 3:
            capturing_pad_ = false;
            capturing_hotkey_ = true;
            break;
        case 4:
            capturing_hotkey_  = false;
            capturing_pad_     = true;
            pad_capture_armed_ = false;
            pad_capture_peak_  = 0;
            break;
        case 5: engine_.set_lock_controls(!snap.lock_controls); break;
        case 6: engine_.set_auto_apply_cars(!snap.auto_apply_cars); break;
        case 7: engine_.set_auto_apply_models(!snap.auto_apply_models); break;
        case 8: engine_.set_lock_sidewall(!snap.lock_sidewall); break;
        case 9:
            engine_.set_menu_key({ 0xDB, MOD_CTRL });
            engine_.set_pad_menu_bind({ static_cast<uint16_t>(PAD_LB | PAD_DOWN) });
            engine_.show_toast("Reset binds to Ctrl+[ & LB+Down", 2.4);
            break;
        default: break;
        }
        return;
    }

    if (!adv) {
        switch (selected_row_) {
        case 0: engine_.apply_builtin_preset(basic_preset_); break;
        case 8:
            t.custom_brakes = !t.custom_brakes;
            engine_.set_tuning(t, true);
            engine_.show_toast(t.custom_brakes ? "Brake Customisation: ON" : "Brake Customisation: OFF (stock restored)", 1.8);
            break;
        case 11: engine_.save_car_preset(); break;
        case 12: engine_.settle_vehicle_on_ground(); break;
        case 13: engine_.reset_current_to_stock(); break;
        case 14: handle_toggle_ui_mode(); break;
        default: break;
        }
        return;
    }

    if (tab_ == Tab::Suspension) {
        if (selected_row_ == 0) {
            t.sync_axles = !t.sync_axles;
            if (t.sync_axles) t.rear = t.front;
            engine_.set_tuning(t, true);
        } else if (selected_row_ == 11) {
            engine_.settle_vehicle_on_ground();
        }
    } else if (tab_ == Tab::Wheels) {
        if (selected_row_ == 0) {
            t.sync_axles = !t.sync_axles;
            if (t.sync_axles) t.rear = t.front;
            engine_.set_tuning(t, true);
        } else if (selected_row_ == 1) {
            engine_.set_lock_sidewall(!snap.lock_sidewall);
        } else if (selected_row_ == 8) {
            t.custom_brakes = !t.custom_brakes;
            engine_.set_tuning(t, true);
            engine_.show_toast(t.custom_brakes ? "Brake Customisation: ON" : "Brake Customisation: OFF (stock restored)", 1.8);
        } else if (selected_row_ == 13) {
            engine_.repair_and_clean_wheels();
        } else if (selected_row_ == 14) {
            t.custom_brakes             = false;
            t.front.wheel_size_scale    = 1.0f; t.rear.wheel_size_scale    = 1.0f;
            t.front.rim_size_scale      = 1.0f; t.rear.rim_size_scale      = 1.0f;
            t.front.wheel_width_scale   = 1.0f; t.rear.wheel_width_scale   = 1.0f;
            t.front.brake_disc_scale    = 1.0f; t.rear.brake_disc_scale    = 1.0f;
            t.front.brake_caliper_scale = 1.0f; t.rear.brake_caliper_scale = 1.0f;
            engine_.set_tuning(t, true);
            engine_.show_toast("Reset wheel & brake sizes to stock");
        }
    } else if (tab_ == Tab::Stance) {
        if (selected_row_ == 0) {
            t.sync_axles = !t.sync_axles;
            if (t.sync_axles) t.rear = t.front;
            engine_.set_tuning(t, true);
        } else if (selected_row_ == 7) {
            t.rear = t.front;
            engine_.set_tuning(t, true);
            engine_.show_toast("Copied Front axle settings to Rear");
        } else if (selected_row_ == 8) {
            engine_.reset_current_to_stock();
        }
    } else if (tab_ == Tab::Presets) {
        int pc = 0;
        builtin_presets(&pc);
        int row = selected_row_;
        if (row >= 0 && row < pc) {
            engine_.apply_builtin_preset(row);
        } else if (row == pc) {
            engine_.save_car_preset();
        } else if (row == pc + 1) {
            engine_.delete_car_preset();
        } else if (row == pc + 2) {
            engine_.set_auto_apply_cars(!snap.auto_apply_cars);
        } else if (row == pc + 3) {
            engine_.set_lock_controls(!snap.lock_controls);
        } else if (row == pc + 4) {
            engine_.set_auto_apply_models(!snap.auto_apply_models);
        } else if (row == pc + 5) {
            engine_.save_model_preset();
        } else if (row == pc + 6) {
            engine_.delete_model_preset();
        } else {
            int slot = row - (pc + 7);
            if (slot >= 0 && slot < 5) engine_.load_custom_slot(slot);
        }
    }
}

void UiMenu::handle_action_reset_item() {
    UiTelemetrySnapshot snap = engine_.snapshot_for_ui();
    VehicleTuning t = snap.tuning;

    const bool adv = snap.advanced_mode;
    const bool on_settings = adv ? (tab_ == Tab::Settings) : (basic_tab_ == 1);
    if (on_settings) {
        if (selected_row_ == 1) engine_.set_menu_pos_right(false);
        else if (selected_row_ == 3) engine_.set_menu_key({ 0xDB, MOD_CTRL });
        else if (selected_row_ == 4) engine_.set_pad_menu_bind({ static_cast<uint16_t>(PAD_LB | PAD_DOWN) });
        return;
    }
    if (!adv) {
        switch (selected_row_) {
        case 1: t.front.ride_height_m = t.rear.ride_height_m = 0.0f; break;
        case 2: t.front.air_ride_m    = t.rear.air_ride_m    = 0.0f; break;
        case 3: t.front.wheel_size_scale = t.rear.wheel_size_scale = 1.0f; if (snap.lock_sidewall) t.front.rim_size_scale = t.rear.rim_size_scale = 1.0f; break;
        case 4: t.front.rim_size_scale   = t.rear.rim_size_scale   = 1.0f; break;
        case 5: t.front.wheel_width_scale = t.rear.wheel_width_scale = 1.0f; break;
        case 6: t.front.track_width_m = t.rear.track_width_m = 0.0f; break;
        case 7: t.front.camber_deg    = t.rear.camber_deg    = 0.0f; break;
        case 8: t.custom_brakes       = false; break;
        case 9: t.front.brake_disc_scale    = t.rear.brake_disc_scale    = 1.0f; break;
        case 10: t.front.brake_caliper_scale = t.rear.brake_caliper_scale = 1.0f; break;
        default: return;
        }
        engine_.set_tuning(t, true);
        engine_.show_toast("Reset parameter to stock", 1.4);
        return;
    }

    if (tab_ == Tab::Suspension) {
        switch (selected_row_) {
        case 1: t.front.ride_height_m = 0.0f; break;
        case 2: t.rear.ride_height_m  = 0.0f; break;
        case 3: t.front.air_ride_m    = 0.0f; break;
        case 4: t.rear.air_ride_m     = 0.0f; break;
        case 5: t.front.travel_ext_m  = 0.0f; break;
        case 6: t.rear.travel_ext_m   = 0.0f; break;
        case 7: t.front.spring_stiff  = 0.0f; break;
        case 8: t.rear.spring_stiff   = 0.0f; break;
        case 9: t.front.damping_scale = 1.0f; break;
        case 10: t.rear.damping_scale = 1.0f; break;
        default: return;
        }
    } else if (tab_ == Tab::Wheels) {
        switch (selected_row_) {
        case 2: t.front.wheel_size_scale  = 1.0f; break;
        case 3: t.rear.wheel_size_scale   = 1.0f; break;
        case 4: t.front.rim_size_scale    = 1.0f; break;
        case 5: t.rear.rim_size_scale     = 1.0f; break;
        case 6: t.front.wheel_width_scale = 1.0f; break;
        case 7: t.rear.wheel_width_scale  = 1.0f; break;
        case 8: t.custom_brakes           = false; break;
        case 9: t.front.brake_disc_scale    = 1.0f; break;
        case 10: t.rear.brake_disc_scale    = 1.0f; break;
        case 11: t.front.brake_caliper_scale = 1.0f; break;
        case 12: t.rear.brake_caliper_scale  = 1.0f; break;
        default: return;
        }
    } else if (tab_ == Tab::Stance) {
        switch (selected_row_) {
        case 1: t.front.track_width_m = 0.0f; break;
        case 2: t.rear.track_width_m  = 0.0f; break;
        case 3: t.front.hub_offset_m  = 0.0f; break;
        case 4: t.rear.hub_offset_m   = 0.0f; break;
        case 5: t.front.camber_deg    = 0.0f; break;
        case 6: t.rear.camber_deg     = 0.0f; break;
        default: return;
        }
    } else {
        return;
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
            open_ = false;
            open_atomic_.store(false, std::memory_order_relaxed);
            engine_.set_menu_open_hint(false);
            held_left_ = held_right_ = held_up_ = held_down_ = false;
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
    // Dynamically resolve XInput & SDL3 strictly on this background thread so neither
    // disconnected-slot PnP probes nor SDL3 joystick locks can ever stall GTA VI's script thread!
    void* xinput_fn = nullptr;
    if (HMODULE mod = GetModuleHandleA("xinput1_4.dll")) {
        xinput_fn = reinterpret_cast<void*>(GetProcAddress(mod, "vise_xinput_get_raw_state"));
        if (!xinput_fn) {
            xinput_fn = reinterpret_cast<void*>(GetProcAddress(mod, "XInputGetState"));
        }
    }
    if (!xinput_fn) {
        HMODULE mod = GetModuleHandleA("xinput9_1_0.dll");
        if (!mod) mod = LoadLibraryA("xinput9_1_0.dll");
        if (mod) {
            xinput_fn = reinterpret_cast<void*>(GetProcAddress(mod, "XInputGetState"));
        }
    }

    bool  sdl_tried             = false;
    void* sdl_was_init          = nullptr;
    void* sdl_lock_joysticks    = nullptr;
    void* sdl_unlock_joysticks  = nullptr;
    void* sdl_get_gamepads      = nullptr;
    void* sdl_get_from_id       = nullptr;
    void* sdl_gamepad_connected = nullptr;
    void* sdl_get_button        = nullptr;
    void* sdl_get_axis          = nullptr;
    void* sdl_free              = nullptr;

    uint8_t connected_xinput_mask = 0x0Fu; // Probe all 4 slots once on startup, then only active slots
    auto last_xinput_rescan = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    auto last_sdl_probe     = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    bool sdl_pad_present    = false;

    for (;;) {
        auto now = std::chrono::steady_clock::now();
        uint16_t cur     = 0;
        uint16_t stick_d = 0;
        bool     fine    = false;
        bool     coarse  = false;
        bool     any_pad = false;

        // 1. Poll active XInput slots; only re-probe disconnected slots every 2.5 seconds
        //    to avoid Windows xinput1_4.dll HID/PnP enumeration stalls!
        if (xinput_fn) {
            auto fn = reinterpret_cast<FnXInputGetState>(xinput_fn);
            bool rescan_disconnected = (now - last_xinput_rescan) >= std::chrono::milliseconds(2500);
            if (rescan_disconnected) {
                last_xinput_rescan = now;
            }
            for (uint32_t slot = 0; slot < 4; ++slot) {
                uint8_t bit = static_cast<uint8_t>(1u << slot);
                if (!(connected_xinput_mask & bit) && !rescan_disconnected) {
                    continue;
                }
                RawXInputState st{};
                if (fn(slot, &st) == 0) {
                    connected_xinput_mask |= bit;
                    any_pad = true;
                    cur |= st.Gamepad.wButtons;
                    if (st.Gamepad.bLeftTrigger  > 110) fine   = true;
                    if (st.Gamepad.bRightTrigger > 110) coarse = true;
                    if (st.Gamepad.sThumbLX < -19000) stick_d |= kPadLeft;
                    if (st.Gamepad.sThumbLX >  19000) stick_d |= kPadRight;
                    if (st.Gamepad.sThumbLY >  19000) stick_d |= kPadUp;
                    if (st.Gamepad.sThumbLY < -19000) stick_d |= kPadDown;
                } else {
                    connected_xinput_mask &= static_cast<uint8_t>(~bit);
                }
            }
        }

        // 2. Also poll SDL3 (DualSense / DualShock / Switch Pro) alongside XInput so DualSense
        //    still works even when VODKA / Steam / a virtual XInput device occupies XInput slot 0.
        //    Discovery is throttled to every 1.5s when no SDL3 pad is present (~0% idle overhead).
        if (!sdl_tried) {
            if (HMODULE sdl = GetModuleHandleA("SDL3.dll")) {
                sdl_tried             = true;
                sdl_was_init          = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_WasInit"));
                sdl_lock_joysticks    = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_LockJoysticks"));
                sdl_unlock_joysticks  = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_UnlockJoysticks"));
                sdl_get_gamepads      = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GetGamepads"));
                sdl_get_from_id       = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GetGamepadFromID"));
                sdl_gamepad_connected = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GamepadConnected"));
                sdl_get_button        = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GetGamepadButton"));
                sdl_get_axis          = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_GetGamepadAxis"));
                sdl_free              = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_free"));
            }
        }

        bool should_poll_sdl = sdl_pad_present || ((now - last_sdl_probe) >= std::chrono::milliseconds(1500));
        if (should_poll_sdl && sdl_get_gamepads && sdl_get_from_id && sdl_get_button && sdl_get_axis && sdl_free) {
            last_sdl_probe = now;
            using FnWasInit     = uint32_t  (__cdecl*)(uint32_t flags);
            using FnVoid        = void      (__cdecl*)();
            using FnGetGamepads = uint32_t* (__cdecl*)(int* count);
            using FnGetFromId   = void*     (__cdecl*)(uint32_t instance_id);
            using FnConnected   = uint8_t   (__cdecl*)(void* gamepad);
            using FnGetButton   = uint8_t   (__cdecl*)(void* gamepad, int button);
            using FnGetAxis     = int16_t   (__cdecl*)(void* gamepad, int axis);
            using FnFree        = void      (__cdecl*)(void* mem);

            constexpr uint32_t kSdlInitGamepad = 0x00002000u;
            bool sdl_ready = true;
            if (sdl_was_init) {
                auto fn_was_init = reinterpret_cast<FnWasInit>(sdl_was_init);
                sdl_ready = (fn_was_init(kSdlInitGamepad) & kSdlInitGamepad) != 0;
            }

            bool found_sdl = false;
            if (sdl_ready) {
                auto fn_lock   = reinterpret_cast<FnVoid>(sdl_lock_joysticks);
                auto fn_unlock = reinterpret_cast<FnVoid>(sdl_unlock_joysticks);
                auto fn_list   = reinterpret_cast<FnGetGamepads>(sdl_get_gamepads);
                auto fn_fromid = reinterpret_cast<FnGetFromId>(sdl_get_from_id);
                auto fn_conn   = reinterpret_cast<FnConnected>(sdl_gamepad_connected);
                auto fn_btn    = reinterpret_cast<FnGetButton>(sdl_get_button);
                auto fn_axis   = reinterpret_cast<FnGetAxis>(sdl_get_axis);
                auto fn_free   = reinterpret_cast<FnFree>(sdl_free);

                int count = 0;
                if (uint32_t* ids = fn_list(&count)) {
                    if (count > 0) {
                        if (fn_lock) fn_lock();
                        for (int i = 0; i < count; ++i) {
                            void* gp = fn_fromid(ids[i]);
                            if (!gp) continue;
                            if (fn_conn && !fn_conn(gp)) continue;
                            found_sdl = true;
                            any_pad   = true;
                            if (fn_btn(gp, 0))  cur |= kPadA;
                            if (fn_btn(gp, 1))  cur |= kPadB;
                            if (fn_btn(gp, 2))  cur |= kPadX;
                            if (fn_btn(gp, 3))  cur |= kPadY;
                            if (fn_btn(gp, 4))  cur |= kPadBack;
                            if (fn_btn(gp, 6))  cur |= kPadStart;
                            if (fn_btn(gp, 7))  cur |= kPadL3;
                            if (fn_btn(gp, 8))  cur |= kPadR3;
                            if (fn_btn(gp, 9))  cur |= kPadLB;
                            if (fn_btn(gp, 10)) cur |= kPadRB;
                            if (fn_btn(gp, 11)) cur |= kPadUp;
                            if (fn_btn(gp, 12)) cur |= kPadDown;
                            if (fn_btn(gp, 13)) cur |= kPadLeft;
                            if (fn_btn(gp, 14)) cur |= kPadRight;

                            int16_t lx = fn_axis(gp, 0);
                            int16_t ly = fn_axis(gp, 1);
                            int16_t lt = fn_axis(gp, 4);
                            int16_t rt = fn_axis(gp, 5);
                            if (lt > 14000) fine   = true;
                            if (rt > 14000) coarse = true;
                            if (lx < -19000) stick_d |= kPadLeft;
                            if (lx >  19000) stick_d |= kPadRight;
                            if (ly < -19000) stick_d |= kPadUp;
                            if (ly >  19000) stick_d |= kPadDown;
                        }
                        if (fn_unlock) fn_unlock();
                    }
                    fn_free(ids);
                }
            }
            sdl_pad_present = found_sdl;
        }

        uint64_t packed = static_cast<uint64_t>(cur)
                        | (static_cast<uint64_t>(stick_d) << 16)
                        | (fine    ? (1ull << 32) : 0ull)
                        | (coarse  ? (1ull << 33) : 0ull)
                        | (any_pad ? (1ull << 34) : 0ull);
        pad_atomic_state_.store(packed, std::memory_order_relaxed);

        // Poll at ~60 Hz while menu is open, ~33 Hz while closed (wakes immediately on shutdown)
        auto sleep_ms = open_atomic_.load(std::memory_order_relaxed) ? 16 : 30;
        std::unique_lock<std::mutex> lk(pad_stop_mtx_);
        if (pad_cv_.wait_for(lk, std::chrono::milliseconds(sleep_ms), [this] { return pad_stop_; })) {
            break;
        }
    }
}

void UiMenu::process_gamepad_state(double dt_seconds, uint64_t packed) {
    bool any_pad = (packed & (1ull << 34)) != 0;
    if (!any_pad) {
        prev_pad_btns_ = 0;
        prev_nav_dirs_ = 0;
        return;
    }

    uint16_t cur     = static_cast<uint16_t>(packed & 0xFFFFu) & 0xF3FFu;
    uint16_t stick_d = static_cast<uint16_t>((packed >> 16) & 0xFFFFu);
    bool     fine    = (packed & (1ull << 32)) != 0;
    bool     coarse  = (packed & (1ull << 33)) != 0;

    uint16_t prev    = prev_pad_btns_;
    uint16_t edge    = static_cast<uint16_t>(cur & ~prev);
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
        if (capturing_hotkey_) {
            capturing_hotkey_ = false;
            wake_overlay();
            return;
        }
        open_ = false;
        open_atomic_.store(false, std::memory_order_relaxed);
        engine_.set_menu_open_hint(false);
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

    bool is_open_local = false;
    Tab  tab_local = Tab::Suspension;
    int  basic_tab_local = 0;
    int  basic_preset_local = 0;
    int  sel_local = 0;
    bool cap_hk_local  = false;
    bool cap_pad_local = false;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        is_open_local = open_;
        tab_local = tab_;
        basic_tab_local = basic_tab_;
        basic_preset_local = basic_preset_;
        sel_local = selected_row_;
        cap_hk_local  = capturing_hotkey_;
        cap_pad_local = capturing_pad_;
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
    const float ftr_h   = 48.0f * sc;
    const int   max_vis = 12;

    const bool adv_local = snap.advanced_mode;
    RowList rows;
    if (adv_local) {
        build_rows(static_cast<int>(tab_local), snap, cap_hk_local, cap_pad_local, rows);
    } else {
        build_basic_rows(basic_tab_local, snap, basic_preset_local, cap_hk_local, cap_pad_local, rows);
    }
    int total_rows = rows.size();

    float body_h = 0.0f;
    int vis_rows = 0;
    if (adv_local && tab_local == Tab::LiveInfo) {
        int wc = std::max(4, std::min(snap.wheel_count, 8));
        body_h = (36.0f + wc * 39.0f + 68.0f) * sc;
    } else {
        vis_rows = std::min(total_rows, max_vis);
        body_h = (vis_rows * row_h) + 14.0f * sc;
    }
    const float panel_h = hdr_h + tab_h + body_h + ftr_h;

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
    draw_txt(d, vpx + 18.0f * sc, vpy + 1.5f * sc, "v1.4", 10.2f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.96f, VISE_TEXT_ALIGN_CENTER);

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

    const float body_y = tab_y + tab_h + 8.0f * sc;

    if (adv_local && tab_local == Tab::LiveInfo) {
        char status_line[120];
        std::snprintf(status_line, sizeof(status_line), "Status: %s", snap.status_message);
        draw_txt(d, panel_x + 14.0f * sc, body_y, status_line, 11.4f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, ac.r, ac.g, ac.b, 0.96f);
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
        draw_txt(d, panel_x + 24.0f * sc, cred_y + 6.0f * sc, "VIStancer v1.4.1  -  Created by Bepsi", 11.6f * sc, VISE_TEXT_WEIGHT_SEMIBOLD, 1.0f, 1.0f, 1.0f, 0.98f);
        draw_txt(d, panel_x + 24.0f * sc, cred_y + 22.5f * sc, "Disclaimer: Independent GTA VI mod by Bepsi (Frame-Gen Safe).", 10.3f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.78f, 0.82f, 0.88f, 0.92f);
        draw_txt(d, panel_x + 24.0f * sc, cred_y + 36.5f * sc, "Not affiliated with or endorsed by the original VStancer team.", 10.1f * sc, VISE_TEXT_WEIGHT_REGULAR, 0.78f, 0.82f, 0.88f, 0.92f);
    } else {
        int scroll = 0;
        if (total_rows > max_vis) {
            scroll = std::max(0, std::min(sel_local - max_vis / 2, total_rows - max_vis));
        }

        const char* active_desc = "";
        for (int vi = 0; vi < vis_rows; ++vi) {
            int idx = scroll + vi;
            if (idx >= total_rows) break;
            const RowDef& r = rows[idx];
            bool selected = (idx == sel_local);
            if (selected) active_desc = r.desc;

            float ry = body_y + vi * row_h;
            float rx = panel_x + 10.0f * sc;
            float rw = panel_w - 20.0f * sc;

            if (selected) {
                d->draw_rect(d->ctx, rx, ry, rw, row_h - 3.0f * sc, ac.r, ac.g, ac.b, 0.15f, 5.0f * sc);
                d->draw_rect(d->ctx, rx, ry + 3.0f * sc, 3.0f * sc, row_h - 9.0f * sc, ac.r, ac.g, ac.b, 0.98f, 1.5f * sc);
            } else if ((vi % 2) == 1) {
                d->draw_rect(d->ctx, rx, ry, rw, row_h - 3.0f * sc, 1.0f, 1.0f, 1.0f, 0.028f, 4.0f * sc);
            }

            draw_txt(d, rx + 12.0f * sc, ry + 6.5f * sc, r.label,
                selected ? 12.6f * sc : 12.2f * sc,
                selected ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR,
                1.0f, 1.0f, 1.0f, selected ? 0.99f : 0.86f);

            if (r.kind == RowDef::Kind::Slider) {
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
                const bool on_settings_view = adv_local ? (tab_local == Tab::Settings) : (basic_tab_local == 1);
                if (on_settings_view && idx == 2) {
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
        }

        if (total_rows > max_vis) {
            float track_x = panel_x + panel_w - 6.0f * sc;
            float track_y = body_y + 2.0f * sc;
            float track_h = (vis_rows * row_h) - 6.0f * sc;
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
        std::snprintf(hint_line, sizeof(hint_line),
            "Q/E Tabs  |  Arrows Edit  |  F/Y Mode  |  R Reset  |  %s Close",
            format_hotkey(snap.menu_key).c_str());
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
