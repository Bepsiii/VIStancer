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
    float track_width_m    = 0.0f;
    float hub_offset_m     = 0.0f;
    float camber_deg       = 0.0f;
};

struct VehicleTuning {
    bool       sync_axles = false;
    AxleTuning front{};
    AxleTuning rear{};
};

struct NamedPreset {
    const char*   name;
    const char*   desc;
    VehicleTuning tuning;
};

inline const NamedPreset* builtin_presets(int* out_count) {
    static const NamedPreset kPresets[] = {
        {
            "Stock",
            "Restore exact factory suspension, stance & wheel dimensions",
            VehicleTuning{ false, AxleTuning{}, AxleTuning{} }
        },
        {
            "Flush Street",
            "Clean street drop, flush fitment, subtle -2.5 deg camber",
            VehicleTuning{
                false,
                { -0.055f, 0.000f, 0.00f, 1.0f, 1.25f, 1.04f, 1.12f, 1.12f, 0.045f, 0.015f, -2.5f },
                { -0.055f, 0.000f, 0.00f, 1.0f, 1.25f, 1.04f, 1.12f, 1.18f, 0.055f, 0.015f, -2.8f }
            }
        },
        {
            "Slammed / Stance",
            "Tucked fenders, deep air-ride slam, -8.5 deg camber, stiff coils",
            VehicleTuning{
                false,
                { -0.100f, -0.070f, -0.04f, 4.5f, 2.00f, 0.96f, 1.12f, 1.18f, 0.075f, 0.025f, -8.0f },
                { -0.105f, -0.075f, -0.04f, 4.5f, 2.00f, 0.96f, 1.12f, 1.24f, 0.085f, 0.025f, -9.5f }
            }
        },
        {
            "Drift Spec",
            "Wide front track, -7 deg front camber, grippy neutral rear",
            VehicleTuning{
                false,
                { -0.065f, -0.020f, 0.00f, 3.0f, 1.60f, 1.00f, 1.08f, 1.15f, 0.090f, 0.020f, -7.0f },
                { -0.055f, -0.010f, 0.00f, 2.0f, 1.35f, 1.02f, 1.08f, 1.25f, 0.055f, 0.010f, -1.5f }
            }
        },
        {
            "Track / Time Attack",
            "Wide meats, low center of gravity, balanced track camber & damping",
            VehicleTuning{
                false,
                { -0.050f, -0.015f, 0.00f, 3.5f, 1.85f, 1.02f, 1.05f, 1.28f, 0.060f, 0.010f, -3.2f },
                { -0.045f, -0.010f, 0.00f, 3.5f, 1.85f, 1.03f, 1.05f, 1.36f, 0.070f, 0.010f, -2.2f }
            }
        },
        {
            "Donk / Big Rims",
            "Lifted stance with massive 1.45x oversized low-profile wheels",
            VehicleTuning{
                false,
                { 0.140f, 0.120f, 0.12f, 2.0f, 1.40f, 1.45f, 1.72f, 1.05f, 0.050f, 0.020f, 0.0f },
                { 0.140f, 0.120f, 0.12f, 2.0f, 1.40f, 1.45f, 1.72f, 1.10f, 0.055f, 0.020f, 0.0f }
            }
        },
        {
            "Off-Road / Crawler",
            "High lift, long suspension travel, oversized meaty tyres, plush shocks",
            VehicleTuning{
                false,
                { 0.150f, 0.110f, 0.18f, -1.0f, 0.70f, 1.35f, 0.95f, 1.38f, 0.110f, 0.020f, 0.0f },
                { 0.150f, 0.110f, 0.18f, -1.0f, 0.70f, 1.35f, 0.95f, 1.42f, 0.115f, 0.020f, 0.0f }
            }
        },
        {
            "Carolina Squat",
            "Sky-high front lift, tucked rear drop, wide deep-dish wheels",
            VehicleTuning{
                false,
                { 0.160f, 0.140f, 0.14f, 1.5f, 1.20f, 1.22f, 1.35f, 1.30f, 0.120f, 0.040f, 0.0f },
                { -0.100f, -0.080f, -0.04f, 2.5f, 1.50f, 1.22f, 1.35f, 1.30f, 0.120f, 0.040f, -1.5f }
            }
        },
    };
    if (out_count) *out_count = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));
    return kPresets;
}

} // namespace vstancer
