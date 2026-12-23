#pragma once

#include <cmath>
#include <cstdint>
#include <string>

namespace vstancer {

constexpr float kPi       = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

// Relative or absolute tuning values for one axle (Front or Rear).
// Wheel sizes are stored as scales (1.0 = stock) so presets work seamlessly across
// compacts, muscle cars, supercars, trucks, and SUVs!
struct AxleTuning {
    // Suspension
    float ride_height_m    = 0.0f; // CSuspension + 0x48 (meters; negative lowers, positive raises)
    float air_ride_m       = 0.0f; // CSuspension + 0x4C (meters; full slam/lift override)
    float travel_ext_m     = 0.0f; // CSuspension + 0x38 (meters; extra droop / lower travel)
    float spring_stiff     = 0.0f; // CSuspension + 0x44 (spring rate delta)
    float damping_scale    = 1.0f; // CSuspension + 0x74 (damping multiplier, 1.0 = stock)

    // Wheel Size
    float wheel_size_scale = 1.0f; // Outer tyre radius multiplier (0.45 .. 2.50)
    float rim_size_scale   = 1.0f; // Rim radius multiplier (0.45 .. 2.50, clamped <= 0.97*tyre)
    float wheel_width_scale= 1.0f; // Tyre & rim width multiplier (0.40 .. 2.50)

    // Stance
    float track_width_m    = 0.0f; // CWheel + 0x12B4 (meters; positive pushes wheels outward)
    float hub_offset_m     = 0.0f; // CWheel + 0x12B8 (meters; rim/spacer offset)
    float camber_deg       = 0.0f; // CWheel + 0x12A8 (degrees; negative tilts top inward)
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
