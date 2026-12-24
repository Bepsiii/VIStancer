#include "gta6_offsets.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vstancer::gta6 {

namespace {

struct PrologueCheck {
    const char* name;
    uint64_t    rva;
    uint8_t     bytes[8];
};

static const PrologueCheck kChecks[] = {
    { "ResolveVehicleFromHandle",   rva::ResolveVehicleFromHandle,   { 0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22 } },
    { "GetWheelManagerComp",        rva::GetWheelManagerComp,        { 0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D } },
    { "GetVehiclePlateComp",        rva::GetVehiclePlateComp,        { 0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15 } },
    { "CWheel_SetTyreAndRimRadius", rva::CWheel_SetTyreAndRimRadius, { 0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xF8, 0x2E, 0xC8 } },
    { "CWheel_SetTyreWidth",        rva::CWheel_SetTyreWidth,        { 0xC5, 0xFA, 0x11, 0x89, 0x98, 0x12, 0x00, 0x00 } },
    { "CWheel_SetTrackWidthOffset", rva::CWheel_SetTrackWidthOffset, { 0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0x78 } },
    { "CWheel_SetHubOffset",        rva::CWheel_SetHubOffset,        { 0x56, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x29 } },
    { "CWheel_SetCamber",           rva::CWheel_SetCamber,           { 0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0x78 } },
    { "CSuspension_SetHeight",      rva::CSuspension_SetHeight,      { 0xC5, 0xFA, 0x11, 0x49, 0x48, 0xE9, 0xE6, 0xFC } },
    { "CSuspension_RecalcLimits",   rva::CSuspension_RecalcLimits,   { 0x56, 0x48, 0x83, 0xEC, 0x30, 0xC5, 0xF8, 0x29 } },
    { "WheelMgr_UpdateBounds",      rva::WheelMgr_UpdateBounds,      { 0x83, 0x79, 0x64, 0x00, 0x0F, 0x8E, 0x76, 0x54 } },
    { "DrawHandler_MarkDirty",      rva::DrawHandler_MarkDirty,      { 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x89 } },
};

static inline bool ptr_plausible(const void* p) noexcept {
    uintptr_t v = reinterpret_cast<uintptr_t>(p);
    return v >= 0x10000ull && v < 0x00007FFFFFFFFFFFull;
}

template <typename T>
static inline T read_at(const void* base, size_t offset) noexcept {
    return *reinterpret_cast<const T*>(reinterpret_cast<const uint8_t*>(base) + offset);
}

template <typename T>
static inline void write_at(void* base, size_t offset, T val) noexcept {
    *reinterpret_cast<T*>(reinterpret_cast<uint8_t*>(base) + offset) = val;
}

static inline float finite_or(float v, float fallback) noexcept {
    return std::isfinite(v) ? v : fallback;
}

static inline float clampf(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

using FnResolveVehicle   = void* (__fastcall*)(const uint64_t* handle);
using FnGetWheelMgr      = void* (__fastcall*)(uint32_t ecs_id);
using FnSetTyreRim       = void  (__fastcall*)(void* wheel, float tyre_rad, float rim_rad);
using FnSetTyreWidth     = void  (__fastcall*)(void* wheel, float width, uint8_t update_visual);
using FnSetWheelFloat    = void  (__fastcall*)(void* wheel, float value);
using FnSuspRecalc       = void  (__fastcall*)(void* susp);
using FnWheelMgrUpdate   = void  (__fastcall*)(void* wheel_mgr, const void* matrix_or_null);
using FnDrawMarkDirty    = void  (__fastcall*)(void* draw_handler, uint8_t flags);

} // namespace

bool verify_game_prologues(uint64_t image_base, uint64_t image_size, char* err_buf, size_t err_cap) noexcept {
    if (image_base == 0 || image_size < 0x06000000ull) {
        if (err_buf && err_cap) std::snprintf(err_buf, err_cap, "invalid target image base/size");
        return false;
    }

    __try {
        const uint8_t* base = reinterpret_cast<const uint8_t*>(image_base);
        for (size_t i = 0; i < sizeof(kChecks) / sizeof(kChecks[0]); ++i) {
            const PrologueCheck& c = kChecks[i];
            if (c.rva + 8 > image_size) {
                if (err_buf && err_cap) std::snprintf(err_buf, err_cap, "%s RVA out of image", c.name);
                return false;
            }
            const uint8_t* p = base + c.rva;
            if (std::memcmp(p, c.bytes, 8) != 0) {
                if (err_buf && err_cap) {
                    std::snprintf(err_buf, err_cap, "%s prologue mismatch (got %02X %02X %02X %02X)",
                                  c.name, p[0], p[1], p[2], p[3]);
                }
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (err_buf && err_cap) std::snprintf(err_buf, err_cap, "SEH fault verifying game prologues");
        return false;
    }
}

void* seh_resolve_vehicle(const GameBridge& g, uint64_t handle_lo, uint64_t handle_hi) noexcept {
    if (!g.verified || (handle_lo == 0 && handle_hi == 0)) return nullptr;
    __try {
        uint64_t h[2] = { handle_lo, handle_hi };
        auto fn = reinterpret_cast<FnResolveVehicle>(g.image_base + rva::ResolveVehicleFromHandle);
        void* veh = fn(h);
        return ptr_plausible(veh) ? veh : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* seh_get_wheel_manager(const GameBridge& g, void* vehicle_ptr) noexcept {
    if (!g.verified || !ptr_plausible(vehicle_ptr)) return nullptr;
    __try {
        uint32_t ecs_id = read_at<uint32_t>(vehicle_ptr, off::Veh_EcsId);
        if (ecs_id == 0) return nullptr;
        auto fn = reinterpret_cast<FnGetWheelMgr>(g.image_base + rva::GetWheelManagerComp);
        void* mgr = fn(ecs_id);
        return ptr_plausible(mgr) ? mgr : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool seh_read_vehicle_plate(const GameBridge& g, void* vehicle_ptr, char out_plate[9]) noexcept {
    if (!out_plate) return false;
    out_plate[0] = '\0';
    if (!g.verified || !ptr_plausible(vehicle_ptr)) return false;
    __try {
        uint32_t ecs_id = read_at<uint32_t>(vehicle_ptr, off::Veh_EcsId);
        if (ecs_id == 0) return false;
        auto fn = reinterpret_cast<FnGetWheelMgr>(g.image_base + rva::GetVehiclePlateComp);
        void* comp = fn(ecs_id);
        if (!ptr_plausible(comp)) return false;

        const char* raw = reinterpret_cast<const char*>(reinterpret_cast<const uint8_t*>(comp) + off::PlateComp_Text);
        int len = 0;
        for (int i = 0; i < 8; ++i) {
            unsigned char c = static_cast<unsigned char>(raw[i]);
            if (c == 0) break;
            if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
            if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_') {
                out_plate[len++] = static_cast<char>(c);
            }
        }
        out_plate[len] = '\0';
        return len > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_plate[0] = '\0';
        return false;
    }
}

int seh_read_wheels(const GameBridge& g, void* wheel_mgr, RawWheelState* out_wheels, int max_wheels) noexcept {
    if (!g.verified || !ptr_plausible(wheel_mgr) || !out_wheels || max_wheels <= 0) return 0;
    __try {
        int32_t count = read_at<int32_t>(wheel_mgr, off::WheelMgr_WheelCount);
        if (count <= 0 || count > 32) return 0;
        void** wheels = read_at<void**>(wheel_mgr, off::WheelMgr_Wheels);
        if (!ptr_plausible(wheels)) return 0;

        int written = 0;
        int limit = count < max_wheels ? count : max_wheels;
        for (int i = 0; i < limit; ++i) {
            void* w = wheels[i];
            if (!ptr_plausible(w)) continue;

            RawWheelState st{};
            st.wheel_ptr = w;
            st.index = i;

            uint64_t fhi = read_at<uint64_t>(w, off::Wheel_FlagsHigh);
            st.is_right  = (fhi & off::kWheelFlagRightSide) != 0;
            st.is_rear   = (fhi & off::kWheelFlagRearAxle) != 0;
            st.is_active = (fhi & off::kWheelFlagActive) != 0;

            st.stock_tyre_radius = finite_or(read_at<float>(w, off::Wheel_StockTyreRadius), 0.35f);
            st.stock_rim_radius  = finite_or(read_at<float>(w, off::Wheel_StockRimRadius), 0.22f);
            st.stock_tyre_width  = finite_or(read_at<float>(w, off::Wheel_StockTyreWidth), 0.24f);
            st.stock_vis_width   = finite_or(read_at<float>(w, off::Wheel_StockVisualTyreWidth), st.stock_tyre_width);

            st.tyre_radius  = finite_or(read_at<float>(w, off::Wheel_TyreRadius), st.stock_tyre_radius);
            st.rim_radius   = finite_or(read_at<float>(w, off::Wheel_RimRadius), st.stock_rim_radius);
            st.tyre_width   = finite_or(read_at<float>(w, off::Wheel_TyreWidth), st.stock_tyre_width);
            st.vis_width    = finite_or(read_at<float>(w, off::Wheel_VisualTyreWidth), st.stock_vis_width);
            if (st.vis_width <= 0.001f) st.vis_width = st.tyre_width;

            st.track_offset = finite_or(read_at<float>(w, off::Wheel_TrackWidthOffset), 0.0f);
            st.hub_offset   = finite_or(read_at<float>(w, off::Wheel_HubOffset), 0.0f);
            st.camber_rad   = finite_or(read_at<float>(w, off::Wheel_CamberRad), 0.0f);

            void* susp = read_at<void*>(w, off::Wheel_SuspensionPtr);
            if (ptr_plausible(susp)) {
                st.susp_ptr          = susp;
                st.susp_total_travel = finite_or(read_at<float>(susp, off::Susp_TotalTravel), 0.0f);
                st.extra_travel      = finite_or(read_at<float>(susp, off::Susp_ExtraLowerTravel), 0.0f);
                st.susp_rest_length  = finite_or(read_at<float>(susp, off::Susp_RestLength), 0.0f);
                st.spring_base       = finite_or(read_at<float>(susp, off::Susp_SpringRateBase), 0.0f);
                st.spring_delta      = finite_or(read_at<float>(susp, off::Susp_SpringRateDelta), 0.0f);
                st.susp_height       = finite_or(read_at<float>(susp, off::Susp_HeightOffset), 0.0f);
                st.hydraulic_raise   = finite_or(read_at<float>(susp, off::Susp_HydraulicRaise), 0.0f);
                st.damping_scale     = finite_or(read_at<float>(susp, off::Susp_DampingScale), 1.0f);
            }

            void* telem = read_at<void*>(w, off::Wheel_SuspTelemetryPtr);
            if (ptr_plausible(telem)) {
                st.live_load        = finite_or(read_at<float>(telem, off::SuspTelem_Load), 0.0f);
                st.live_compression = finite_or(read_at<float>(telem, off::SuspTelem_Compression), 0.0f);
            }

            out_wheels[written++] = st;
        }
        return written;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool seh_apply_wheel(const GameBridge& g, void* wheel_ptr, const RawWheelApply& p) noexcept {
    if (!g.verified || !ptr_plausible(wheel_ptr)) return false;
    __try {
        float tyre_rad = clampf(p.tyre_radius, 0.12f, 2.50f);
        float rim_rad  = clampf(p.rim_radius, 0.08f, tyre_rad * 0.97f);
        float tyre_w   = clampf(p.tyre_width, 0.06f, 1.20f);
        float vis_w    = clampf(p.vis_width, 0.06f, 1.20f);
        float track    = clampf(p.track_offset, -0.50f, 0.50f);
        float hub      = clampf(p.hub_offset, -0.40f, 0.40f);
        float camber   = clampf(p.camber_rad, -0.80f, 0.80f);

        auto fn_tyre_rim = reinterpret_cast<FnSetTyreRim>(g.image_base + rva::CWheel_SetTyreAndRimRadius);
        auto fn_width    = reinterpret_cast<FnSetTyreWidth>(g.image_base + rva::CWheel_SetTyreWidth);
        auto fn_track    = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CWheel_SetTrackWidthOffset);
        auto fn_hub      = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CWheel_SetHubOffset);
        auto fn_camber   = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CWheel_SetCamber);

        // Update base dimensions so mod/LOD syncs agree with live dimensions
        write_at<float>(wheel_ptr, off::Wheel_BaseTyreRadius, tyre_rad);
        write_at<float>(wheel_ptr, off::Wheel_BaseRimRadius,  rim_rad);
        write_at<float>(wheel_ptr, off::Wheel_BaseTyreWidth,  tyre_w);

        fn_tyre_rim(wheel_ptr, tyre_rad, rim_rad);
        fn_width(wheel_ptr, tyre_w, 0);
        write_at<float>(wheel_ptr, off::Wheel_VisualTyreWidth, vis_w);

        fn_track(wheel_ptr, track);
        fn_hub(wheel_ptr, hub);
        fn_camber(wheel_ptr, camber);

        uint8_t dirty = read_at<uint8_t>(wheel_ptr, off::Wheel_DirtyByte);
        write_at<uint8_t>(wheel_ptr, off::Wheel_DirtyByte, static_cast<uint8_t>(dirty | 0x08u));

        void* susp = read_at<void*>(wheel_ptr, off::Wheel_SuspensionPtr);
        if (ptr_plausible(susp)) {
            float height   = clampf(p.susp_height, -0.45f, 0.65f);
            float hydro    = clampf(p.hydraulic_raise, -0.45f, 0.65f);
            float travel   = clampf(p.extra_travel, -0.25f, 0.50f);
            float spr_d    = clampf(p.spring_delta, -8.0f, 20.0f);
            float damp_scl = clampf(p.damping_scale, 0.10f, 5.00f);

            write_at<float>(susp, off::Susp_ExtraLowerTravel, travel);
            write_at<float>(susp, off::Susp_SpringRateDelta,  spr_d);
            write_at<float>(susp, off::Susp_HydraulicRaise,   hydro);
            write_at<float>(susp, off::Susp_DampingScale,     damp_scl);

            auto fn_set_h = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CSuspension_SetHeight);
            fn_set_h(susp, height); // writes +0x48 and invokes CSuspension_RecalcLimits + dirty flag
        }

        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_enforce_suspension(
    const GameBridge& g,
    void* wheel_mgr,
    const float* target_height,
    const float* target_hydro,
    int count) noexcept
{
    if (!g.verified || !ptr_plausible(wheel_mgr) || !target_height || !target_hydro || count <= 0) {
        return false;
    }
    __try {
        int32_t wcount = read_at<int32_t>(wheel_mgr, off::WheelMgr_WheelCount);
        if (wcount <= 0 || wcount > 32) return false;
        void** wheels = read_at<void**>(wheel_mgr, off::WheelMgr_Wheels);
        if (!ptr_plausible(wheels)) return false;

        int limit = wcount < count ? wcount : count;
        bool any_changed = false;
        auto fn_set_h = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CSuspension_SetHeight);

        for (int i = 0; i < limit; ++i) {
            void* w = wheels[i];
            if (!ptr_plausible(w)) continue;
            void* susp = read_at<void*>(w, off::Wheel_SuspensionPtr);
            if (!ptr_plausible(susp)) continue;

            float want_h   = clampf(target_height[i], -0.45f, 0.65f);
            float want_hyd = clampf(target_hydro[i],  -0.45f, 0.65f);
            float cur_h    = finite_or(read_at<float>(susp, off::Susp_HeightOffset),   0.0f);
            float cur_hyd  = finite_or(read_at<float>(susp, off::Susp_HydraulicRaise), 0.0f);

            if (std::fabs(cur_h - want_h) > 0.0015f || std::fabs(cur_hyd - want_hyd) > 0.0015f) {
                write_at<float>(susp, off::Susp_HydraulicRaise, want_hyd);
                fn_set_h(susp, want_h); // writes +0x48 and runs CSuspension_RecalcLimits + dirty flag
                any_changed = true;
            }
        }

        if (any_changed) {
            auto fn_upd = reinterpret_cast<FnWheelMgrUpdate>(g.image_base + rva::WheelMgr_UpdateBounds);
            fn_upd(wheel_mgr, nullptr);
        }
        return any_changed;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_reset_wheel_stock(const GameBridge& g, void* wheel_ptr, const RawWheelState& stock) noexcept {
    RawWheelApply p{};
    p.tyre_radius     = stock.stock_tyre_radius > 0.05f ? stock.stock_tyre_radius : stock.tyre_radius;
    p.rim_radius      = stock.stock_rim_radius  > 0.04f ? stock.stock_rim_radius  : stock.rim_radius;
    p.tyre_width      = stock.stock_tyre_width  > 0.05f ? stock.stock_tyre_width  : stock.tyre_width;
    p.vis_width       = stock.stock_vis_width   > 0.05f ? stock.stock_vis_width   : p.tyre_width;
    p.track_offset    = stock.track_offset;
    p.hub_offset      = stock.hub_offset;
    p.camber_rad      = stock.camber_rad;
    p.susp_height     = stock.susp_height;
    p.hydraulic_raise = stock.hydraulic_raise;
    p.extra_travel    = stock.extra_travel;
    p.spring_delta    = stock.spring_delta;
    p.damping_scale   = stock.damping_scale;
    return seh_apply_wheel(g, wheel_ptr, p);
}

bool seh_refresh_vehicle(const GameBridge& g, void* vehicle_ptr, void* wheel_mgr, bool refresh_visuals) noexcept {
    if (!g.verified || !ptr_plausible(vehicle_ptr) || !ptr_plausible(wheel_mgr)) return false;
    __try {
        auto fn_upd = reinterpret_cast<FnWheelMgrUpdate>(g.image_base + rva::WheelMgr_UpdateBounds);
        fn_upd(wheel_mgr, nullptr);

        if (refresh_visuals) {
            void* draw_handler = read_at<void*>(vehicle_ptr, off::Veh_DrawHandler);
            if (ptr_plausible(draw_handler)) {
                auto fn_dirty = reinterpret_cast<FnDrawMarkDirty>(g.image_base + rva::DrawHandler_MarkDirty);
                fn_dirty(draw_handler, 0x40u);
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace vstancer::gta6
