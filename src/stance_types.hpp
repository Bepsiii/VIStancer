#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace vstancer {

constexpr float kPi       = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

enum class AccentColor : uint8_t {
    Cyan    = 0,
    Magenta = 1, // Default for VIStancer
    Amber   = 2,
    White   = 3,
    Mint    = 4,
    Red     = 5,
    Blue    = 6,
    Violet  = 7,
    Count   = 8
};

struct AccentRgb {
    float r, g, b;
    const char* name;
    const char* token;
};

inline const AccentRgb& accent_info(AccentColor c) noexcept {
    static constexpr AccentRgb kAccents[] = {
        { 0.14f, 0.84f, 0.94f, "Electric Cyan", "cyan"    },
        { 0.96f, 0.25f, 0.56f, "Vice Magenta",  "magenta" },
        { 0.96f, 0.62f, 0.08f, "Sunset Amber",  "amber"   },
        { 0.92f, 0.94f, 0.98f, "Ice White",     "white"   },
        { 0.10f, 0.80f, 0.55f, "Emerald Mint",  "mint"    },
        { 0.94f, 0.26f, 0.26f, "Crimson Red",   "red"     },
        { 0.24f, 0.54f, 0.98f, "Cobalt Blue",   "blue"    },
        { 0.66f, 0.36f, 0.98f, "Royal Violet",  "violet"  },
    };
    uint8_t idx = static_cast<uint8_t>(c);
    if (idx >= static_cast<uint8_t>(AccentColor::Count)) idx = 1;
    return kAccents[idx];
}

inline AccentColor parse_accent_color(const std::string& raw, AccentColor fallback) noexcept {
    std::string lo;
    lo.reserve(raw.size());
    for (char ch : raw) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n')
            lo.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    for (uint8_t i = 0; i < static_cast<uint8_t>(AccentColor::Count); ++i) {
        const auto& a = accent_info(static_cast<AccentColor>(i));
        std::string nlo;
        for (const char* p = a.name; *p; ++p) {
            if (*p != ' ') nlo.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
        }
        if (lo == a.token || lo == nlo || lo == std::to_string(i)) {
            return static_cast<AccentColor>(i);
        }
    }
    return fallback;
}

enum ModMask : uint8_t {
    MOD_NONE  = 0,
    MOD_CTRL  = 1 << 0,
    MOD_SHIFT = 1 << 1,
    MOD_ALT   = 1 << 2,
};

struct HotkeyBinding {
    uint32_t vk   = 0xDB; // VK_OEM_4 ('[')
    uint8_t  mods = MOD_CTRL; // Ctrl + [ default

    bool valid() const noexcept { return vk != 0; }
};

// Standard XInput / SDL3-normalized gamepad button bitmask
enum PadBit : uint16_t {
    PAD_UP    = 0x0001u,
    PAD_DOWN  = 0x0002u,
    PAD_LEFT  = 0x0004u,
    PAD_RIGHT = 0x0008u,
    PAD_START = 0x0010u,
    PAD_BACK  = 0x0020u,
    PAD_L3    = 0x0040u,
    PAD_R3    = 0x0080u,
    PAD_LB    = 0x0100u,
    PAD_RB    = 0x0200u,
    PAD_A     = 0x1000u,
    PAD_B     = 0x2000u,
    PAD_X     = 0x4000u,
    PAD_Y     = 0x8000u,
};

struct PadBinding {
    uint16_t mask = static_cast<uint16_t>(PAD_LB | PAD_DOWN); // Default: LB + Down (L1 + D-Pad Down)

    bool enabled() const noexcept { return mask != 0; }
};

inline std::string format_pad_binding(PadBinding b) {
    if (b.mask == 0) return "Disabled";
    struct Entry { uint16_t bit; const char* name; };
    static constexpr Entry kOrder[] = {
        { PAD_LB,    "LB"    },
        { PAD_RB,    "RB"    },
        { PAD_BACK,  "Back"  },
        { PAD_START, "Start" },
        { PAD_L3,    "L3"    },
        { PAD_R3,    "R3"    },
        { PAD_UP,    "Up"    },
        { PAD_DOWN,  "Down"  },
        { PAD_LEFT,  "Left"  },
        { PAD_RIGHT, "Right" },
        { PAD_A,     "A"     },
        { PAD_B,     "B"     },
        { PAD_X,     "X"     },
        { PAD_Y,     "Y"     },
    };
    std::string out;
    for (const auto& e : kOrder) {
        if (b.mask & e.bit) {
            if (!out.empty()) out += "+";
            out += e.name;
        }
    }
    return out.empty() ? "Disabled" : out;
}

inline PadBinding parse_pad_binding(const std::string& raw, PadBinding fallback) noexcept {
    auto trim_s = [](const std::string& in) {
        size_t a = 0;
        while (a < in.size() && (in[a] == ' ' || in[a] == '\t' || in[a] == '\r' || in[a] == '\n')) ++a;
        size_t b = in.size();
        while (b > a && (in[b - 1] == ' ' || in[b - 1] == '\t' || in[b - 1] == '\r' || in[b - 1] == '\n')) --b;
        return in.substr(a, b - a);
    };
    auto lower_s = [](std::string in) {
        for (char& ch : in) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return in;
    };

    std::string cleaned = lower_s(trim_s(raw));
    if (cleaned.empty()) return fallback;
    if (cleaned == "none" || cleaned == "off" || cleaned == "disabled" || cleaned == "0") {
        return PadBinding{ 0 };
    }

    uint16_t mask = 0;
    size_t pos = 0;
    while (pos <= cleaned.size()) {
        size_t plus = cleaned.find('+', pos);
        std::string tok = trim_s(plus == std::string::npos ? cleaned.substr(pos) : cleaned.substr(pos, plus - pos));
        if      (tok == "lb" || tok == "l1")                                    mask |= PAD_LB;
        else if (tok == "rb" || tok == "r1")                                    mask |= PAD_RB;
        else if (tok == "back" || tok == "view" || tok == "select" || tok == "share" || tok == "create") mask |= PAD_BACK;
        else if (tok == "start" || tok == "menu" || tok == "options")           mask |= PAD_START;
        else if (tok == "l3" || tok == "ls")                                    mask |= PAD_L3;
        else if (tok == "r3" || tok == "rs")                                    mask |= PAD_R3;
        else if (tok == "up" || tok == "dpadup" || tok == "dpad_up")            mask |= PAD_UP;
        else if (tok == "down" || tok == "dpaddown" || tok == "dpad_down")      mask |= PAD_DOWN;
        else if (tok == "left" || tok == "dpadleft" || tok == "dpad_left")      mask |= PAD_LEFT;
        else if (tok == "right" || tok == "dpadright" || tok == "dpad_right")   mask |= PAD_RIGHT;
        else if (tok == "a" || tok == "cross")                                  mask |= PAD_A;
        else if (tok == "b" || tok == "circle")                                 mask |= PAD_B;
        else if (tok == "x" || tok == "square")                                 mask |= PAD_X;
        else if (tok == "y" || tok == "triangle")                               mask |= PAD_Y;
        else if (!tok.empty()) {
            char* endp = nullptr;
            unsigned long num = std::strtoul(tok.c_str(), &endp, 0);
            if (endp && *endp == '\0' && num > 0 && num <= 0xFFFFul) {
                mask |= static_cast<uint16_t>(num & 0xF3FFu);
            }
        }
        if (plus == std::string::npos) break;
        pos = plus + 1;
    }
    return mask != 0 ? PadBinding{ mask } : fallback;
}

inline PadBinding cycle_pad_preset(PadBinding cur, int dir) noexcept {
    static constexpr uint16_t kPresets[] = {
        static_cast<uint16_t>(PAD_LB | PAD_DOWN),   // LB+Down (default)
        static_cast<uint16_t>(PAD_LB | PAD_UP),     // LB+Up
        static_cast<uint16_t>(PAD_LB | PAD_LEFT),   // LB+Left
        static_cast<uint16_t>(PAD_LB | PAD_RIGHT),  // LB+Right
        static_cast<uint16_t>(PAD_RB | PAD_DOWN),   // RB+Down
        static_cast<uint16_t>(PAD_RB | PAD_UP),     // RB+Up
        static_cast<uint16_t>(PAD_RB | PAD_LEFT),   // RB+Left
        static_cast<uint16_t>(PAD_RB | PAD_RIGHT),  // RB+Right
        static_cast<uint16_t>(PAD_LB | PAD_RB),     // LB+RB
        static_cast<uint16_t>(PAD_L3 | PAD_R3),     // L3+R3
        static_cast<uint16_t>(PAD_BACK | PAD_DOWN), // Back+Down
        0u                                          // Disabled
    };
    constexpr int n = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));
    int idx = -1;
    for (int i = 0; i < n; ++i) {
        if (kPresets[i] == cur.mask) { idx = i; break; }
    }
    if (idx < 0) idx = (dir >= 0) ? 0 : (n - 1);
    else idx = (idx + (dir >= 0 ? 1 : -1) + n) % n;
    return PadBinding{ kPresets[idx] };
}

inline std::string format_hotkey(HotkeyBinding b) {
    if (!b.valid()) return "None";
    std::string s;
    if (b.mods & MOD_CTRL)  s += "Ctrl+";
    if (b.mods & MOD_SHIFT) s += "Shift+";
    if (b.mods & MOD_ALT)   s += "Alt+";
    uint32_t vk = b.vk;
    if (vk >= 0x70 && vk <= 0x87) {
        s += "F" + std::to_string(vk - 0x6F);
    } else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        s.push_back(static_cast<char>(vk));
    } else if (vk >= 0x60 && vk <= 0x69) {
        s += "Num" + std::to_string(vk - 0x60);
    } else {
        switch (vk) {
            case 0x2D: s += "Insert"; break;
            case 0x2E: s += "Delete"; break;
            case 0x24: s += "Home"; break;
            case 0x23: s += "End"; break;
            case 0x21: s += "PageUp"; break;
            case 0x22: s += "PageDown"; break;
            case 0x13: s += "Pause"; break;
            case 0x91: s += "ScrollLock"; break;
            case 0xC0: s += "`"; break;
            case 0xBD: s += "-"; break;
            case 0xBB: s += "="; break;
            case 0xDB: s += "["; break;
            case 0xDD: s += "]"; break;
            case 0xDC: s += "\\"; break;
            case 0xBA: s += ";"; break;
            case 0xDE: s += "'"; break;
            case 0xBC: s += ","; break;
            case 0xBE: s += "."; break;
            case 0xBF: s += "/"; break;
            default: {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "0x%02X", vk);
                s += buf;
                break;
            }
        }
    }
    return s;
}

inline HotkeyBinding parse_hotkey_string(const std::string& raw, HotkeyBinding fallback) noexcept {
    auto trim_s = [](const std::string& in) {
        size_t a = 0;
        while (a < in.size() && (in[a] == ' ' || in[a] == '\t' || in[a] == '\r' || in[a] == '\n')) ++a;
        size_t b = in.size();
        while (b > a && (in[b - 1] == ' ' || in[b - 1] == '\t' || in[b - 1] == '\r' || in[b - 1] == '\n')) --b;
        return in.substr(a, b - a);
    };
    auto lower_s = [](std::string in) {
        for (char& ch : in) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return in;
    };

    std::string cleaned = trim_s(raw);
    if (cleaned.empty()) return fallback;

    HotkeyBinding out{ 0, MOD_NONE };
    size_t pos = 0;
    while (pos <= cleaned.size()) {
        size_t plus = cleaned.find('+', pos);
        std::string tok = trim_s(plus == std::string::npos ? cleaned.substr(pos) : cleaned.substr(pos, plus - pos));
        std::string tlo = lower_s(tok);

        if (tlo == "ctrl" || tlo == "control") out.mods |= MOD_CTRL;
        else if (tlo == "shift")               out.mods |= MOD_SHIFT;
        else if (tlo == "alt")                 out.mods |= MOD_ALT;
        else if (!tlo.empty()) {
            uint32_t vk = 0;
            if (tlo.size() >= 2 && tlo[0] == 'f' && std::isdigit(static_cast<unsigned char>(tlo[1]))) {
                unsigned long n = std::strtoul(tlo.c_str() + 1, nullptr, 10);
                if (n >= 1 && n <= 24) vk = static_cast<uint32_t>(0x6F + n);
            } else if (tlo == "insert" || tlo == "ins")      vk = 0x2D;
            else if (tlo == "delete" || tlo == "del")        vk = 0x2E;
            else if (tlo == "home")                          vk = 0x24;
            else if (tlo == "end")                           vk = 0x23;
            else if (tlo == "pageup" || tlo == "pgup")       vk = 0x21;
            else if (tlo == "pagedown" || tlo == "pgdn")     vk = 0x22;
            else if (tlo == "pause")                         vk = 0x13;
            else if (tlo == "scrolllock")                    vk = 0x91;
            else if (tlo == "[" || tlo == "lbracket" || tlo == "oem4") vk = 0xDB;
            else if (tlo == "]" || tlo == "rbracket" || tlo == "oem6") vk = 0xDD;
            else if (tlo == "-" || tlo == "minus")           vk = 0xBD;
            else if (tlo == "=" || tlo == "equals")          vk = 0xBB;
            else if (tlo == "`" || tlo == "grave" || tlo == "tilde") vk = 0xC0;
            else if (tlo == "\\" || tlo == "backslash")      vk = 0xDC;
            else if (tlo == ";" || tlo == "semicolon")       vk = 0xBA;
            else if (tlo == "'" || tlo == "quote")           vk = 0xDE;
            else if (tlo == "," || tlo == "comma")           vk = 0xBC;
            else if (tlo == "." || tlo == "period")          vk = 0xBE;
            else if (tlo == "/" || tlo == "slash")           vk = 0xBF;
            else if (tlo.size() == 1 && std::isalnum(static_cast<unsigned char>(tlo[0])))
                vk = static_cast<uint32_t>(std::toupper(static_cast<unsigned char>(tlo[0])));
            else if (tlo.rfind("num", 0) == 0 && tlo.size() == 4 && std::isdigit(static_cast<unsigned char>(tlo[3])))
                vk = static_cast<uint32_t>(0x60 + (tlo[3] - '0'));
            else {
                char* endp = nullptr;
                unsigned long num = std::strtoul(tlo.c_str(), &endp, 0);
                if (endp && *endp == '\0' && num >= 0x08 && num <= 0xFE) vk = static_cast<uint32_t>(num);
            }
            if (vk != 0) out.vk = vk;
        }
        if (plus == std::string::npos) break;
        pos = plus + 1;
    }
    return out.vk != 0 ? out : fallback;
}

// Relative or absolute tuning values for one axle (Front or Rear).
struct AxleTuning {
    // Suspension
    float ride_height_m    = 0.0f;
    float air_ride_m       = 0.0f;
    float travel_ext_m     = 0.0f;
    float spring_stiff     = 0.0f;
    float damping_scale    = 1.0f;

    // Wheel Size
    float wheel_size_scale = 1.0f;
    float rim_size_scale   = 1.0f;
    float wheel_width_scale= 1.0f;

    // Stance
    float track_width_m       = 0.0f;
    float hub_offset_m        = 0.0f;
    float camber_deg          = 0.0f;

    // Brakes (applied when VehicleTuning::custom_brakes is enabled)
    float brake_disc_scale    = 1.0f;
    float brake_caliper_scale = 1.0f;
};

struct VehicleTuning {
    bool       sync_axles              = false;
    bool       custom_brakes           = false;
    float      steering_lock_delta_deg = 0.0f; // Real handling max front steering lock delta (-20..+35 deg)
    AxleTuning front{};
    AxleTuning rear{};
};

struct NamedPreset {
    const char*   name;
    const char*   desc;
    VehicleTuning tuning;
};

inline const NamedPreset* builtin_presets(int* out_count) {
    // Carefully calibrated against GTA VI's CSuspension_RecalcLimits (0x145211AC0) so every preset
    // preserves safe compression/droop margins & critical spring damping (no floating or pogo-bouncing).
    static const NamedPreset kPresets[] = {
        {
            "Stock",
            "Restore exact factory suspension, stance & wheel dimensions",
            VehicleTuning{ false, false, 0.0f, AxleTuning{}, AxleTuning{} }
        },
        {
            "Flush Street",
            "Clean street drop, flush fitment, subtle -2.5 deg camber",
            VehicleTuning{
                false, false, 0.0f,
                { -0.040f,  0.000f, 0.00f,  0.40f, 1.15f, 1.03f, 1.08f, 1.10f, 0.035f, 0.010f, -2.2f, 1.0f, 1.0f },
                { -0.040f,  0.000f, 0.00f,  0.40f, 1.15f, 1.03f, 1.08f, 1.15f, 0.045f, 0.010f, -2.5f, 1.0f, 1.0f }
            }
        },
        {
            "Slammed / Stance",
            "Tucked fenders, deep air-ride slam, -7.5 deg camber, firm coils",
            VehicleTuning{
                false, false, 0.0f,
                { -0.065f, -0.025f, 0.00f,  1.00f, 1.45f, 0.98f, 1.08f, 1.12f, 0.055f, 0.015f, -6.5f, 1.0f, 1.0f },
                { -0.065f, -0.025f, 0.00f,  1.00f, 1.45f, 0.98f, 1.08f, 1.18f, 0.065f, 0.015f, -8.0f, 1.0f, 1.0f }
            }
        },
        {
            "Drift Spec",
            "Wide front track, +18 deg real steering angle, -6 deg front camber",
            VehicleTuning{
                false, false, 18.0f,
                { -0.045f, -0.010f, 0.00f,  0.80f, 1.30f, 1.00f, 1.06f, 1.12f, 0.070f, 0.015f, -6.0f, 1.0f, 1.0f },
                { -0.040f, -0.005f, 0.00f,  0.60f, 1.25f, 1.02f, 1.06f, 1.22f, 0.045f, 0.010f, -1.5f, 1.0f, 1.0f }
            }
        },
        {
            "Track / Time Attack",
            "Wide meats, low center of gravity, balanced track camber & damping",
            VehicleTuning{
                false, false, 0.0f,
                { -0.038f, -0.005f, 0.00f,  1.00f, 1.40f, 1.02f, 1.04f, 1.20f, 0.050f, 0.010f, -3.0f, 1.0f, 1.0f },
                { -0.035f, -0.005f, 0.00f,  1.00f, 1.40f, 1.02f, 1.04f, 1.28f, 0.060f, 0.010f, -2.0f, 1.0f, 1.0f }
            }
        },
        {
            "Donk / Big Rims",
            "Lifted stance with massive oversized low-profile wheels",
            VehicleTuning{
                false, false, 0.0f,
                {  0.055f,  0.035f, 0.04f,  0.60f, 1.25f, 1.28f, 1.50f, 1.05f, 0.040f, 0.015f,  0.0f, 1.0f, 1.0f },
                {  0.055f,  0.035f, 0.04f,  0.60f, 1.25f, 1.28f, 1.50f, 1.08f, 0.045f, 0.015f,  0.0f, 1.0f, 1.0f }
            }
        },
        {
            "Off-Road / Crawler",
            "Clean lift, extra travel, oversized meaty tyres, plush shocks",
            VehicleTuning{
                false, false, 0.0f,
                {  0.065f,  0.035f, 0.07f, -0.20f, 0.90f, 1.25f, 0.95f, 1.28f, 0.075f, 0.015f,  0.0f, 1.0f, 1.0f },
                {  0.065f,  0.035f, 0.07f, -0.20f, 0.90f, 1.25f, 0.95f, 1.32f, 0.080f, 0.015f,  0.0f, 1.0f, 1.0f }
            }
        },
        {
            "Carolina Squat",
            "Lifted nose, tucked rear drop, wide deep-dish wheels",
            VehicleTuning{
                false, false, 0.0f,
                {  0.065f,  0.045f, 0.05f,  0.50f, 1.20f, 1.15f, 1.25f, 1.22f, 0.085f, 0.025f,  0.0f, 1.0f, 1.0f },
                { -0.055f, -0.025f, 0.00f,  0.80f, 1.35f, 1.15f, 1.25f, 1.22f, 0.085f, 0.025f, -1.5f, 1.0f, 1.0f }
            }
        },
    };
    if (out_count) *out_count = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));
    return kPresets;
}

} // namespace vstancer
