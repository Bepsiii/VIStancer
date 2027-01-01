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
    { "GetVehiclePhysicsComp",      rva::GetVehiclePhysicsComp,      { 0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D } },
    { "GetVehicleFragComp",         rva::GetVehicleFragComp,         { 0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15 } },
    { "FragInst_GetBoundIdx",       rva::FragInst_GetBoundIdx,       { 0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE } },
    { "CWheel_SetTyreAndRimRadius", rva::CWheel_SetTyreAndRimRadius, { 0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xF8, 0x2E, 0xC8 } },
    { "CWheel_SetTyreWidth",        rva::CWheel_SetTyreWidth,        { 0xC5, 0xFA, 0x11, 0x89, 0x98, 0x12, 0x00, 0x00 } },
    { "CWheel_SetTrackWidthOffset", rva::CWheel_SetTrackWidthOffset, { 0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0x78 } },
    { "CWheel_SetHubOffset",        rva::CWheel_SetHubOffset,        { 0x56, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x29 } },
    { "CWheel_SetCamber",           rva::CWheel_SetCamber,           { 0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0x78 } },
    { "CSuspension_SetHeight",      rva::CSuspension_SetHeight,      { 0xC5, 0xFA, 0x11, 0x49, 0x48, 0xE9, 0xE6, 0xFC } },
    { "CSuspension_RecalcLimits",   rva::CSuspension_RecalcLimits,   { 0x56, 0x48, 0x83, 0xEC, 0x30, 0xC5, 0xF8, 0x29 } },
    { "WheelMgr_UpdateBounds",      rva::WheelMgr_UpdateBounds,      { 0x83, 0x79, 0x64, 0x00, 0x0F, 0x8E, 0x76, 0x54 } },
    { "WheelMgr_RecalcTrackBase",   rva::WheelMgr_RecalcTrackBase,   { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54 } },
    { "MarkPhysicsBoundsDirty",     rva::MarkPhysicsBoundsDirty,     { 0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xC9 } },
    { "DrawHandler_MarkDirty",      rva::DrawHandler_MarkDirty,      { 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x89 } },
    { "FindAttachmentsByHash",      rva::FindAttachmentsByHash,      { 0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48 } },
};

// Binary-verified GTA VI 1.0.2.1 brake disc & caliper bone hashes (from 0x145B64030..0x145B64291)
struct BrakeSlotHashes {
    uint32_t disc_hash;
    uint32_t caliper_hash;
    bool     is_rear;
};

static const BrakeSlotHashes kBrakeSlots[10] = {
    { 0x27A43B6Eu, 0x5E3725D4u, false }, // lf
    { 0x72A66051u, 0x7DE64C7Eu, false }, // rf
    { 0x5BC0A3A6u, 0x6271AE61u, true  }, // lr
    { 0x2FBA5A7Au, 0xC1505321u, true  }, // rr
    { 0x11C3334Cu, 0x658E2A03u, true  }, // lm1
    { 0x69E3EA27u, 0xCD746189u, true  }, // rm1
    { 0xFF7E0EC2u, 0x77CECE84u, true  }, // lm2
    { 0x602CD6B9u, 0x95AF7200u, true  }, // rm2
    { 0x32E87596u, 0x0CAD783Bu, true  }, // lm3
    { 0xE300DC5Fu, 0x87F5D68Du, true  }, // rm3
};

struct DrawAttList {
    uint32_t capacity;
    uint32_t count;
    void*    items[16];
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
using FnVoidPtr          = void  (__fastcall*)(void* obj);
using FnDrawMarkDirty    = void  (__fastcall*)(void* draw_handler, uint8_t flags);
using FnGetBoundIdx      = uint16_t (__fastcall*)(void* frag_inst, uint16_t child_idx);
using FnFindAttachments  = void  (__fastcall*)(void* draw_handler, uint32_t bone_hash, DrawAttList* out_list);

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
            float bds = finite_or(read_at<float>(w, off::Wheel_BrakeDiscScale), 1.0f);
            st.brake_disc_scale = (bds > 0.05f && bds < 5.0f) ? bds : 1.0f;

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

            st.susp_len         = finite_or(read_at<float>(w, off::Wheel_SuspLen), 0.0f);
            st.tyre_squash      = finite_or(read_at<float>(w, off::Wheel_TyreSquash), 0.0f);
            st.squash_limit     = finite_or(read_at<float>(w, off::Wheel_SquashLimit), 0.0f);
            st.deflation_health = finite_or(read_at<float>(w, off::Wheel_DeflationHealth), 1.0f);

            out_wheels[written++] = st;
        }
        return written;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void seh_read_draw_handler_scales(const GameBridge& g, void* vehicle_ptr, void* wheel_mgr, RawWheelState* wheels, int count) noexcept {
    if (!g.verified || !ptr_plausible(vehicle_ptr) || !wheels || count <= 0) return;
    __try {
        uint32_t wm_flags = ptr_plausible(wheel_mgr) ? read_at<uint32_t>(wheel_mgr, off::WheelMgr_Flags) : 0u;
        uint64_t frag_cache = 0;
        void* frag_inst = nullptr;
        void* bound_comp = nullptr;

        uint32_t ecs_id = read_at<uint32_t>(vehicle_ptr, off::Veh_EcsId);
        if (ecs_id != 0) {
            auto fn_get_frag = reinterpret_cast<FnGetWheelMgr>(g.image_base + rva::GetVehicleFragComp);
            void* frag_comp = fn_get_frag(ecs_id);
            if (ptr_plausible(frag_comp)) {
                frag_inst = read_at<void*>(frag_comp, 0x18);
                if (ptr_plausible(frag_inst)) {
                    void* cache = read_at<void*>(frag_inst, 0x170);
                    frag_cache = reinterpret_cast<uint64_t>(cache);
                    void* arch = read_at<void*>(frag_inst, 0x08);
                    if (ptr_plausible(arch)) {
                        void* b = read_at<void*>(arch, 0x20);
                        if (ptr_plausible(b)) bound_comp = b;
                    }
                }
            }
        }

        auto fn_bidx = reinterpret_cast<FnGetBoundIdx>(g.image_base + rva::FragInst_GetBoundIdx);
        for (int i = 0; i < count; ++i) {
            wheels[i].wheel_mgr_flags = wm_flags;
            wheels[i].frag_cache_ptr  = frag_cache;
            if (frag_inst && bound_comp && ptr_plausible(wheels[i].wheel_ptr)) {
                uint16_t child = read_at<uint16_t>(wheels[i].wheel_ptr, off::Wheel_FragChildIdx);
                uint16_t bidx  = fn_bidx(frag_inst, child);
                if (bidx != 0xFFFFu && bidx < 128u) {
                    void** bounds = read_at<void**>(bound_comp, 0x70);
                    if (ptr_plausible(bounds) && ptr_plausible(bounds[bidx])) {
                        void* wb = bounds[bidx];
                        wheels[i].bound_type   = read_at<uint8_t>(wb, 0x10);
                        wheels[i].bound_radius = finite_or(read_at<float>(wb, 0x14), 0.0f);
                        wheels[i].bound_margin = finite_or(read_at<float>(wb, 0x2C), 0.0f);
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool seh_apply_wheel(const GameBridge& g, void* wheel_ptr, const RawWheelApply& p) noexcept {
    if (!g.verified || !ptr_plausible(wheel_ptr)) return false;
    __try {
        float track    = clampf(p.track_offset, -0.50f, 0.50f);
        float hub      = clampf(p.hub_offset, -0.40f, 0.40f);
        float camber   = clampf(p.camber_rad, -0.80f, 0.80f);

        auto fn_track  = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CWheel_SetTrackWidthOffset);
        auto fn_hub    = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CWheel_SetHubOffset);
        auto fn_camber = reinterpret_cast<FnSetWheelFloat>(g.image_base + rva::CWheel_SetCamber);

        // Only mutate wheel/rim/width dimensions & dirty flag when the user actually changed them.
        // Calling SetTyreAndRimRadius / Wheel_DirtyByte on stock (1.0x) wheels triggers RebuildAllWheels(r8b=0),
        // which skips GTA VI's aftermarket mod-wheel scale override (0x140EEB840) and shrinks 22" rims down to ~15"!
        if (p.apply_wheel_dims) {
            float tyre_rad = clampf(p.tyre_radius, 0.12f, 2.50f);
            float rim_rad  = clampf(p.rim_radius, 0.08f, tyre_rad * 0.97f);
            float tyre_w   = clampf(p.tyre_width, 0.06f, 1.20f);
            float vis_w    = clampf(p.vis_width, 0.06f, 1.20f);

            auto fn_tyre_rim = reinterpret_cast<FnSetTyreRim>(g.image_base + rva::CWheel_SetTyreAndRimRadius);
            auto fn_width    = reinterpret_cast<FnSetTyreWidth>(g.image_base + rva::CWheel_SetTyreWidth);

            write_at<float>(wheel_ptr, off::Wheel_BaseTyreRadius, tyre_rad);
            write_at<float>(wheel_ptr, off::Wheel_BaseRimRadius,  rim_rad);
            write_at<float>(wheel_ptr, off::Wheel_BaseTyreWidth,  tyre_w);

            fn_tyre_rim(wheel_ptr, tyre_rad, rim_rad);
            fn_width(wheel_ptr, tyre_w, 1);
            write_at<float>(wheel_ptr, off::Wheel_VisualTyreWidth, vis_w);

            uint8_t dirty = read_at<uint8_t>(wheel_ptr, off::Wheel_DirtyByte);
            write_at<uint8_t>(wheel_ptr, off::Wheel_DirtyByte, static_cast<uint8_t>(dirty | 0x08u));
        }

        fn_track(wheel_ptr, track);
        fn_hub(wheel_ptr, hub);
        fn_camber(wheel_ptr, camber);

        void* susp = read_at<void*>(wheel_ptr, off::Wheel_SuspensionPtr);
        if (ptr_plausible(susp)) {
            float height   = clampf(p.susp_height, -0.45f, 0.65f);
            float hydro    = clampf(p.hydraulic_raise, -0.45f, 0.65f);
            float travel   = clampf(p.extra_travel, -0.25f, 0.50f);
            float spr_base = finite_or(read_at<float>(susp, off::Susp_SpringRateBase), 2.0f);
            float spr_d    = clampf(p.spring_delta, -8.0f, 20.0f);
            // Prevent negative stiffness delta from collapsing the spring below stable support
            if (spr_base > 0.1f) {
                float min_eff = (spr_base * 0.35f > 0.40f) ? (spr_base * 0.35f) : 0.40f;
                if (spr_base + spr_d < min_eff) {
                    spr_d = min_eff - spr_base;
                }
            }
            float damp_scl = clampf(p.damping_scale, 0.25f, 4.00f);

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

bool seh_read_brake_baseline(const GameBridge& g, void* vehicle_ptr, RawBrakeBaseline& out_base) noexcept {
    out_base = RawBrakeBaseline{};
    if (!g.verified || !ptr_plausible(vehicle_ptr)) return false;
    __try {
        void* draw_handler = read_at<void*>(vehicle_ptr, off::Veh_DrawHandler);
        if (!ptr_plausible(draw_handler)) return false;

        auto fn_find = reinterpret_cast<FnFindAttachments>(g.image_base + rva::FindAttachmentsByHash);
        for (int s = 0; s < 10; ++s) {
            DrawAttList dlist{};
            dlist.capacity = 16;
            dlist.count    = 0;
            fn_find(draw_handler, kBrakeSlots[s].disc_hash, &dlist);
            if (dlist.count > 0 && dlist.count <= 16 && ptr_plausible(dlist.items[0])) {
                const float* sv = reinterpret_cast<const float*>(
                    reinterpret_cast<const uint8_t*>(dlist.items[0]) + off::DrawAtt_ScaleVec);
                if (std::isfinite(sv[0]) && std::isfinite(sv[1]) && std::isfinite(sv[2]) &&
                    sv[1] > 0.01f && sv[1] < 20.0f && sv[2] > 0.01f && sv[2] < 20.0f) {
                    out_base.has_disc[s] = true;
                    out_base.disc_scale[s][0] = sv[0];
                    out_base.disc_scale[s][1] = sv[1];
                    out_base.disc_scale[s][2] = sv[2];
                    out_base.disc_scale[s][3] = std::isfinite(sv[3]) ? sv[3] : sv[0];
                    ++out_base.disc_count;
                }
            }

            DrawAttList clist{};
            clist.capacity = 16;
            clist.count    = 0;
            fn_find(draw_handler, kBrakeSlots[s].caliper_hash, &clist);
            if (clist.count > 0 && clist.count <= 16 && ptr_plausible(clist.items[0])) {
                const float* sv = reinterpret_cast<const float*>(
                    reinterpret_cast<const uint8_t*>(clist.items[0]) + off::DrawAtt_ScaleVec);
                if (std::isfinite(sv[0]) && std::isfinite(sv[1]) && std::isfinite(sv[2]) &&
                    sv[1] > 0.01f && sv[1] < 20.0f && sv[2] > 0.01f && sv[2] < 20.0f) {
                    out_base.has_caliper[s] = true;
                    out_base.caliper_scale[s][0] = sv[0];
                    out_base.caliper_scale[s][1] = sv[1];
                    out_base.caliper_scale[s][2] = sv[2];
                    out_base.caliper_scale[s][3] = std::isfinite(sv[3]) ? sv[3] : 1.0f;
                    ++out_base.caliper_count;
                }
            }
        }
        out_base.valid = (out_base.disc_count > 0 || out_base.caliper_count > 0);
        return out_base.valid;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out_base = RawBrakeBaseline{};
        return false;
    }
}

bool seh_apply_brake_scales(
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
    int stock_count) noexcept
{
    if (!g.verified || !ptr_plausible(vehicle_ptr)) return false;
    __try {
        float fd = enabled ? clampf(front_disc_scale,    0.50f, 2.20f) : 1.0f;
        float rd = enabled ? clampf(rear_disc_scale,     0.50f, 2.20f) : 1.0f;
        float fc = enabled ? clampf(front_caliper_scale, 0.50f, 2.20f) : 1.0f;
        float rc = enabled ? clampf(rear_caliper_scale,  0.50f, 2.20f) : 1.0f;

        // 1. Update CWheel + 0x12A4 (read by GTA VI's UpdateBrakeDiscAndCaliperScales on wheel rebuilds)
        if (ptr_plausible(wheel_mgr)) {
            int32_t wcount = read_at<int32_t>(wheel_mgr, off::WheelMgr_WheelCount);
            void** wheels  = (wcount > 0 && wcount <= 32) ? read_at<void**>(wheel_mgr, off::WheelMgr_Wheels) : nullptr;
            if (ptr_plausible(wheels)) {
                for (int i = 0; i < wcount; ++i) {
                    void* w = wheels[i];
                    if (!ptr_plausible(w)) continue;
                    uint64_t fhi = read_at<uint64_t>(w, off::Wheel_FlagsHigh);
                    bool is_rear = (fhi & off::kWheelFlagRearAxle) != 0;
                    float stock_bds = (stock_wheels && i < stock_count && stock_wheels[i].brake_disc_scale > 0.05f)
                        ? stock_wheels[i].brake_disc_scale : 1.0f;
                    write_at<float>(w, off::Wheel_BrakeDiscScale, stock_bds * (is_rear ? rd : fd));
                }
            }
        }

        // 2. Write exact live 3D scale vectors directly to brakedisc_* and caliper_* draw attachments
        void* draw_handler = read_at<void*>(vehicle_ptr, off::Veh_DrawHandler);
        if (!ptr_plausible(draw_handler) || !base.valid) return false;

        auto fn_find = reinterpret_cast<FnFindAttachments>(g.image_base + rva::FindAttachmentsByHash);
        bool any_written = false;

        for (int s = 0; s < 10; ++s) {
            const float ds = kBrakeSlots[s].is_rear ? rd : fd;
            const float cs = kBrakeSlots[s].is_rear ? rc : fc;

            if (base.has_disc[s]) {
                DrawAttList dlist{};
                dlist.capacity = 16;
                dlist.count    = 0;
                fn_find(draw_handler, kBrakeSlots[s].disc_hash, &dlist);
                uint32_t lim = dlist.count <= 16 ? dlist.count : 16;
                for (uint32_t j = 0; j < lim; ++j) {
                    void* att = dlist.items[j];
                    if (!ptr_plausible(att)) continue;
                    float* sv = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(att) + off::DrawAtt_ScaleVec);
                    // Scale Y & Z (rotor diameter) directly; scale X (axial thickness) gently so rotors stay realistic
                    float tx = enabled ? (1.0f + (ds - 1.0f) * 0.35f) : 1.0f;
                    float nx = base.disc_scale[s][0] * tx;
                    float ny = base.disc_scale[s][1] * ds;
                    float nz = base.disc_scale[s][2] * ds;
                    float nw = base.disc_scale[s][3] * tx;
                    if (std::fabs(sv[0] - nx) > 0.0005f || std::fabs(sv[1] - ny) > 0.0005f ||
                        std::fabs(sv[2] - nz) > 0.0005f) {
                        sv[0] = nx;
                        sv[1] = ny;
                        sv[2] = nz;
                        sv[3] = nw;
                        any_written = true;
                    }
                }
            }

            if (base.has_caliper[s]) {
                DrawAttList clist{};
                clist.capacity = 16;
                clist.count    = 0;
                fn_find(draw_handler, kBrakeSlots[s].caliper_hash, &clist);
                uint32_t lim = clist.count <= 16 ? clist.count : 16;
                for (uint32_t j = 0; j < lim; ++j) {
                    void* att = clist.items[j];
                    if (!ptr_plausible(att)) continue;
                    float* sv = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(att) + off::DrawAtt_ScaleVec);
                    // Calipers share the wheel-center origin, so Y/Z scales both caliper size & radial offset
                    float tx = enabled ? (1.0f + (cs - 1.0f) * 0.35f) : 1.0f;
                    float nx = base.caliper_scale[s][0] * tx;
                    float ny = base.caliper_scale[s][1] * cs;
                    float nz = base.caliper_scale[s][2] * cs;
                    float nw = base.caliper_scale[s][3];
                    if (std::fabs(sv[0] - nx) > 0.0005f || std::fabs(sv[1] - ny) > 0.0005f ||
                        std::fabs(sv[2] - nz) > 0.0005f) {
                        sv[0] = nx;
                        sv[1] = ny;
                        sv[2] = nz;
                        sv[3] = nw;
                        any_written = true;
                    }
                }
            }
        }
        return any_written;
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

bool seh_read_steering_lock(const GameBridge& g, void* wheel_mgr, void** out_drive_hdl, float* out_lock_rad) noexcept {
    if (out_drive_hdl) *out_drive_hdl = nullptr;
    if (out_lock_rad)  *out_lock_rad  = 0.0f;
    if (!g.verified || !ptr_plausible(wheel_mgr)) return false;
    __try {
        int32_t wcount = read_at<int32_t>(wheel_mgr, off::WheelMgr_WheelCount);
        if (wcount <= 0 || wcount > 32) return false;
        void** wheels = read_at<void**>(wheel_mgr, off::WheelMgr_Wheels);
        if (!ptr_plausible(wheels)) return false;

        for (int i = 0; i < wcount; ++i) {
            void* w = wheels[i];
            if (!ptr_plausible(w)) continue;
            void* dh = read_at<void*>(w, off::Wheel_DriveHandlingPtr);
            if (!ptr_plausible(dh)) continue;
            float lock = read_at<float>(dh, off::DriveHdl_SteeringLock);
            float inv  = read_at<float>(dh, off::DriveHdl_SteeringLockInv);
            if (std::isfinite(lock) && lock > 0.08f && lock < 1.50f &&
                std::isfinite(inv)  && inv  > 0.50f && inv  < 15.0f &&
                std::fabs(lock * inv - 1.0f) < 0.05f) {
                if (out_drive_hdl) *out_drive_hdl = dh;
                if (out_lock_rad)  *out_lock_rad  = lock;
                return true;
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_write_steering_lock(const GameBridge& g, void* drive_hdl, float new_lock_rad) noexcept {
    if (!g.verified || !ptr_plausible(drive_hdl) || !std::isfinite(new_lock_rad)) return false;
    __try {
        float cur_lock = read_at<float>(drive_hdl, off::DriveHdl_SteeringLock);
        float cur_inv  = read_at<float>(drive_hdl, off::DriveHdl_SteeringLockInv);
        if (!std::isfinite(cur_lock) || !std::isfinite(cur_inv) ||
            cur_lock <= 0.08f || cur_lock >= 1.50f ||
            std::fabs(cur_lock * cur_inv - 1.0f) >= 0.05f) {
            return false;
        }
        // Clamp to 12 deg .. 75 deg (radians) so steering ratio math stays finite & drivable
        float clamped = clampf(new_lock_rad, 0.20943951f, 1.30899694f);
        if (std::fabs(cur_lock - clamped) < 0.0005f) return true;
        write_at<float>(drive_hdl, off::DriveHdl_SteeringLock,    clamped);
        write_at<float>(drive_hdl, off::DriveHdl_SteeringLockInv, 1.0f / clamped);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_reset_wheel_stock(const GameBridge& g, void* wheel_ptr, const RawWheelState& stock, bool reset_wheel_dims) noexcept {
    RawWheelApply p{};
    p.apply_wheel_dims = reset_wheel_dims;
    // Restore the vehicle's equipped baseline (preserves custom/22" aftermarket rims!)
    p.tyre_radius     = stock.tyre_radius > 0.05f ? stock.tyre_radius : stock.stock_tyre_radius;
    p.rim_radius      = stock.rim_radius  > 0.04f ? stock.rim_radius  : stock.stock_rim_radius;
    p.tyre_width      = stock.tyre_width  > 0.05f ? stock.tyre_width  : stock.stock_tyre_width;
    p.vis_width       = stock.vis_width   > 0.05f ? stock.vis_width   : p.tyre_width;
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

bool seh_refresh_vehicle(const GameBridge& g, void* vehicle_ptr, void* wheel_mgr, bool refresh_visuals, bool wheel_dims_changed) noexcept {
    if (!g.verified || !ptr_plausible(vehicle_ptr) || !ptr_plausible(wheel_mgr)) return false;
    __try {
        auto fn_upd = reinterpret_cast<FnWheelMgrUpdate>(g.image_base + rva::WheelMgr_UpdateBounds);
        fn_upd(wheel_mgr, nullptr);

        auto fn_recalc = reinterpret_cast<FnVoidPtr>(g.image_base + rva::WheelMgr_RecalcTrackBase);
        fn_recalc(wheel_mgr);

        if (refresh_visuals && wheel_dims_changed) {
            // Schedule GTA VI's own physics-thread wheel phBoundDisc rebuild (0x143CF43F0 -> 0x143CF3D00 ->
            // 0x1405ED890 -> 0x143CF3D90 ResizeWheelDiscBound) by setting bit 8 (0x100) on WheelMgr+0x10!
            // That clones & resizes every wheel's phBoundDisc to match CWheel->TyreRadius & TyreWidth safely
            // on the physics thread on the very next tick!
            uint32_t wm_flags = read_at<uint32_t>(wheel_mgr, off::WheelMgr_Flags);
            write_at<uint32_t>(wheel_mgr, off::WheelMgr_Flags, (wm_flags & ~0x800u) | 0x100u);

            // Rebuild vehicle physics wheel collider bounds (matches GTA VI's own wheel-resize path at 0x1458E5246)
            uint32_t ecs_id = read_at<uint32_t>(vehicle_ptr, off::Veh_EcsId);
            if (ecs_id != 0) {
                auto fn_get_phys = reinterpret_cast<FnGetWheelMgr>(g.image_base + rva::GetVehiclePhysicsComp);
                void* phys_comp = fn_get_phys(ecs_id);
                if (ptr_plausible(phys_comp)) {
                    void* collider = read_at<void*>(phys_comp, off::VehPhysComp_Collider);
                    if (ptr_plausible(collider)) {
                        auto fn_mark_bounds = reinterpret_cast<FnVoidPtr>(g.image_base + rva::MarkPhysicsBoundsDirty);
                        fn_mark_bounds(collider);
                    }
                }
            }

            void* phys_cache = read_at<void*>(wheel_mgr, off::WheelMgr_PhysicsCache);
            if (ptr_plausible(phys_cache)) {
                void** vtbl = read_at<void**>(phys_cache, 0);
                if (ptr_plausible(vtbl) && ptr_plausible(vtbl[2])) {
                    auto fn_rebuild = reinterpret_cast<FnVoidPtr>(vtbl[2]);
                    fn_rebuild(phys_cache);
                }
            }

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
