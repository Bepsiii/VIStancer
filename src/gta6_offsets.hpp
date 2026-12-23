#pragma once

#include <cstddef>
#include <cstdint>

namespace vstancer::gta6 {

// Binary-verified identity for GTA VI Xbox Series build 1.0.2.1 (game_scarlett_master.exe)
constexpr uint32_t kExpectedCoffTimestamp = 0x6AF783D4u;
constexpr uint64_t kExpectedImageSize     = 184995840ull;

// Native hashes (profiles/natives.1.0.2.1.json)
constexpr uint64_t kHash_PlayerPedId              = 0x2DFE46C8D8A0DAA1ull; // PLAYER::GET_PLAYER_PED (wait: resolved by name at runtime!)

// Verified RVAs relative to game_scarlett_master.exe image base
namespace rva {
constexpr uint64_t ResolveVehicleFromHandle   = 0x00D35050ull; // CVehicle* (const uint64_t handle[2])
constexpr uint64_t GetWheelManagerComp        = 0x0515D910ull; // CVehicleWheelManagerComponent* (uint32_t ecsId)
constexpr uint64_t GetVehiclePlateComp        = 0x04E681D0ull; // CVehiclePlateComponent* (uint32_t ecsId)
constexpr uint64_t CWheel_SetTyreAndRimRadius = 0x005EF6F0ull; // void (CWheel*, float tyreRad, float rimRad)
constexpr uint64_t CWheel_SetTyreWidth        = 0x005EF6C0ull; // void (CWheel*, float width, bool updateVisual)
constexpr uint64_t CWheel_SetTrackWidthOffset = 0x005F1480ull; // void (CWheel*, float xOffset)
constexpr uint64_t CWheel_SetHubOffset        = 0x005F12D0ull; // void (CWheel*, float hubOffset)
constexpr uint64_t CWheel_SetCamber           = 0x005F1AB0ull; // void (CWheel*, float camberRad)
constexpr uint64_t CWheel_ResetToStock        = 0x024F1E00ull; // void (CWheel*)
constexpr uint64_t CSuspension_SetHeight      = 0x024F1DD0ull; // void (CSuspension*, float height)
constexpr uint64_t CSuspension_RecalcLimits   = 0x05211AC0ull; // void (CSuspension*)
constexpr uint64_t CSuspension_GetHeightOff   = 0x05194230ull; // float (CSuspension*)
constexpr uint64_t WheelMgr_UpdateBounds      = 0x005ED160ull; // void (CVehicleWheelManagerComponent*, const void* matOrNull)
constexpr uint64_t DrawHandler_MarkDirty      = 0x01363A20ull; // void (CVehicleDrawHandler*, uint8_t flags)
} // namespace rva

// Verified struct field offsets (GTA VI 1.0.2.1)
namespace off {
// CVehicle
constexpr size_t Veh_DrawHandler              = 0x0028; // CVehicleDrawHandler*
constexpr size_t Veh_EcsId                    = 0x009C; // uint32_t

// CVehiclePlateComponent (via GetVehiclePlateComp(ecsId))
constexpr size_t PlateComp_Text               = 0x0508; // char[8] ASCII license plate text

// CVehicleWheelManagerComponent
constexpr size_t WheelMgr_SuspensionCount     = 0x0064; // int32_t
constexpr size_t WheelMgr_Suspensions         = 0x0068; // CSuspension**
constexpr size_t WheelMgr_WheelCount          = 0x0094; // int32_t
constexpr size_t WheelMgr_Wheels              = 0x0098; // CWheel**
constexpr size_t WheelMgr_FrontTrackWidth     = 0x00E8; // float (computed)
constexpr size_t WheelMgr_Wheelbase           = 0x00EC; // float (computed)

// CWheel
constexpr size_t Wheel_StockTyreWidth         = 0x1090; // float (read-only stock)
constexpr size_t Wheel_StockVisualTyreWidth   = 0x1094; // float (read-only stock)
constexpr size_t Wheel_StockTyreRadius        = 0x1098; // float (read-only stock)
constexpr size_t Wheel_StockRimRadius         = 0x109C; // float (read-only stock)

constexpr size_t Wheel_VehiclePtr             = 0x1160; // CVehicle*
constexpr size_t Wheel_SuspensionPtr          = 0x1180; // CSuspension*
constexpr size_t Wheel_SuspTelemetryPtr       = 0x1188; // CSuspensionTelemetry* (+0x14 = compression)
constexpr size_t Wheel_FlagsLow               = 0x1190; // uint64_t
constexpr size_t Wheel_FlagsHigh              = 0x1198; // uint64_t (bit 1 = right side, bit 2 = rear axle, bit 4 = active)
constexpr size_t Wheel_DirtyByte              = 0x1199; // uint8_t (bit 3 / 0x08 = visual/physics dirty)
constexpr size_t Wheel_BoneId                 = 0x11A0; // int16_t
constexpr size_t Wheel_OppositeIndex          = 0x11B2; // int8_t

constexpr size_t Wheel_BaseTyreRadius         = 0x1284; // float
constexpr size_t Wheel_BaseRimRadius          = 0x1288; // float
constexpr size_t Wheel_BaseTyreWidth          = 0x128C; // float
constexpr size_t Wheel_TyreRadius             = 0x1290; // float (outer radius, 0.05..5.0)
constexpr size_t Wheel_RimRadius              = 0x1294; // float (rim radius, 0.04..4.99, <= 0.99*tyreRad)
constexpr size_t Wheel_TyreWidth              = 0x1298; // float (physics width)
constexpr size_t Wheel_VisualTyreWidth        = 0x129C; // float (visual width override if != 0)
constexpr size_t Wheel_CamberRad              = 0x12A8; // float (radians)
constexpr size_t Wheel_AppliedCamberRad       = 0x12B0; // float (radians)
constexpr size_t Wheel_TrackWidthOffset       = 0x12B4; // float (meters)
constexpr size_t Wheel_HubOffset              = 0x12B8; // float (meters)

// CSuspensionTelemetry (CWheel + 0x1188)
constexpr size_t SuspTelem_Load               = 0x0008; // float
constexpr size_t SuspTelem_Compression        = 0x0014; // float

// CSuspension (CWheel + 0x1180)
constexpr size_t Susp_HandlingPtr             = 0x0008; // CSuspensionHandlingData*
constexpr size_t Susp_TotalTravel             = 0x0030; // float (recomputed by RecalcLimits)
constexpr size_t Susp_ExtraLowerTravel        = 0x0038; // float (per-instance extra droop/travel)
constexpr size_t Susp_RestLength              = 0x003C; // float (recomputed by RecalcLimits)
constexpr size_t Susp_SpringRateBase          = 0x0040; // float
constexpr size_t Susp_SpringRateDelta         = 0x0044; // float (per-instance stiffness delta)
constexpr size_t Susp_HeightOffset            = 0x0048; // float (per-instance ride height, set via SetHeight)
constexpr size_t Susp_HydraulicRaise          = 0x004C; // float (per-instance air-ride / hydraulic offset)
constexpr size_t Susp_DampingScale            = 0x0074; // float (per-instance damping multiplier, 1.0 = stock)
constexpr size_t Susp_DirtyFlags              = 0x0094; // uint8_t (bit 0 = dirty)

// CSuspensionHandlingData (CSuspension + 0x08) - read-only reference
constexpr size_t SuspHdl_SpringForce          = 0x0004; // float
constexpr size_t SuspHdl_CompDamp             = 0x0008; // float
constexpr size_t SuspHdl_ReboundDamp          = 0x000C; // float
constexpr size_t SuspHdl_LowerLimit           = 0x008C; // float
constexpr size_t SuspHdl_UpperLimit           = 0x0090; // float
constexpr size_t SuspHdl_Raise                = 0x009C; // float

// CWheel flags (at CWheel + 0x1198)
constexpr uint64_t kWheelFlagRightSide        = 1ull << 1; // 0x02
constexpr uint64_t kWheelFlagRearAxle         = 1ull << 2; // 0x04
constexpr uint64_t kWheelFlagActive           = 1ull << 4; // 0x10
} // namespace off

struct GameBridge {
    uint64_t image_base = 0;
    uint64_t image_size = 0;
    bool     verified   = false;
};

// POD wheel snapshot returned by SEH-guarded inspection
struct RawWheelState {
    void*    wheel_ptr         = nullptr;
    void*    susp_ptr          = nullptr;
    int      index             = 0;
    bool     is_rear           = false;
    bool     is_right          = false;
    bool     is_active         = false;

    float    stock_tyre_radius = 0.35f;
    float    stock_rim_radius  = 0.22f;
    float    stock_tyre_width  = 0.24f;
    float    stock_vis_width   = 0.24f;

    float    tyre_radius       = 0.35f;
    float    rim_radius        = 0.22f;
    float    tyre_width        = 0.24f;
    float    vis_width         = 0.24f;
    float    track_offset      = 0.0f;
    float    hub_offset        = 0.0f;
    float    camber_rad        = 0.0f;

    float    susp_height       = 0.0f;
    float    hydraulic_raise   = 0.0f;
    float    extra_travel      = 0.0f;
    float    spring_base       = 0.0f;
    float    spring_delta      = 0.0f;
    float    damping_scale     = 1.0f;

    float    live_compression  = 0.0f;
    float    live_load         = 0.0f;
    float    susp_total_travel = 0.0f;
    float    susp_rest_length  = 0.0f;
};

struct RawWheelApply {
    float tyre_radius;
    float rim_radius;
    float tyre_width;
    float vis_width;
    float track_offset;
    float hub_offset;
    float camber_rad;

    float susp_height;
    float hydraulic_raise;
    float extra_travel;
    float spring_delta;
    float damping_scale;
};

// SEH-guarded low-level API (implemented in gta6_seh.cpp, no C++ unwind objects)
bool verify_game_prologues(uint64_t image_base, uint64_t image_size, char* err_buf, size_t err_cap) noexcept;
void* seh_resolve_vehicle(const GameBridge& g, uint64_t handle_lo, uint64_t handle_hi) noexcept;
void* seh_get_wheel_manager(const GameBridge& g, void* vehicle_ptr) noexcept;
bool  seh_read_vehicle_plate(const GameBridge& g, void* vehicle_ptr, char out_plate[9]) noexcept;
int   seh_read_wheels(const GameBridge& g, void* wheel_mgr, RawWheelState* out_wheels, int max_wheels) noexcept;
bool  seh_apply_wheel(const GameBridge& g, void* wheel_ptr, const RawWheelApply& params) noexcept;
bool  seh_reset_wheel_stock(const GameBridge& g, void* wheel_ptr, const RawWheelState& stock) noexcept;
bool  seh_refresh_vehicle(const GameBridge& g, void* vehicle_ptr, void* wheel_mgr, bool refresh_visuals) noexcept;

} // namespace vstancer::gta6
