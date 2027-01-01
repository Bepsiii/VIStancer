#pragma once

#include <cstddef>
#include <cstdint>

namespace vstancer::gta6 {

// Verified RVAs relative to target image base (VISE profile 1.0.2.1)
namespace rva {
constexpr uint64_t ResolveVehicleFromHandle   = 0x00D35050ull; // CVehicle* (const uint64_t handle[2])
constexpr uint64_t GetWheelManagerComp        = 0x0515D910ull; // CVehicleWheelManagerComponent* (uint32_t ecsId)
constexpr uint64_t GetVehiclePlateComp        = 0x04E681D0ull; // CVehiclePlateComponent* (uint32_t ecsId)
constexpr uint64_t GetVehiclePhysicsComp      = 0x0066F0D0ull; // CVehiclePhysicsComp* (uint32_t ecsId)
constexpr uint64_t GetVehicleFragComp         = 0x04E25990ull; // CVehicleFragComp* (uint32_t ecsId) -> +0x18 = fragInst*
constexpr uint64_t FragInst_GetBoundIdx       = 0x00554AF0ull; // uint16_t (fragInst*, uint16_t childIdx)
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
constexpr uint64_t WheelMgr_RecalcTrackBase   = 0x005ED190ull; // void (CVehicleWheelManagerComponent*)
constexpr uint64_t MarkPhysicsBoundsDirty     = 0x0586CE60ull; // void (phCollider/Bounds*)
constexpr uint64_t DrawHandler_MarkDirty      = 0x01363A20ull; // void (CVehicleDrawHandler*, uint8_t flags)
constexpr uint64_t FindAttachmentsByHash      = 0x014BD7C0ull; // void (CVehicleDrawHandler*, uint32_t boneHash, AttList* out)
} // namespace rva

// Verified struct field offsets (GTA VI 1.0.2.1)
namespace off {
// CVehicle
constexpr size_t Veh_DrawHandler              = 0x0028; // CVehicleDrawHandler*
constexpr size_t Veh_EcsId                    = 0x009C; // uint32_t

// CVehiclePlateComponent (via GetVehiclePlateComp(ecsId))
constexpr size_t PlateComp_Text               = 0x0508; // char[8] ASCII license plate text

// CVehicleWheelManagerComponent
constexpr size_t WheelMgr_Flags               = 0x0010; // uint32_t (bit 8 / 0x100 = rebuild wheel phBoundDiscs on physics thread!)
constexpr size_t WheelMgr_SuspensionCount     = 0x0064; // int32_t
constexpr size_t WheelMgr_Suspensions         = 0x0068; // CSuspension**
constexpr size_t WheelMgr_WheelCount          = 0x0094; // int32_t
constexpr size_t WheelMgr_Wheels              = 0x0098; // CWheel**
constexpr size_t WheelMgr_PhysicsCache        = 0x00C0; // void* (vfunc[2] rebuilds wheel physics cache)
constexpr size_t WheelMgr_FrontTrackWidth     = 0x00E8; // float (computed)
constexpr size_t WheelMgr_Wheelbase           = 0x00EC; // float (computed)

// CVehiclePhysicsComp (via GetVehiclePhysicsComp(ecsId))
constexpr size_t VehPhysComp_Collider         = 0x01D8; // void* (passed to MarkPhysicsBoundsDirty)

// CVehicleDrawHandler (CVehicle + 0x28)
constexpr size_t DrawHandler_MeshRimRadius    = 0x0184; // float (mesh rim radius used by RebuildWheelVisual)
constexpr size_t DrawHandler_VisScaleCount    = 0x01FC; // uint32_t (wheel visual scale count)
constexpr size_t DrawHandler_VisScaleArray    = 0x0200; // float* (per-wheel visual rim scale array)

// CVehicleDrawHandler attachment node (returned by FindAttachmentsByHash)
constexpr size_t DrawAtt_BoneHash             = 0x0000; // uint32_t (JOAAT bone hash, e.g. brakedisc_lf / caliper_lf)
constexpr size_t DrawAtt_ScaleVec             = 0x0020; // float[4] (vec4 scale: X=thickness, Y/Z=diameter, W=pad)

// CWheel
constexpr size_t Wheel_SuspLen                = 0x0084; // float (live compressed suspension length)
constexpr size_t Wheel_TyreSquash             = 0x0088; // float (live tyre squash distance)
constexpr size_t Wheel_SquashLimit            = 0x0AC8; // float (max tyre squash limit)
constexpr size_t Wheel_StockTyreWidth         = 0x1090; // float (read-only stock)
constexpr size_t Wheel_StockVisualTyreWidth   = 0x1094; // float (read-only stock)
constexpr size_t Wheel_StockTyreRadius        = 0x1098; // float (read-only stock)
constexpr size_t Wheel_StockRimRadius         = 0x109C; // float (read-only stock)

constexpr size_t Wheel_VehiclePtr             = 0x1160; // CVehicle*
constexpr size_t Wheel_DriveHandlingPtr       = 0x1170; // DriveHandlingData* (cached from CVehicleECS_C17)
constexpr size_t Wheel_SuspensionPtr          = 0x1180; // CSuspension*
constexpr size_t Wheel_SuspTelemetryPtr       = 0x1188; // CSuspensionTelemetry* (+0x14 = compression)
constexpr size_t Wheel_FlagsLow               = 0x1190; // uint64_t
constexpr size_t Wheel_FlagsHigh              = 0x1198; // uint64_t (bit 1 = right side, bit 2 = rear axle, bit 4 = active)
constexpr size_t Wheel_DirtyByte              = 0x1199; // uint8_t (bit 3 / 0x08 = visual/physics dirty)
constexpr size_t Wheel_BoneId                 = 0x11A0; // int16_t
constexpr size_t Wheel_FragChildIdx           = 0x11AE; // uint16_t (passed to FragInst_GetBoundIdx)
constexpr size_t Wheel_OppositeIndex          = 0x11B2; // int8_t

constexpr size_t Wheel_BaseTyreRadius         = 0x1284; // float
constexpr size_t Wheel_BaseRimRadius          = 0x1288; // float
constexpr size_t Wheel_BaseTyreWidth          = 0x128C; // float
constexpr size_t Wheel_TyreRadius             = 0x1290; // float (outer radius, 0.05..5.0)
constexpr size_t Wheel_RimRadius              = 0x1294; // float (rim radius, 0.04..4.99, <= 0.99*tyreRad)
constexpr size_t Wheel_TyreWidth              = 0x1298; // float (physics width)
constexpr size_t Wheel_VisualTyreWidth        = 0x129C; // float (visual width override if != 0)
constexpr size_t Wheel_BrakeDiscScale         = 0x12A4; // float (brake disc/caliper scale multiplier read by UpdateBrakeDiscAndCaliperScales)
constexpr size_t Wheel_CamberRad              = 0x12A8; // float (radians)
constexpr size_t Wheel_AppliedCamberRad       = 0x12B0; // float (radians)
constexpr size_t Wheel_TrackWidthOffset       = 0x12B4; // float (meters)
constexpr size_t Wheel_HubOffset              = 0x12B8; // float (meters)
constexpr size_t Wheel_DeflationHealth        = 0x12D0; // float (1.0 = inflated, 0.0 = flat)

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

// DriveHandlingData (CWheel + 0x1170) - verified via 0x144FE3766 & 0x140EFA0B4
constexpr size_t DriveHdl_SteeringLock        = 0x0008; // float (fSteeringLock in radians)
constexpr size_t DriveHdl_SteeringLockInv     = 0x000C; // float (cached 1.0f / fSteeringLock)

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
    float    brake_disc_scale  = 1.0f;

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

    float    mesh_rim_radius   = 0.0f;
    float    vis_rim_scale     = 0.0f;
    float    susp_len          = 0.0f;
    float    tyre_squash       = 0.0f;
    float    squash_limit      = 0.0f;
    float    deflation_health  = 1.0f;
    uint32_t wheel_mgr_flags   = 0;
    uint64_t frag_cache_ptr    = 0;
    uint8_t  bound_type        = 0;
    float    bound_radius      = 0.0f;
    float    bound_margin      = 0.0f;
};

struct RawWheelApply {
    bool  apply_wheel_dims;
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

// Baseline scales for all 10 GTA VI wheel brake positions (lf, rf, lr, rr, lm1..rm3)
struct RawBrakeBaseline {
    bool  valid             = false;
    int   disc_count        = 0;
    int   caliper_count     = 0;
    bool  has_disc[10]{};
    bool  has_caliper[10]{};
    float disc_scale[10][4]{};
    float caliper_scale[10][4]{};
};

// SEH-guarded low-level API (implemented in gta6_seh.cpp, no C++ unwind objects)
bool verify_game_prologues(uint64_t image_base, uint64_t image_size, char* err_buf, size_t err_cap) noexcept;
void* seh_resolve_vehicle(const GameBridge& g, uint64_t handle_lo, uint64_t handle_hi) noexcept;
void* seh_get_wheel_manager(const GameBridge& g, void* vehicle_ptr) noexcept;
bool  seh_read_vehicle_plate(const GameBridge& g, void* vehicle_ptr, char out_plate[9]) noexcept;
int   seh_read_wheels(const GameBridge& g, void* wheel_mgr, RawWheelState* out_wheels, int max_wheels) noexcept;
void  seh_read_draw_handler_scales(const GameBridge& g, void* vehicle_ptr, void* wheel_mgr, RawWheelState* wheels, int count) noexcept;
bool  seh_read_brake_baseline(const GameBridge& g, void* vehicle_ptr, RawBrakeBaseline& out_base) noexcept;
bool  seh_apply_brake_scales(
    const GameBridge& g,
    void* vehicle_ptr,
    void* wheel_mgr,
    const RawBrakeBaseline& base,
    bool enabled,
    float front_disc_scale,
    float rear_disc_scale,
    float front_caliper_scale,
    float rear_caliper_scale,
    const RawWheelState* stock_wheels,
    int stock_count) noexcept;
bool  seh_apply_wheel(const GameBridge& g, void* wheel_ptr, const RawWheelApply& params) noexcept;
bool  seh_enforce_suspension(const GameBridge& g, void* wheel_mgr, const float* target_height, const float* target_hydro, int count) noexcept;
bool  seh_read_steering_lock(const GameBridge& g, void* wheel_mgr, void** out_drive_hdl, float* out_lock_rad) noexcept;
bool  seh_write_steering_lock(const GameBridge& g, void* drive_hdl, float new_lock_rad) noexcept;
bool  seh_reset_wheel_stock(const GameBridge& g, void* wheel_ptr, const RawWheelState& stock, bool reset_wheel_dims) noexcept;
bool  seh_refresh_vehicle(const GameBridge& g, void* vehicle_ptr, void* wheel_mgr, bool refresh_visuals, bool wheel_dims_changed) noexcept;

} // namespace vstancer::gta6
