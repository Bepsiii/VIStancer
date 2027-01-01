#include "stance_engine.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace vstancer {

namespace {

static inline vise_str_view_t sv(const char* s) {
    return vise_str_view_t{ s, s ? std::strlen(s) : 0 };
}

static inline vise_str_view_t sv(const std::string& s) {
    return vise_str_view_t{ s.data(), s.size() };
}

static inline float clampf(float v, float lo, float hi) {
    if (!std::isfinite(v)) return lo;
    return std::max(lo, std::min(hi, v));
}

static std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static void write_axle_ini(std::ostringstream& out, const char* prefix, const AxleTuning& a) {
    out << prefix << "ride_height_m="     << a.ride_height_m     << "\n";
    out << prefix << "air_ride_m="        << a.air_ride_m        << "\n";
    out << prefix << "travel_ext_m="      << a.travel_ext_m      << "\n";
    out << prefix << "spring_stiff="      << a.spring_stiff      << "\n";
    out << prefix << "damping_scale="     << a.damping_scale     << "\n";
    out << prefix << "wheel_size_scale="  << a.wheel_size_scale  << "\n";
    out << prefix << "rim_size_scale="    << a.rim_size_scale    << "\n";
    out << prefix << "wheel_width_scale=" << a.wheel_width_scale << "\n";
    out << prefix << "track_width_m="     << a.track_width_m     << "\n";
    out << prefix << "hub_offset_m="      << a.hub_offset_m      << "\n";
    out << prefix << "camber_deg="        << a.camber_deg        << "\n";
    out << prefix << "brake_disc_scale="    << a.brake_disc_scale    << "\n";
    out << prefix << "brake_caliper_scale=" << a.brake_caliper_scale << "\n";
}

static bool parse_axle_kv(const std::string& key, float val, const char* prefix, AxleTuning& a) {
    size_t plen = std::strlen(prefix);
    if (key.compare(0, plen, prefix) != 0) return false;
    std::string sub = key.substr(plen);
    if      (sub == "ride_height_m")     a.ride_height_m     = clampf(val, -0.45f, 0.65f);
    else if (sub == "air_ride_m")        a.air_ride_m        = clampf(val, -0.45f, 0.65f);
    else if (sub == "travel_ext_m")      a.travel_ext_m      = clampf(val, -0.25f, 0.50f);
    else if (sub == "spring_stiff")      a.spring_stiff      = clampf(val, -8.0f, 20.0f);
    else if (sub == "damping_scale")     a.damping_scale     = clampf(val, 0.10f, 5.00f);
    else if (sub == "wheel_size_scale")  a.wheel_size_scale  = clampf(val, 0.40f, 2.60f);
    else if (sub == "rim_size_scale")    a.rim_size_scale    = clampf(val, 0.40f, 2.60f);
    else if (sub == "wheel_width_scale") a.wheel_width_scale = clampf(val, 0.35f, 2.60f);
    else if (sub == "track_width_m")     a.track_width_m     = clampf(val, -0.45f, 0.45f);
    else if (sub == "hub_offset_m")      a.hub_offset_m      = clampf(val, -0.35f, 0.35f);
    else if (sub == "camber_deg")        a.camber_deg        = clampf(val, -45.0f, 45.0f);
    else if (sub == "brake_disc_scale")    a.brake_disc_scale    = clampf(val, 0.50f, 2.20f);
    else if (sub == "brake_caliper_scale") a.brake_caliper_scale = clampf(val, 0.50f, 2.20f);
    else return false;
    return true;
}

static void ensure_dir_exists(const std::string& path) {
    CreateDirectoryA(path.c_str(), nullptr);
}

static std::string make_car_key(uint32_t model_hash, const std::string& plate) {
    if (model_hash == 0 || plate.empty()) return {};
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%08X:%s", model_hash, plate.c_str());
    return std::string(buf);
}

static bool is_axle_stock(const AxleTuning& a) noexcept {
    return std::fabs(a.ride_height_m)             < 0.0005f &&
           std::fabs(a.air_ride_m)                < 0.0005f &&
           std::fabs(a.travel_ext_m)              < 0.0005f &&
           std::fabs(a.spring_stiff)              < 0.005f  &&
           std::fabs(a.damping_scale - 1.0f)      < 0.005f  &&
           std::fabs(a.wheel_size_scale - 1.0f)   < 0.005f  &&
           std::fabs(a.rim_size_scale - 1.0f)     < 0.005f  &&
           std::fabs(a.wheel_width_scale - 1.0f)  < 0.005f  &&
           std::fabs(a.track_width_m)             < 0.0005f &&
           std::fabs(a.hub_offset_m)              < 0.0005f &&
           std::fabs(a.camber_deg)                < 0.05f;
}

static bool is_tuning_stock(const VehicleTuning& t) noexcept {
    if (std::fabs(t.steering_lock_delta_deg) >= 0.05f) {
        return false;
    }
    if (t.custom_brakes) {
        if (std::fabs(t.front.brake_disc_scale - 1.0f)    >= 0.005f ||
            std::fabs(t.front.brake_caliper_scale - 1.0f) >= 0.005f ||
            std::fabs(t.rear.brake_disc_scale - 1.0f)     >= 0.005f ||
            std::fabs(t.rear.brake_caliper_scale - 1.0f)  >= 0.005f) {
            return false;
        }
    }
    return is_axle_stock(t.front) && is_axle_stock(t.rear);
}

static bool axle_has_custom_dims(const AxleTuning& a) noexcept {
    return std::fabs(a.wheel_size_scale  - 1.0f) >= 0.005f ||
           std::fabs(a.rim_size_scale    - 1.0f) >= 0.005f ||
           std::fabs(a.wheel_width_scale - 1.0f) >= 0.005f;
}

static bool tuning_has_custom_dims(const VehicleTuning& t) noexcept {
    return axle_has_custom_dims(t.front) || (!t.sync_axles && axle_has_custom_dims(t.rear));
}

// Compute the effective equipped rim radius, accounting for GTA VI's aftermarket mod-wheel
// visual scale override (0x140EEB840) stored in DrawHandler+0x200[i].
static float effective_base_rim_radius(const gta6::RawWheelState& sw) noexcept {
    float base_rim_r = sw.rim_radius > 0.04f ? sw.rim_radius : sw.stock_rim_radius;
    if (sw.mesh_rim_radius > 0.04f && sw.vis_rim_scale > 0.05f && sw.vis_rim_scale < 5.0f) {
        float raw_scale = base_rim_r / sw.mesh_rim_radius;
        if (sw.vis_rim_scale > raw_scale * 1.03f) {
            base_rim_r = sw.vis_rim_scale * sw.mesh_rim_radius;
        }
    }
    return base_rim_r;
}

static uint32_t f32_to_u32(float v) noexcept {
    uint32_t u = 0;
    std::memcpy(&u, &v, sizeof(u));
    return u;
}

static float u32_to_f32(uint32_t u) noexcept {
    float v = 0.0f;
    std::memcpy(&v, &u, sizeof(v));
    return v;
}

static bool wheels_drifted_from_tuning(
    const std::vector<gta6::RawWheelState>& stock_vec,
    const gta6::RawWheelState* live_wheels,
    int live_count,
    const VehicleTuning& tuning,
    bool& out_visual_drift) noexcept
{
    out_visual_drift = false;
    bool any_drift = false;
    const int check_n = std::min(static_cast<int>(stock_vec.size()), live_count);
    for (int i = 0; i < check_n; ++i) {
        const auto& sw = stock_vec[i];
        const auto& lw = live_wheels[i];
        const AxleTuning& ax = (lw.is_rear && !tuning.sync_axles) ? tuning.rear : tuning.front;

        float base_tyre_r = sw.tyre_radius > 0.05f ? sw.tyre_radius : sw.stock_tyre_radius;
        float base_rim_r  = effective_base_rim_radius(sw);
        if (base_tyre_r < base_rim_r * 1.04f) base_tyre_r = base_rim_r * 1.04f;
        float base_tyre_w = sw.tyre_width  > 0.05f ? sw.tyre_width  : sw.stock_tyre_width;
        float base_vis_w  = sw.vis_width   > 0.05f ? sw.vis_width   : base_tyre_w;

        float expect_r   = base_tyre_r * ax.wheel_size_scale;
        float expect_rim = std::min(base_rim_r * ax.rim_size_scale, expect_r * 0.96f);
        float expect_w   = base_vis_w * ax.wheel_width_scale;
        float expect_trk = sw.track_offset + ax.track_width_m;
        float expect_hub = sw.hub_offset   + ax.hub_offset_m;
        float expect_cmb = sw.camber_rad   + ax.camber_deg * kDegToRad;
        float expect_h   = sw.susp_height  + ax.ride_height_m;
        float expect_hyd = sw.hydraulic_raise + ax.air_ride_m;

        const bool custom_size  = std::fabs(ax.wheel_size_scale  - 1.0f) >= 0.005f;
        const bool custom_rim   = std::fabs(ax.rim_size_scale    - 1.0f) >= 0.005f;
        const bool custom_width = std::fabs(ax.wheel_width_scale - 1.0f) >= 0.005f;

        bool vis_drift =
            (custom_size  && std::fabs(lw.tyre_radius  - expect_r)   > 0.008f) ||
            (custom_rim   && std::fabs(lw.rim_radius   - expect_rim) > 0.008f) ||
            (custom_width && std::fabs(lw.vis_width    - expect_w)   > 0.008f) ||
            std::fabs(lw.track_offset - expect_trk) > 0.004f ||
            std::fabs(lw.hub_offset   - expect_hub) > 0.004f ||
            std::fabs(lw.camber_rad   - expect_cmb) > 0.006f;

        bool susp_drift =
            std::fabs(lw.susp_height     - expect_h)   > 0.005f ||
            std::fabs(lw.hydraulic_raise - expect_hyd) > 0.005f;

        if (vis_drift) {
            out_visual_drift = true;
            any_drift = true;
        } else if (susp_drift) {
            any_drift = true;
        }
    }
    return any_drift;
}

static float compute_max_tyre_growth(
    const std::vector<gta6::RawWheelState>& stock_vec,
    const VehicleTuning& tuning) noexcept
{
    float max_growth = 0.0f;
    for (const auto& sw : stock_vec) {
        const AxleTuning& ax = (sw.is_rear && !tuning.sync_axles) ? tuning.rear : tuning.front;
        float base_r = sw.tyre_radius > 0.05f ? sw.tyre_radius : sw.stock_tyre_radius;
        float growth = base_r * (ax.wheel_size_scale - 1.0f);
        if (growth > max_growth) max_growth = growth;
    }
    return max_growth;
}

} // namespace

void StanceEngine::log(vise_log_level_t lvl, const std::string& msg) const {
    if (host_ && host_->log) {
        std::string full = "[VIStancer] " + msg;
        host_->log(host_->ctx, lvl, sv(full));
    }
}

StanceEngine::~StanceEngine() {
    stop_io_thread();
}

void StanceEngine::start_io_thread() {
    std::lock_guard<std::mutex> lk(io_mtx_);
    if (io_started_ || io_stop_) return;
    io_started_ = true;
    io_thread_ = std::thread(&StanceEngine::io_thread_main, this);
}

void StanceEngine::stop_io_thread() {
    {
        std::lock_guard<std::mutex> lk(io_mtx_);
        io_stop_ = true;
    }
    io_cv_.notify_all();
    if (io_thread_.joinable()) {
        io_thread_.join();
    }
}

void StanceEngine::enqueue_file_write(std::string path, std::string content) {
    start_io_thread();
    {
        std::lock_guard<std::mutex> lk(io_mtx_);
        // Coalesce repeated writes to the same file path so only the latest state hits disk
        bool updated = false;
        for (auto& pw : io_queue_) {
            if (pw.path == path) {
                pw.content = std::move(content);
                updated = true;
                break;
            }
        }
        if (!updated) {
            io_queue_.push_back(PendingWrite{ std::move(path), std::move(content) });
        }
    }
    io_cv_.notify_one();
}

void StanceEngine::io_thread_main() {
    for (;;) {
        PendingWrite job{};
        {
            std::unique_lock<std::mutex> lk(io_mtx_);
            io_cv_.wait(lk, [this] { return io_stop_ || !io_queue_.empty(); });
            if (io_queue_.empty()) {
                if (io_stop_) break;
                continue;
            }
            job = std::move(io_queue_.front());
            io_queue_.erase(io_queue_.begin());
        }
        std::ofstream out(job.path, std::ios::trunc);
        if (out.is_open()) {
            out.write(job.content.data(), static_cast<std::streamsize>(job.content.size()));
            out.flush();
        }
    }
}

void StanceEngine::update_auto_apply_flag_locked() {
    has_car_presets_to_apply_.store(auto_apply_cars_ && !car_presets_.empty(), std::memory_order_relaxed);
}

bool StanceEngine::init(const vise_host_api_v1* host, const std::string& plugin_dir) {
    host_ = host;
    plugin_dir_ = plugin_dir;

    std::string data_dir = plugin_dir_ + "\\VIStancer";
    ensure_dir_exists(data_dir);
    config_path_  = plugin_dir_ + "\\VIStancer.ini";
    presets_path_ = data_dir + "\\presets.ini";

    // One-time seamless migration from legacy VStancerVI files if present
    {
        std::string old_cfg = plugin_dir_ + "\\VStancerVI.ini";
        if (GetFileAttributesA(config_path_.c_str()) == INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesA(old_cfg.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileA(old_cfg.c_str(), config_path_.c_str(), TRUE);
        }
        std::string old_pre = plugin_dir_ + "\\VStancerVI\\presets.ini";
        if (GetFileAttributesA(presets_path_.c_str()) == INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesA(old_pre.c_str()) != INVALID_FILE_ATTRIBUTES) {
            CopyFileA(old_pre.c_str(), presets_path_.c_str(), TRUE);
        }
    }

    live_wheels_.reserve(16);
    cur_stock_wheels_.reserve(16);

    load_config_ini();
    load_presets_ini();
    {
        std::lock_guard<std::mutex> lk(mtx_);
        lock_controls_atomic_.store(lock_controls_, std::memory_order_relaxed);
        pad_bind_atomic_.store(pad_menu_bind_.mask, std::memory_order_relaxed);
        advanced_mode_atomic_.store(advanced_mode_, std::memory_order_relaxed);
        menu_pos_right_atomic_.store(menu_pos_right_, std::memory_order_relaxed);
        last_tab_atomic_.store(last_tab_, std::memory_order_relaxed);
        last_basic_tab_atomic_.store(last_basic_tab_, std::memory_order_relaxed);
        update_auto_apply_flag_locked();
    }

    // Verify target image (GTA VI 1.0.2.1)
    if (host_ && host_->target_image) {
        vise_target_image_info_v1 img{};
        img.size = sizeof(img);
        if (host_->target_image(host_->ctx, &img) == VISE_OK && img.base_address != 0) {
            char err[256] = {};
            if (gta6::verify_game_prologues(img.base_address, img.image_size, err, sizeof(err))) {
                game_.image_base = img.base_address;
                game_.image_size = img.image_size;
                game_.verified   = true;
                std::lock_guard<std::mutex> lk(mtx_);
                status_message_ = "GTA VI 1.0.2.1 verified (18/18 RVAs)";
                char buf[256];
                std::snprintf(buf, sizeof(buf),
                    "Verified GTA VI 1.0.2.1 at base=0x%llX size=%llu (ts=0x%08X)",
                    static_cast<unsigned long long>(img.base_address),
                    static_cast<unsigned long long>(img.image_size),
                    img.coff_timestamp);
                log(VISE_LOG_INFO, buf);
            } else {
                std::lock_guard<std::mutex> lk(mtx_);
                status_message_ = std::string("Build mismatch: ") + err;
                log(VISE_LOG_WARN, std::string("Prologue verification failed: ") + err);
            }
        } else {
            std::lock_guard<std::mutex> lk(mtx_);
            status_message_ = "Waiting for target game image...";
        }
    }

    resolve_natives();
    return true;
}

void StanceEngine::shutdown() {
    set_game_controls_locked(false);
    restore_active_steering_lock();
    save_config_ini(false);
    save_presets_ini(false);
    stop_io_thread();
    std::lock_guard<std::mutex> lk(mtx_);
    stock_by_veh_.clear();
    tuning_by_veh_.clear();
    live_wheels_.clear();
    cur_stock_wheels_.clear();
    stock_steer_by_drive_hdl_.clear();
}

void StanceEngine::resolve_natives() {
    if (!host_ || !host_->resolve_native_name) return;

    auto resolve = [&](const char* name, uint64_t& out) {
        uint64_t h = 0;
        if (host_->resolve_native_name(host_->ctx, sv(name), &h) == VISE_OK && h != 0) {
            out = h;
        }
    };

    resolve("PLAYER::PLAYER_PED_ID",                  h_player_ped_id_);
    resolve("PED::GET_VEHICLE_PED_IS_USING",          h_get_veh_using_);
    resolve("ENTITY::DOES_ENTITY_EXIST",              h_does_entity_exist_);
    resolve("ENTITY::IS_ENTITY_A_VEHICLE",            h_is_entity_vehicle_);
    resolve("ENTITY::GET_ENTITY_MODEL",               h_get_entity_model_);
    resolve("VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY",  h_set_on_ground_);
    resolve("VEHICLE::SET_CAN_ADJUST_GROUND_CLEARANCE", h_set_can_clearance_);
    resolve("VEHICLE::SET_VEHICLE_TYRE_FIXED",          h_set_tyre_fixed_);
    resolve("PAD::DISABLE_CONTROL_ACTION",              h_disable_control_);
    resolve("ENTITY::GET_ENTITY_COORDS",                h_get_entity_coords_);
    resolve("ENTITY::SET_ENTITY_COORDS_NO_OFFSET",      h_set_entity_coords_no_offset_);
    resolve("PHYSICS::ACTIVATE_PHYSICS",                h_activate_physics_);

    natives_resolved_ = (h_player_ped_id_ != 0 && h_get_veh_using_ != 0 && h_does_entity_exist_ != 0);
    if (natives_resolved_) {
        log(VISE_LOG_INFO, "Resolved VISE vehicle natives successfully.");
    }
}

bool StanceEngine::call_native_h(uint64_t hash, uint64_t& out_lo, uint64_t& out_hi) {
    if (!host_ || !host_->invoke_native || hash == 0) return false;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 0;
    if (host_->invoke_native(host_->ctx, hash, &ctx) != VISE_OK) return false;
    out_lo = ctx.returns[0];
    out_hi = ctx.returns[1];
    return (out_lo != 0 || out_hi != 0);
}

bool StanceEngine::call_native_get_veh(uint64_t ped_lo, uint64_t ped_hi, bool include_last, uint64_t& out_lo, uint64_t& out_hi) {
    if (!host_ || !host_->invoke_native || h_get_veh_using_ == 0) return false;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 3; // (h, b) -> 2 cells for handle + 1 cell for bool
    ctx.args[0] = ped_lo;
    ctx.args[1] = ped_hi;
    ctx.args[2] = include_last ? 1ull : 0ull;
    if (host_->invoke_native(host_->ctx, h_get_veh_using_, &ctx) != VISE_OK) return false;
    out_lo = ctx.returns[0];
    out_hi = ctx.returns[1];
    return (out_lo != 0 || out_hi != 0);
}

void StanceEngine::maybe_auto_apply_last_vehicle(uint64_t ped_lo, uint64_t ped_hi) {
    const bool watching_exit = (post_exit_watch_s_ > 0.0);
    if (!has_car_presets_to_apply_.load(std::memory_order_relaxed) && !watching_exit) return;

    uint64_t veh_lo = 0, veh_hi = 0;
    if (!call_native_get_veh(ped_lo, ped_hi, true, veh_lo, veh_hi)) {
        last_foot_veh_lo_ = 0;
        last_foot_veh_hi_ = 0;
        last_foot_veh_ptr_ = nullptr;
        return;
    }

    // Fast path: when NOT in the post-exit watch window, skip re-scanning an unchanged parked vehicle
    if (!watching_exit && veh_lo == last_foot_veh_lo_ && veh_hi == last_foot_veh_hi_ && last_foot_veh_ptr_ != nullptr) {
        return;
    }

    bool exists = false, is_veh = false;
    if (!call_native_h_to_b(h_does_entity_exist_, veh_lo, veh_hi, exists) || !exists) return;
    if (h_is_entity_vehicle_ != 0 &&
        (!call_native_h_to_b(h_is_entity_vehicle_, veh_lo, veh_hi, is_veh) || !is_veh)) return;

    void* veh_ptr   = gta6::seh_resolve_vehicle(game_, veh_lo, veh_hi);
    void* wheel_mgr = veh_ptr ? gta6::seh_get_wheel_manager(game_, veh_ptr) : nullptr;
    if (!veh_ptr || !wheel_mgr) return;

    // 1. If we already know this vehicle (e.g. just stepped out of it, and VI Persistence 60 cars
    //    re-synced mods/wheels on exit), verify its fitment didn't drift and re-apply if needed!
    bool already_known = false;
    VehicleStockSnapshot known_stock{};
    VehicleTuning known_tuning{};
    {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it_s = stock_by_veh_.find(veh_ptr);
        if (it_s != stock_by_veh_.end()) {
            already_known = true;
            known_stock = it_s->second;
            auto it_t = tuning_by_veh_.find(veh_ptr);
            if (it_t != tuning_by_veh_.end()) {
                known_tuning = it_t->second;
            }
        }
    }

    if (already_known) {
        if (!is_tuning_stock(known_tuning)) {
            gta6::RawWheelState raw_wheels[16]{};
            int wheel_count = gta6::seh_read_wheels(game_, wheel_mgr, raw_wheels, 16);
            if (wheel_count > 0) {
                bool vis_drift = false;
                if (wheels_drifted_from_tuning(known_stock.wheels, raw_wheels, wheel_count, known_tuning, vis_drift)) {
                    call_native_allow_clearance(veh_lo, veh_hi);
                    apply_tuning_live(veh_ptr, wheel_mgr, known_stock, known_tuning, true);
                }
            }
        }
        if (!watching_exit) {
            last_foot_veh_lo_  = veh_lo;
            last_foot_veh_hi_  = veh_hi;
            last_foot_veh_ptr_ = veh_ptr;
        }
        return;
    }

    // 2. Newly seen parked vehicle: check saved car/model presets
    uint32_t model_hash = 0;
    call_native_h_to_u32(h_get_entity_model_, veh_lo, veh_hi, model_hash);
    if (model_hash == 0) return;

    char plate_buf[9] = {};
    bool has_plate = gta6::seh_read_vehicle_plate(game_, veh_ptr, plate_buf);
    std::string plate = has_plate ? std::string(plate_buf) : std::string();
    std::string key = make_car_key(model_hash, plate);

    bool matched = false;
    VehicleTuning matched_tuning{};
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (auto_apply_cars_ && !key.empty()) {
            auto it_cp = car_presets_.find(key);
            if (it_cp != car_presets_.end()) {
                matched = true;
                matched_tuning = it_cp->second;
            }
        }
        if (!matched && auto_apply_models_) {
            auto it_mp = model_presets_.find(model_hash);
            if (it_mp != model_presets_.end()) {
                matched = true;
                matched_tuning = it_mp->second;
            }
        }
    }

    if (!matched) {
        // Don't permanently cache a newly-spawned car with empty/BOBRU placeholder plate while
        // watching post-exit (e.g. persistence mod may assign its saved plate a moment later).
        bool placeholder_plate = plate.empty() || plate == "BOBRU" || plate == "B0BRU";
        if (!watching_exit && !placeholder_plate) {
            last_foot_veh_lo_  = veh_lo;
            last_foot_veh_hi_  = veh_hi;
            last_foot_veh_ptr_ = veh_ptr;
        }
        return;
    }

    gta6::RawWheelState raw_wheels[16]{};
    int wheel_count = gta6::seh_read_wheels(game_, wheel_mgr, raw_wheels, 16);
    if (wheel_count <= 0) return;
    gta6::seh_read_draw_handler_scales(game_, veh_ptr, wheel_mgr, raw_wheels, wheel_count);

    gta6::RawBrakeBaseline brake_base{};
    gta6::seh_read_brake_baseline(game_, veh_ptr, brake_base);

    VehicleStockSnapshot stock_copy{};
    {
        std::lock_guard<std::mutex> lk(mtx_);
        VehicleStockSnapshot snap{};
        snap.vehicle_ptr     = veh_ptr;
        snap.model_hash      = model_hash;
        snap.plate           = plate;
        snap.dims_modified   = tuning_has_custom_dims(matched_tuning);
        snap.brakes_modified = matched_tuning.custom_brakes;
        snap.brake_baseline  = brake_base;
        snap.wheels.assign(raw_wheels, raw_wheels + wheel_count);
        stock_by_veh_[veh_ptr]  = snap;
        tuning_by_veh_[veh_ptr] = matched_tuning;
        stock_copy = snap;
    }

    last_foot_veh_lo_  = veh_lo;
    last_foot_veh_hi_  = veh_hi;
    last_foot_veh_ptr_ = veh_ptr;

    if (!is_tuning_stock(matched_tuning)) {
        call_native_allow_clearance(veh_lo, veh_hi);
        apply_tuning_live(veh_ptr, wheel_mgr, stock_copy, matched_tuning, true);
        if (matched_tuning.custom_brakes) {
            const float fd = matched_tuning.front.brake_disc_scale;
            const float rd = matched_tuning.sync_axles ? fd : matched_tuning.rear.brake_disc_scale;
            const float fc = matched_tuning.front.brake_caliper_scale;
            const float rc = matched_tuning.sync_axles ? fc : matched_tuning.rear.brake_caliper_scale;
            gta6::seh_apply_brake_scales(game_, veh_ptr, wheel_mgr, stock_copy.brake_baseline, true,
                fd, rd, fc, rc, stock_copy.wheels.data(), static_cast<int>(stock_copy.wheels.size()));
        }
    }
}

bool StanceEngine::call_native_h_to_b(uint64_t hash, uint64_t lo, uint64_t hi, bool& out_val) {
    if (!host_ || !host_->invoke_native || hash == 0) return false;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 2;
    ctx.args[0] = lo;
    ctx.args[1] = hi;
    if (host_->invoke_native(host_->ctx, hash, &ctx) != VISE_OK) return false;
    out_val = (ctx.returns[0] & 0xFFu) != 0;
    return true;
}

bool StanceEngine::call_native_h_to_u32(uint64_t hash, uint64_t lo, uint64_t hi, uint32_t& out_val) {
    if (!host_ || !host_->invoke_native || hash == 0) return false;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 2;
    ctx.args[0] = lo;
    ctx.args[1] = hi;
    if (host_->invoke_native(host_->ctx, hash, &ctx) != VISE_OK) return false;
    out_val = static_cast<uint32_t>(ctx.returns[0] & 0xFFFFFFFFull);
    return true;
}

void StanceEngine::call_native_settle(uint64_t lo, uint64_t hi) {
    if (!host_ || !host_->invoke_native || h_set_on_ground_ == 0) return;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    // GTA VI 1.0.2.1 exact ABI: VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY (h, b, i32, b -> b)
    ctx.arg_count = 5;
    ctx.args[0] = lo;
    ctx.args[1] = hi;
    ctx.args[2] = 1;
    ctx.args[3] = 0;
    ctx.args[4] = 1;
    host_->invoke_native(host_->ctx, h_set_on_ground_, &ctx);
}

void StanceEngine::call_native_activate_physics(uint64_t lo, uint64_t hi) {
    if (!host_ || !host_->invoke_native || h_activate_physics_ == 0) return;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 2;
    ctx.args[0] = lo;
    ctx.args[1] = hi;
    host_->invoke_native(host_->ctx, h_activate_physics_, &ctx);
}

void StanceEngine::call_native_nudge_z(uint64_t lo, uint64_t hi, float delta_z) {
    if (!host_ || !host_->invoke_native || delta_z <= 0.005f ||
        h_get_entity_coords_ == 0 || h_set_entity_coords_no_offset_ == 0) {
        return;
    }
    vise_native_ctx_v1 gctx{};
    gctx.size = sizeof(gctx);
    gctx.arg_count = 3; // ENTITY::GET_ENTITY_COORDS (h, b -> v3)
    gctx.args[0] = lo;
    gctx.args[1] = hi;
    gctx.args[2] = 1;
    if (host_->invoke_native(host_->ctx, h_get_entity_coords_, &gctx) == VISE_OK && gctx.return_count >= 2) {
        float x = u32_to_f32(static_cast<uint32_t>(gctx.returns[0] & 0xFFFFFFFFull));
        float y = u32_to_f32(static_cast<uint32_t>(gctx.returns[0] >> 32u));
        float z = u32_to_f32(static_cast<uint32_t>(gctx.returns[1] & 0xFFFFFFFFull));
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
            vise_native_ctx_v1 sctx{};
            sctx.size = sizeof(sctx);
            sctx.arg_count = 8; // ENTITY::SET_ENTITY_COORDS_NO_OFFSET (h, v3, b, b, b, f32 -> void)
            sctx.args[0] = lo;
            sctx.args[1] = hi;
            sctx.args[2] = static_cast<uint64_t>(f32_to_u32(x)) | (static_cast<uint64_t>(f32_to_u32(y)) << 32u);
            sctx.args[3] = static_cast<uint64_t>(f32_to_u32(z + delta_z));
            sctx.args[4] = 0;
            sctx.args[5] = 0;
            sctx.args[6] = 0;
            sctx.args[7] = 0;
            host_->invoke_native(host_->ctx, h_set_entity_coords_no_offset_, &sctx);
        }
    }
}

void StanceEngine::call_native_lift_and_settle(uint64_t lo, uint64_t hi, float lift_z) {
    if (!host_ || !host_->invoke_native) return;

    // Gently lift the vehicle slightly above the road before settling so oversized wheels
    // drop cleanly onto the pavement from above.
    if (lift_z > 0.01f) {
        call_native_nudge_z(lo, hi, lift_z);
    }

    call_native_activate_physics(lo, hi);
    call_native_settle(lo, hi);
}

void StanceEngine::call_native_allow_clearance(uint64_t lo, uint64_t hi) {
    if (!host_ || !host_->invoke_native || h_set_can_clearance_ == 0) return;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 3;
    ctx.args[0] = lo;
    ctx.args[1] = hi;
    ctx.args[2] = 1;
    host_->invoke_native(host_->ctx, h_set_can_clearance_, &ctx);
}

void StanceEngine::call_native_fix_tyres(uint64_t lo, uint64_t hi, int wheel_count) {
    if (!host_ || !host_->invoke_native || h_set_tyre_fixed_ == 0) return;
    int count = std::max(4, std::min(wheel_count, 10));
    for (int i = 0; i < count; ++i) {
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = 3;
        ctx.args[0] = lo;
        ctx.args[1] = hi;
        ctx.args[2] = static_cast<uint64_t>(i);
        host_->invoke_native(host_->ctx, h_set_tyre_fixed_, &ctx);
    }
}

void StanceEngine::call_native_disable_control(int32_t control_group, uint32_t action_hash, bool disable_related) {
    if (!host_ || !host_->invoke_native || h_disable_control_ == 0) return;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 3;
    ctx.args[0] = static_cast<uint64_t>(static_cast<uint32_t>(control_group));
    ctx.args[1] = static_cast<uint64_t>(action_hash);
    ctx.args[2] = disable_related ? 1ull : 0ull;
    host_->invoke_native(host_->ctx, h_disable_control_, &ctx);
}

void StanceEngine::block_game_controls_frame() {
    if (!natives_resolved_ || h_disable_control_ == 0) return;

    // Binary-verified GTA VI 1.0.2.1 control hashes (all 20 absent hashes pruned).
    // Explicitly omits INPUT_LOOK_LR / INPUT_LOOK_UD so Right Stick & Mouse camera orbit stay 100% free!
    static constexpr uint32_t kBlockedSharedActions[] = {
        // Camera switches / look-behind (keeps smooth orbit free!)
        0x7F8D09B8u, // INPUT_NEXT_CAMERA
        0x620A6C5Eu, // INPUT_CINEMATIC_CAM
        0x9959A6F0u, // INPUT_LOOK_BEHIND
        // Phone, wheels, HUD, map & pause
        0x4CF871D0u, // INPUT_PHONE
        0x0F39B3D4u, // INPUT_SELECT_RADAR_MODE
        0xCF0B11DEu, // INPUT_EXPAND_RADAR
        0x972F8D1Eu, // INPUT_CHARACTER_WHEEL
        0xE8342FF2u, // INPUT_MULTIPLAYER_INFO
        0x580C4473u, // INPUT_HUD_SPECIAL
        0xAC4BD4F1u, // INPUT_OPEN_WHEEL_MENU
        0xE31C6A41u, // INPUT_MAP
        0xCF8A4ECAu, // INPUT_REVEAL_HUD
        0xD82E0BD2u, // INPUT_FRONTEND_PAUSE
        0x4A903C11u, // INPUT_FRONTEND_PAUSE_ALTERNATE
    };

    static constexpr uint32_t kBlockedVehicleActions[] = {
        0x5B9FD4E2u, // INPUT_VEH_ACCELERATE
        0x6E1F639Bu, // INPUT_VEH_BRAKE
        0xB9F544B0u, // INPUT_VEH_CAR_ACCELERATE
        0xD1887B3Fu, // INPUT_VEH_CAR_BRAKE
        0x31CBD5FDu, // INPUT_VEH_CAR_BOOST
        0xB341E812u, // INPUT_VEH_BOAT_ACCELERATE
        0x428D5F39u, // INPUT_VEH_BOAT_BRAKE
        0xD8DFCAB3u, // INPUT_VEH_BOAT_TURN_LR
        0xFD8D64A7u, // INPUT_VEH_PUSHBIKE_PEDAL
        0xF03EE151u, // INPUT_VEH_PUSHBIKE_SPRINT
        0x585E942Du, // INPUT_VEH_PUSHBIKE_FRONT_BRAKE
        0xF8CBAFB5u, // INPUT_VEH_PUSHBIKE_REAR_BRAKE
        0xC61611E6u, // INPUT_VEH_DROP_PROJECTILE
        0xB985AA5Eu, // INPUT_VEH_GRAPPLING_HOOK
        0xF1E2852Cu, // INPUT_VEH_MOVE_LR
        0x8A81C00Cu, // INPUT_VEH_MOVE_UD
        0x9DF54706u, // INPUT_VEH_MOVE_LEFT_ONLY
        0x97A8FD98u, // INPUT_VEH_MOVE_RIGHT_ONLY
        0xDEBD7EF6u, // INPUT_VEH_MOVE_UP_ONLY
        0x16D73E1Du, // INPUT_VEH_MOVE_DOWN_ONLY
        0x65D24C98u, // INPUT_VEH_HANDBRAKE
        0x63A0D258u, // INPUT_VEH_HORN
        0xFEFAB9B4u, // INPUT_VEH_EXIT
        0xF1301666u, // INPUT_VEH_HEADLIGHT
        0x3E7CF9A4u, // INPUT_VEH_ROOF
        0xC7083798u, // INPUT_VEH_SHUFFLE
        0x5B3690F2u, // INPUT_VEH_DUCK
        0x22E0F7E7u, // INPUT_VEH_NEXT_RADIO
        0x9785CE13u, // INPUT_VEH_PREV_RADIO
        0x889A626Fu, // INPUT_VEH_SELECT_NEXT_WEAPON
        0x0C97BAC7u, // INPUT_VEH_SELECT_PREV_WEAPON
        0xD7CAFCEFu, // INPUT_VEH_AIM
        0xF4330038u, // INPUT_VEH_ATTACK
        0xEE2804D0u, // INPUT_VEH_PASSENGER_AIM
        0x27AD4433u, // INPUT_VEH_PASSENGER_ATTACK
        0x7232BAB3u, // INPUT_VEH_FLY_THROTTLE_UP
        0x084DFF95u, // INPUT_VEH_FLY_THROTTLE_DOWN
        0x31589AD1u, // INPUT_VEH_FLY_YAW_LEFT
        0xBD143FC6u, // INPUT_VEH_FLY_YAW_RIGHT
        0x3C8AB570u, // INPUT_VEH_FLY_ROLL_LR
        0xE67E1E57u, // INPUT_VEH_FLY_PITCH_UD
        0x1D71D7AAu, // INPUT_VEH_FLY_ATTACK
    };

    static constexpr uint32_t kBlockedOnFootActions[] = {
        0x4D8FB4C1u, // INPUT_MOVE_LR
        0xFDA83190u, // INPUT_MOVE_UD
        0x7065027Du, // INPUT_MOVE_LEFT_ONLY
        0xB4E465B4u, // INPUT_MOVE_RIGHT_ONLY
        0x8FD015D8u, // INPUT_MOVE_UP_ONLY
        0xD27782E3u, // INPUT_MOVE_DOWN_ONLY
        0xD9D0E1C0u, // INPUT_JUMP
        0x8FFC75D6u, // INPUT_SPRINT
        0xCEFD9220u, // INPUT_ENTER
        0x07CE1E61u, // INPUT_ATTACK
        0xF84FA74Fu, // INPUT_AIM
        0xB2F377E8u, // INPUT_MELEE_ATTACK
        0xE30CD707u, // INPUT_RELOAD
        0xDE794E3Eu, // INPUT_COVER
        0xDB096B85u, // INPUT_DUCK
        0x06052D11u, // dive
        0x7DCA9C75u, // talk
        0xB73BCA77u, // INPUT_CONTEXT
        0xF19BE385u, // INPUT_CONTEXT_SECONDARY
        0x9469BE68u, // draw weapon
        0xCEE12B50u, // INPUT_SPECIAL_ABILITY
        0xD0842EDFu, // next weapon
        0xF78D7337u, // previous weapon
        0xF8982F00u, // lock-on
        0xF63A17F9u, 0x26A18F47u, 0x09A92B8Bu, // lock-on options
        0xF6BB7378u, 0x424BD2D2u, // interact
    };

    for (uint32_t h : kBlockedSharedActions) {
        call_native_disable_control(0, h, false);
    }
    if (in_vehicle_atomic_.load(std::memory_order_relaxed)) {
        for (uint32_t h : kBlockedVehicleActions) {
            call_native_disable_control(0, h, false);
        }
    } else {
        for (uint32_t h : kBlockedOnFootActions) {
            call_native_disable_control(0, h, false);
        }
    }

    // Frontend control group (2): pause & map
    static constexpr uint32_t kBlockedFrontendActions[] = {
        0xD82E0BD2u, // INPUT_FRONTEND_PAUSE
        0x4A903C11u, // INPUT_FRONTEND_PAUSE_ALTERNATE
        0xE31C6A41u, // INPUT_MAP
    };
    for (uint32_t h : kBlockedFrontendActions) {
        call_native_disable_control(2, h, false);
    }
}

void StanceEngine::resolve_input_lock_exports() {
    if (input_lock_resolved_) return;
    input_lock_resolved_ = true;

    if (HMODULE core = GetModuleHandleA("vise_core.dll")) {
        fn_vise_set_menu_open_     = reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_menu_open"));
        fn_vise_set_input_capture_ = reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_input_capture"));
    }
    if (HMODULE xinp = GetModuleHandleA("xinput1_4.dll")) {
        fn_xinput_set_suppress_ = reinterpret_cast<void*>(GetProcAddress(xinp, "vise_xinput_set_suppress_mask"));
        fn_xinput_get_suppress_ = reinterpret_cast<void*>(GetProcAddress(xinp, "vise_xinput_get_suppress_mask"));
    }
    if (HMODULE vh = GetModuleHandleA("ViceHook.dll")) {
        fn_vh_block_game_input_ = reinterpret_cast<void*>(GetProcAddress(vh, "blockGameInput"));
    }
}

bool StanceEngine::is_other_vise_menu_open() const {
    if (!host_ || !host_->is_menu_open) return false;
    int32_t mopen = 0;
    if (host_->is_menu_open(host_->ctx, &mopen) != VISE_OK) return false;
    return (mopen != 0) && !we_set_menu_open_ && !controls_locked_.load(std::memory_order_relaxed);
}

void StanceEngine::set_game_controls_locked(bool locked) {
    using FnSetInt      = void (__cdecl*)(int32_t);
    using FnSetMask     = void (__cdecl*)(uint16_t);
    using FnGetMask     = uint16_t (__cdecl*)();
    using FnBlockInput  = void (__cdecl*)(uint32_t);

    // All 14 real XInput buttons (D-Pad, Start, Back, L3, R3, LB, RB, A, B, X, Y).
    // Intentionally NOT 0xFFFF: xinput1_4.dll treats 0xFFFF as "zero sticks & triggers too",
    // whereas 0xF3FF strips every button while keeping Right Stick camera orbit 100% alive!
    static constexpr uint16_t kSuppressButtonsOnly = 0xF3FFu;

    resolve_input_lock_exports();

    auto fn_menu    = reinterpret_cast<FnSetInt>(fn_vise_set_menu_open_);
    auto fn_capture = reinterpret_cast<FnSetInt>(fn_vise_set_input_capture_);
    auto fn_set_xi  = reinterpret_cast<FnSetMask>(fn_xinput_set_suppress_);
    auto fn_get_xi  = reinterpret_cast<FnGetMask>(fn_xinput_get_suppress_);
    auto fn_vh_blk  = reinterpret_cast<FnBlockInput>(fn_vh_block_game_input_);

    if (locked) {
        if (!controls_locked_.load(std::memory_order_relaxed)) {
            // 1. VISE menu-open flag (pauses vise-mnk.asi virtual pad injection)
            if (fn_menu) {
                int32_t already_open = 0;
                if (host_ && host_->is_menu_open) {
                    host_->is_menu_open(host_->ctx, &already_open);
                }
                if (!already_open) {
                    fn_menu(1);
                    we_set_menu_open_ = true;
                }
            }

            // 2. VISE WndProc keyboard capture (swallows WM_KEY* from game while still calling register_key)
            if (fn_capture) {
                fn_capture(1);
                we_set_input_capture_ = true;
            }

            // 3. VISE XInput proxy button suppress (blocks all buttons, preserves Right Stick camera)
            if (fn_set_xi) {
                uint16_t existing = fn_get_xi ? fn_get_xi() : 0;
                if (existing == 0) {
                    fn_set_xi(kSuppressButtonsOnly);
                    we_set_xinput_suppress_ = true;
                }
            }

            controls_locked_.store(true, std::memory_order_relaxed);
        } else {
            if (we_set_xinput_suppress_ && fn_set_xi && fn_get_xi && fn_get_xi() == 0) {
                fn_set_xi(kSuppressButtonsOnly);
            }
        }

        // 4. Per-frame ViceHook runner keyboard block (bit 1 = polled GetAsyncKeyState/GetKeyState ONLY;
        //    omits mouse bits 4/8 so Mouse camera orbit stays 100% free!)
        if (fn_vh_blk) {
            fn_vh_blk(1u);
        }

        // 5. Per-frame GTA VI native PAD::DISABLE_CONTROL_ACTION for all non-camera actions
        //    (covers Xbox XInput, PlayStation DualSense SDL3, triggers, left stick, and keyboard!)
        block_game_controls_frame();
    } else if (controls_locked_.load(std::memory_order_relaxed)) {
        if (we_set_xinput_suppress_ && fn_set_xi) {
            fn_set_xi(0);
            we_set_xinput_suppress_ = false;
        }
        if (we_set_input_capture_ && fn_capture) {
            fn_capture(0);
            we_set_input_capture_ = false;
        }
        if (we_set_menu_open_ && fn_menu) {
            fn_menu(0);
            we_set_menu_open_ = false;
        }
        controls_locked_.store(false, std::memory_order_relaxed);
    }
}

void StanceEngine::restore_active_steering_lock() {
    if (active_steer_modified_ && active_drive_hdl_) {
        auto it = stock_steer_by_drive_hdl_.find(active_drive_hdl_);
        if (it != stock_steer_by_drive_hdl_.end()) {
            gta6::seh_write_steering_lock(game_, active_drive_hdl_, it->second);
        }
        active_steer_modified_ = false;
    }
    active_drive_hdl_ = nullptr;
}

void StanceEngine::apply_steering_lock_for_current(void* wheel_mgr, const VehicleTuning& t) {
    void* dh = nullptr;
    float live_rad = 0.0f;
    if (!gta6::seh_read_steering_lock(game_, wheel_mgr, &dh, &live_rad) || !dh) {
        restore_active_steering_lock();
        std::lock_guard<std::mutex> lk(mtx_);
        cur_has_steer_lock_  = false;
        cur_stock_steer_deg_ = 0.0f;
        cur_live_steer_deg_  = 0.0f;
        return;
    }

    if (active_drive_hdl_ != nullptr && active_drive_hdl_ != dh) {
        restore_active_steering_lock();
    }

    auto it = stock_steer_by_drive_hdl_.find(dh);
    if (it == stock_steer_by_drive_hdl_.end()) {
        if (stock_steer_by_drive_hdl_.size() > 128) {
            stock_steer_by_drive_hdl_.clear();
        }
        stock_steer_by_drive_hdl_[dh] = live_rad;
        it = stock_steer_by_drive_hdl_.find(dh);
    }
    const float stock_rad = it->second;

    if (std::fabs(t.steering_lock_delta_deg) >= 0.05f) {
        float target_rad = clampf(stock_rad + (t.steering_lock_delta_deg * kDegToRad),
                                  12.0f * kDegToRad, 75.0f * kDegToRad);
        if (gta6::seh_write_steering_lock(game_, dh, target_rad)) {
            active_drive_hdl_      = dh;
            active_steer_modified_ = true;
            live_rad               = target_rad;
        }
    } else {
        if (active_steer_modified_ && active_drive_hdl_ == dh) {
            gta6::seh_write_steering_lock(game_, dh, stock_rad);
            active_steer_modified_ = false;
            live_rad               = stock_rad;
        } else {
            // Keep tracking live stock value cleanly
            live_rad = stock_rad;
        }
        active_drive_hdl_ = dh;
    }

    std::lock_guard<std::mutex> lk(mtx_);
    cur_has_steer_lock_  = true;
    cur_stock_steer_deg_ = stock_rad * kRadToDeg;
    cur_live_steer_deg_  = live_rad  * kRadToDeg;
}

bool StanceEngine::apply_tuning_live(
    void* veh_ptr,
    void* wheel_mgr,
    const VehicleStockSnapshot& stock,
    const VehicleTuning& t,
    bool refresh_visuals)
{
    if (!game_.verified || !veh_ptr || !wheel_mgr) return false;

    gta6::RawWheelState cur_wheels[16]{};
    int cur_count = gta6::seh_read_wheels(game_, wheel_mgr, cur_wheels, 16);
    if (cur_count <= 0) return false;

    const bool has_custom_dims = tuning_has_custom_dims(t);
    const bool need_dim_write  = has_custom_dims || stock.dims_modified;

    for (int i = 0; i < cur_count; ++i) {
        const gta6::RawWheelState& cw = cur_wheels[i];
        const gta6::RawWheelState& sw = (i < static_cast<int>(stock.wheels.size())) ? stock.wheels[i] : cw;
        const AxleTuning& ax = (cw.is_rear && !t.sync_axles) ? t.rear : t.front;

        // Scale relative to the car's actual equipped wheel baseline (preserves custom/22" aftermarket rims!)
        float base_tyre_r = sw.tyre_radius > 0.05f ? sw.tyre_radius : sw.stock_tyre_radius;
        float base_rim_r  = effective_base_rim_radius(sw);
        if (base_tyre_r < base_rim_r * 1.04f) base_tyre_r = base_rim_r * 1.04f;
        float base_tyre_w = sw.tyre_width  > 0.05f ? sw.tyre_width  : sw.stock_tyre_width;
        float base_vis_w  = sw.vis_width   > 0.05f ? sw.vis_width   : base_tyre_w;

        gta6::RawWheelApply apply{};
        apply.apply_wheel_dims = need_dim_write;
        apply.tyre_radius      = base_tyre_r * ax.wheel_size_scale;
        apply.rim_radius       = base_rim_r  * ax.rim_size_scale;
        if (apply.rim_radius > apply.tyre_radius * 0.96f) {
            apply.rim_radius = apply.tyre_radius * 0.96f;
        }
        apply.tyre_width      = base_tyre_w * ax.wheel_width_scale;
        apply.vis_width       = base_vis_w  * ax.wheel_width_scale;
        apply.track_offset    = sw.track_offset + ax.track_width_m;
        apply.hub_offset      = sw.hub_offset   + ax.hub_offset_m;
        apply.camber_rad      = sw.camber_rad   + (ax.camber_deg * kDegToRad);

        apply.susp_height     = sw.susp_height     + ax.ride_height_m;
        apply.hydraulic_raise = sw.hydraulic_raise + ax.air_ride_m;
        apply.extra_travel    = sw.extra_travel    + ax.travel_ext_m;
        apply.spring_delta    = sw.spring_delta    + ax.spring_stiff;
        apply.damping_scale   = sw.damping_scale   * ax.damping_scale;

        gta6::seh_apply_wheel(game_, cw.wheel_ptr, apply);
    }

    gta6::seh_refresh_vehicle(game_, veh_ptr, wheel_mgr, refresh_visuals, need_dim_write);
    return has_custom_dims;
}

void StanceEngine::on_tick(double dt_seconds) {
    // Tick toast countdown (zero-lock fast skip when no toast active)
    if (has_active_toast_.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (toast_timer_s_ > 0.0) {
            toast_timer_s_ = std::max(0.0, toast_timer_s_ - dt_seconds);
        }
        if (toast_timer_s_ <= 0.0) {
            toast_text_.clear();
            has_active_toast_.store(false, std::memory_order_relaxed);
        }
    }

    // Late target image / native resolution if needed
    if (!game_.verified && host_ && host_->target_image) {
        vise_target_image_info_v1 img{};
        img.size = sizeof(img);
        if (host_->target_image(host_->ctx, &img) == VISE_OK && img.base_address != 0) {
            char err[256] = {};
            if (gta6::verify_game_prologues(img.base_address, img.image_size, err, sizeof(err))) {
                game_.image_base = img.base_address;
                game_.image_size = img.image_size;
                game_.verified   = true;
                std::lock_guard<std::mutex> lk(mtx_);
                status_message_ = "GTA VI 1.0.2.1 verified (18/18 RVAs)";
            }
        }
    }
    if (!natives_resolved_) {
        resolve_natives();
    }
    if (!game_.verified || !natives_resolved_) {
        return;
    }

    // 1. Query player's active vehicle via VISE natives
    uint64_t ped_lo = 0, ped_hi = 0;
    uint64_t veh_lo = 0, veh_hi = 0;
    bool valid_veh = false;

    if (call_native_h(h_player_ped_id_, ped_lo, ped_hi)) {
        if (call_native_get_veh(ped_lo, ped_hi, false, veh_lo, veh_hi)) {
            bool exists = false, is_veh = false;
            if (call_native_h_to_b(h_does_entity_exist_, veh_lo, veh_hi, exists) && exists) {
                if (h_is_entity_vehicle_ == 0 ||
                    (call_native_h_to_b(h_is_entity_vehicle_, veh_lo, veh_hi, is_veh) && is_veh)) {
                    valid_veh = true;
                }
            }
        }
    }

    if (!valid_veh) {
        restore_active_steering_lock();
        has_susp_targets_ = false;
        susp_target_count_ = 0;
        has_brake_targets_ = false;
        brake_enforce_frames_ = 0;
        if (in_vehicle_atomic_.load(std::memory_order_relaxed)) {
            in_vehicle_atomic_.store(false, std::memory_order_relaxed);
            last_foot_veh_lo_  = 0;
            last_foot_veh_hi_  = 0;
            last_foot_veh_ptr_ = nullptr;
            post_exit_watch_s_ = 8.0; // Watch parked car for 8s after exit (catches VI Persistence exit sync!)
            last_veh_scan_s_   = 0.25;
            std::lock_guard<std::mutex> lk(mtx_);
            in_vehicle_ = false;
            cur_veh_ptr_ = nullptr;
            cur_wheel_mgr_ = nullptr;
            cur_handle_lo_ = 0;
            cur_handle_hi_ = 0;
            cur_plate_.clear();
            cur_has_steer_lock_ = false;
            cur_stock_steer_deg_ = 0.0f;
            cur_live_steer_deg_ = 0.0f;
            live_wheels_.clear();
            dirty_apply_ = false;
            pending_reset_ = false;
            pending_settle_ = false;
            pending_fix_tyres_ = false;
            pending_work_atomic_.store(false, std::memory_order_relaxed);
        }
        if (post_exit_watch_s_ > 0.0) {
            post_exit_watch_s_ = std::max(0.0, post_exit_watch_s_ - dt_seconds);
        }
        // Periodically check player's last/personal vehicle while on foot so saved cars
        // get their stance restored right away after loading a save, returning, or exiting a persisted car.
        const bool watching_exit = (post_exit_watch_s_ > 0.0);
        if (has_car_presets_to_apply_.load(std::memory_order_relaxed) || watching_exit) {
            const double scan_period = watching_exit ? 0.50 : 1.0;
            last_veh_scan_s_ += dt_seconds;
            if (last_veh_scan_s_ >= scan_period && (ped_lo != 0 || ped_hi != 0)) {
                last_veh_scan_s_ = 0.0;
                maybe_auto_apply_last_vehicle(ped_lo, ped_hi);
            }
        }
        return;
    }

    // 2. Resolve CVehicle* and CVehicleWheelManagerComponent*
    void* veh_ptr   = gta6::seh_resolve_vehicle(game_, veh_lo, veh_hi);
    void* wheel_mgr = veh_ptr ? gta6::seh_get_wheel_manager(game_, veh_ptr) : nullptr;
    if (!veh_ptr || !wheel_mgr) {
        in_vehicle_atomic_.store(false, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lk(mtx_);
        in_vehicle_ = false;
        cur_veh_ptr_ = nullptr;
        cur_wheel_mgr_ = nullptr;
        live_wheels_.clear();
        return;
    }

    in_vehicle_atomic_.store(true, std::memory_order_relaxed);

    // Fast path: when menu is closed, same vehicle, no pending commands, and watchdog hasn't ticked,
    // still hold custom ride height / air-ride against GTA VI's built-in 60 Hz air-suspension controller
    // (zero-lock, ~30ns float compare, zero writes if nothing drifted!), then skip full struct reads.
    bool same_veh = (veh_ptr == cur_veh_ptr_ && wheel_mgr == cur_wheel_mgr_ &&
                     veh_lo == cur_handle_lo_ && veh_hi == cur_handle_hi_);
    if (!same_veh) {
        restore_active_steering_lock();
        has_susp_targets_ = false;
        susp_target_count_ = 0;
        has_brake_targets_ = false;
        brake_enforce_frames_ = 0;
    } else {
        if (has_susp_targets_) {
            gta6::seh_enforce_suspension(game_, wheel_mgr, target_susp_height_, target_hydro_raise_, susp_target_count_);
        }
        if (has_brake_targets_ && brake_enforce_frames_ > 0) {
            --brake_enforce_frames_;
            gta6::seh_apply_brake_scales(game_, veh_ptr, wheel_mgr, active_brake_base_, true,
                target_f_disc_scale_, target_r_disc_scale_, target_f_caliper_scale_, target_r_caliper_scale_,
                active_brake_stock_, active_brake_stock_n_);
        }
    }

    bool menu_open = menu_open_hint_.load(std::memory_order_relaxed);
    watchdog_accum_s_ += dt_seconds;
    plate_refresh_s_  += dt_seconds;

    if (same_veh && !menu_open && watchdog_accum_s_ < 0.50 &&
        !pending_work_atomic_.load(std::memory_order_acquire)) {
        return;
    }

    uint32_t model_hash = cur_model_hash_;
    std::string plate = cur_plate_;
    if (!same_veh || model_hash == 0) {
        call_native_h_to_u32(h_get_entity_model_, veh_lo, veh_hi, model_hash);
    }
    if (!same_veh || plate_refresh_s_ >= 2.0) {
        plate_refresh_s_ = 0.0;
        char plate_buf[9] = {};
        if (gta6::seh_read_vehicle_plate(game_, veh_ptr, plate_buf)) {
            plate.assign(plate_buf);
        } else {
            plate.clear();
        }
    }
    std::string car_key = make_car_key(model_hash, plate);

    gta6::RawWheelState raw_wheels[16]{};
    int wheel_count = gta6::seh_read_wheels(game_, wheel_mgr, raw_wheels, 16);
    if (wheel_count <= 0) {
        in_vehicle_atomic_.store(false, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lk(mtx_);
        in_vehicle_ = false;
        cur_veh_ptr_ = nullptr;
        cur_wheel_mgr_ = nullptr;
        live_wheels_.clear();
        return;
    }
    gta6::seh_read_draw_handler_scales(game_, veh_ptr, wheel_mgr, raw_wheels, wheel_count);

    // 3. Synchronize vehicle entry, stock snapshot, and pending actions
    bool do_apply = false;
    bool do_visuals = false;
    bool do_reset = false;
    bool do_settle = false;
    bool do_fix = false;
    VehicleStockSnapshot stock_copy{};
    VehicleTuning tuning_copy{};

    {
        std::lock_guard<std::mutex> lk(mtx_);
        bool switched_vehicle = (veh_ptr != cur_veh_ptr_);

        in_vehicle_    = true;
        cur_handle_lo_ = veh_lo;
        cur_handle_hi_ = veh_hi;
        cur_veh_ptr_   = veh_ptr;
        cur_wheel_mgr_ = wheel_mgr;
        cur_model_hash_= model_hash;
        cur_plate_     = plate;

        live_wheels_.assign(raw_wheels, raw_wheels + wheel_count);

        // Capture stock baseline the very first time we see this CVehicle* (or if model/plate changed at reused address)
        auto it_stock = stock_by_veh_.find(veh_ptr);
        if (it_stock == stock_by_veh_.end() ||
            it_stock->second.model_hash != model_hash ||
            it_stock->second.plate != plate ||
            static_cast<int>(it_stock->second.wheels.size()) != wheel_count) {
            if (stock_by_veh_.size() > 64) {
                stock_by_veh_.clear();
                tuning_by_veh_.clear();
            }
            VehicleStockSnapshot snap{};
            snap.vehicle_ptr     = veh_ptr;
            snap.model_hash      = model_hash;
            snap.plate           = plate;
            snap.dims_modified   = false;
            snap.brakes_modified = false;
            gta6::seh_read_brake_baseline(game_, veh_ptr, snap.brake_baseline);
            snap.wheels.assign(raw_wheels, raw_wheels + wheel_count);
            stock_by_veh_[veh_ptr] = snap;

            // Priority 1: Exact specific car match (model + license plate)
            auto it_cp = (!car_key.empty()) ? car_presets_.find(car_key) : car_presets_.end();
            auto it_mp = model_presets_.find(model_hash);
            if (auto_apply_cars_ && it_cp != car_presets_.end()) {
                tuning_by_veh_[veh_ptr] = it_cp->second;
                cur_tuning_ = it_cp->second;
                if (!is_tuning_stock(cur_tuning_)) {
                    dirty_apply_ = true;
                    dirty_visuals_ = true;
                    toast_text_ = "Loaded saved stance for car [" + plate + "]";
                    toast_timer_s_ = 2.4;
                    has_active_toast_.store(true, std::memory_order_relaxed);
                }
            } else if (auto_apply_models_ && it_mp != model_presets_.end()) {
                tuning_by_veh_[veh_ptr] = it_mp->second;
                cur_tuning_ = it_mp->second;
                if (!is_tuning_stock(cur_tuning_)) {
                    dirty_apply_ = true;
                    dirty_visuals_ = true;
                    toast_text_ = "Auto-applied saved model stance";
                    toast_timer_s_ = 2.4;
                    has_active_toast_.store(true, std::memory_order_relaxed);
                }
            } else {
                tuning_by_veh_[veh_ptr] = VehicleTuning{};
                cur_tuning_ = VehicleTuning{};
            }
        } else if (switched_vehicle) {
            auto it_t = tuning_by_veh_.find(veh_ptr);
            if (it_t != tuning_by_veh_.end()) {
                cur_tuning_ = it_t->second;
                if (!is_tuning_stock(cur_tuning_)) {
                    dirty_apply_ = true;
                    dirty_visuals_ = true;
                }
            } else {
                cur_tuning_ = VehicleTuning{};
            }
        }

        cur_stock_wheels_ = stock_by_veh_[veh_ptr].wheels;

        // All-wheel drift watchdog & mod-shop / persistence-mod compatibility:
        // - If this vehicle has NO active VIStancer edits (stock tuning), NEVER overwrite it;
        //   instead refresh the stock snapshot so mod-shop upgrades (e.g. Off-Road Lift Kits,
        //   new tyres/rims) are respected cleanly as the new baseline.
        // - If VIStancer edits ARE active, detect both mod-shop wheel swaps AND any wheel/fitment
        //   reset (camber, track width, hub offset, rim size, width, radius, height, air-ride)
        //   caused by persistence mods (e.g. VI Persistence 60 cars) or repairs.
        if (watchdog_accum_s_ >= 0.50 && !dirty_apply_ && !pending_reset_) {
            watchdog_accum_s_ = 0.0;
            if (is_tuning_stock(cur_tuning_)) {
                stock_by_veh_[veh_ptr].wheels = live_wheels_;
                cur_stock_wheels_ = live_wheels_;
            } else {
                auto& stock_vec = stock_by_veh_[veh_ptr].wheels;
                const int check_n = std::min(static_cast<int>(stock_vec.size()),
                                             static_cast<int>(live_wheels_.size()));
                for (int i = 0; i < check_n; ++i) {
                    auto& sw = stock_vec[i];
                    const auto& lw = live_wheels_[i];
                    const AxleTuning& ax = (lw.is_rear && !cur_tuning_.sync_axles) ? cur_tuning_.rear : cur_tuning_.front;

                    // If user left wheel/rim/width scale at 100%, adopt any external mod-shop or
                    // aftermarket rim change (e.g. equipping 22" rims) as the new baseline instead of shrinking it!
                    if (std::fabs(ax.wheel_size_scale - 1.0f) < 0.005f &&
                        std::fabs(lw.tyre_radius - sw.tyre_radius) > 0.006f && lw.tyre_radius > 0.05f) {
                        sw.tyre_radius = lw.tyre_radius;
                    }
                    if (std::fabs(ax.rim_size_scale - 1.0f) < 0.005f &&
                        std::fabs(lw.rim_radius - sw.rim_radius) > 0.006f && lw.rim_radius > 0.04f) {
                        sw.rim_radius = lw.rim_radius;
                    }
                    if (std::fabs(ax.wheel_width_scale - 1.0f) < 0.005f &&
                        (std::fabs(lw.tyre_width - sw.tyre_width) > 0.006f ||
                         std::fabs(lw.vis_width  - sw.vis_width)  > 0.006f) && lw.tyre_width > 0.05f) {
                        sw.tyre_width = lw.tyre_width;
                        sw.vis_width  = lw.vis_width;
                    }

                    if (std::fabs(lw.stock_tyre_radius - sw.stock_tyre_radius) > 0.005f ||
                        std::fabs(lw.stock_rim_radius  - sw.stock_rim_radius)  > 0.005f ||
                        std::fabs(lw.stock_tyre_width  - sw.stock_tyre_width)  > 0.005f) {
                        sw.stock_tyre_radius = lw.stock_tyre_radius;
                        sw.stock_rim_radius  = lw.stock_rim_radius;
                        sw.stock_tyre_width  = lw.stock_tyre_width;
                        sw.stock_vis_width   = lw.stock_vis_width;
                        sw.tyre_radius       = lw.tyre_radius;
                        sw.rim_radius        = lw.rim_radius;
                        sw.tyre_width        = lw.tyre_width;
                        sw.vis_width         = lw.vis_width;
                        dirty_apply_   = true;
                        dirty_visuals_ = true;
                    }
                }
                bool vis_drift = false;
                if (wheels_drifted_from_tuning(stock_vec, live_wheels_.data(),
                                               static_cast<int>(live_wheels_.size()), cur_tuning_, vis_drift)) {
                    dirty_apply_ = true;
                    if (vis_drift) dirty_visuals_ = true;
                }
                if (cur_tuning_.custom_brakes && has_brake_targets_ && brake_enforce_frames_ == 0) {
                    brake_enforce_frames_ = 1;
                }
                cur_stock_wheels_ = stock_vec;
            }
        }

        do_reset   = pending_reset_;   pending_reset_ = false;
        do_apply   = dirty_apply_;     dirty_apply_ = false;
        do_visuals = dirty_visuals_;   dirty_visuals_ = false;
        do_settle  = pending_settle_;  pending_settle_ = false;
        do_fix     = pending_fix_tyres_; pending_fix_tyres_ = false;
        pending_work_atomic_.store(false, std::memory_order_relaxed);

        if (do_reset) {
            cur_tuning_ = VehicleTuning{};
            tuning_by_veh_[veh_ptr] = cur_tuning_;
        } else if (do_apply) {
            tuning_by_veh_[veh_ptr] = cur_tuning_;
        }

        stock_copy  = stock_by_veh_[veh_ptr];
        tuning_copy = cur_tuning_;
    }

    // 4. Execute engine updates outside mutex!
    if (do_reset) {
        has_susp_targets_ = false;
        susp_target_count_ = 0;
        has_brake_targets_ = false;
        brake_enforce_frames_ = 0;
        const bool reset_dims   = stock_copy.dims_modified;
        const bool reset_brakes = stock_copy.brakes_modified;
        for (int i = 0; i < wheel_count && i < static_cast<int>(stock_copy.wheels.size()); ++i) {
            gta6::seh_reset_wheel_stock(game_, raw_wheels[i].wheel_ptr, stock_copy.wheels[i], reset_dims);
        }
        gta6::seh_refresh_vehicle(game_, veh_ptr, wheel_mgr, true, reset_dims);
        apply_steering_lock_for_current(wheel_mgr, tuning_copy);
        if (reset_brakes) {
            gta6::seh_apply_brake_scales(game_, veh_ptr, wheel_mgr, stock_copy.brake_baseline, false,
                1.0f, 1.0f, 1.0f, 1.0f, stock_copy.wheels.data(), static_cast<int>(stock_copy.wheels.size()));
        }
        {
            std::lock_guard<std::mutex> lk(mtx_);
            auto it_s = stock_by_veh_.find(veh_ptr);
            if (it_s != stock_by_veh_.end()) {
                it_s->second.dims_modified   = false;
                it_s->second.brakes_modified = false;
            }
        }
        call_native_activate_physics(veh_lo, veh_hi);
        call_native_settle(veh_lo, veh_hi);
    } else if (do_apply) {
        // If wheel radius is jumping upward significantly (e.g. applying Donk / Off-Road / Squat preset),
        // gently nudge vehicle Z up by the exact radius growth so expanding phBoundDisc colliders kiss
        // the pavement cleanly instead of penetrating the road and launching/bouncing the car!
        float max_radius_jump = 0.0f;
        for (int i = 0; i < wheel_count; ++i) {
            const auto& cw = raw_wheels[i];
            const auto& sw = (i < static_cast<int>(stock_copy.wheels.size())) ? stock_copy.wheels[i] : cw;
            const AxleTuning& ax = (cw.is_rear && !tuning_copy.sync_axles) ? tuning_copy.rear : tuning_copy.front;
            float base_tyre_r = sw.tyre_radius > 0.05f ? sw.tyre_radius : sw.stock_tyre_radius;
            float target_r    = base_tyre_r * ax.wheel_size_scale;
            float jump        = target_r - cw.tyre_radius;
            if (jump > max_radius_jump) max_radius_jump = jump;
        }
        if (max_radius_jump > 0.025f) {
            call_native_nudge_z(veh_lo, veh_hi, clampf(max_radius_jump + 0.015f, 0.02f, 0.28f));
        }

        call_native_allow_clearance(veh_lo, veh_hi);
        bool now_custom_dims = apply_tuning_live(veh_ptr, wheel_mgr, stock_copy, tuning_copy, do_visuals);
        apply_steering_lock_for_current(wheel_mgr, tuning_copy);

        // Apply or restore independent brake disc & caliper scales
        const bool want_brakes = tuning_copy.custom_brakes;
        if (want_brakes || stock_copy.brakes_modified) {
            // Re-read baseline lazily if attachments finished streaming in after initial entry
            if (!stock_copy.brake_baseline.valid) {
                gta6::seh_read_brake_baseline(game_, veh_ptr, stock_copy.brake_baseline);
                std::lock_guard<std::mutex> lk(mtx_);
                auto it_s = stock_by_veh_.find(veh_ptr);
                if (it_s != stock_by_veh_.end()) it_s->second.brake_baseline = stock_copy.brake_baseline;
            }
            const float fd = tuning_copy.front.brake_disc_scale;
            const float rd = tuning_copy.sync_axles ? fd : tuning_copy.rear.brake_disc_scale;
            const float fc = tuning_copy.front.brake_caliper_scale;
            const float rc = tuning_copy.sync_axles ? fc : tuning_copy.rear.brake_caliper_scale;
            gta6::seh_apply_brake_scales(game_, veh_ptr, wheel_mgr, stock_copy.brake_baseline, want_brakes,
                fd, rd, fc, rc, stock_copy.wheels.data(), static_cast<int>(stock_copy.wheels.size()));
            if (want_brakes && stock_copy.brake_baseline.valid) {
                has_brake_targets_      = true;
                brake_enforce_frames_   = 10; // Hold across async DrawHandler_MarkDirty rebuild frames
                target_f_disc_scale_    = fd;
                target_r_disc_scale_    = rd;
                target_f_caliper_scale_ = fc;
                target_r_caliper_scale_ = rc;
                active_brake_base_      = stock_copy.brake_baseline;
                active_brake_stock_n_   = std::min(static_cast<int>(stock_copy.wheels.size()), 16);
                for (int i = 0; i < active_brake_stock_n_; ++i) active_brake_stock_[i] = stock_copy.wheels[i];
            } else {
                has_brake_targets_    = false;
                brake_enforce_frames_ = 0;
            }
        }

        {
            std::lock_guard<std::mutex> lk(mtx_);
            auto it_s = stock_by_veh_.find(veh_ptr);
            if (it_s != stock_by_veh_.end()) {
                it_s->second.dims_modified   = now_custom_dims;
                it_s->second.brakes_modified = want_brakes;
            }
        }
        // Wake sleeping rigid-body physics so Ride Height / suspension / wheel edits animate live immediately!
        call_native_activate_physics(veh_lo, veh_hi);

        // Cache per-wheel suspension targets for lightweight 60 Hz air-suspension hold
        const bool custom_susp =
            std::fabs(tuning_copy.front.ride_height_m) > 0.0005f ||
            std::fabs(tuning_copy.front.air_ride_m)    > 0.0005f ||
            std::fabs(tuning_copy.rear.ride_height_m)  > 0.0005f ||
            std::fabs(tuning_copy.rear.air_ride_m)     > 0.0005f;
        if (custom_susp && wheel_count > 0) {
            const int n = std::min(wheel_count, 16);
            susp_target_count_ = n;
            for (int i = 0; i < n; ++i) {
                const auto& cw = raw_wheels[i];
                const auto& sw = (i < static_cast<int>(stock_copy.wheels.size())) ? stock_copy.wheels[i] : cw;
                const AxleTuning& ax = (cw.is_rear && !tuning_copy.sync_axles) ? tuning_copy.rear : tuning_copy.front;
                target_susp_height_[i] = sw.susp_height     + ax.ride_height_m;
                target_hydro_raise_[i] = sw.hydraulic_raise + ax.air_ride_m;
            }
            has_susp_targets_ = true;
        } else {
            has_susp_targets_ = false;
            susp_target_count_ = 0;
        }
    } else if (!same_veh) {
        // Vehicle just entered with stock tuning: populate DriveHandlingData steering telemetry cleanly
        apply_steering_lock_for_current(wheel_mgr, tuning_copy);
    }

    if (do_fix) {
        call_native_fix_tyres(veh_lo, veh_hi, wheel_count);
    }
    if (do_settle || do_fix) {
        float growth = compute_max_tyre_growth(stock_copy.wheels, tuning_copy);
        float lift_z = clampf(0.18f + growth, 0.18f, 0.85f);
        call_native_lift_and_settle(veh_lo, veh_hi, lift_z);
    }
}

UiTelemetrySnapshot StanceEngine::snapshot_for_ui() const {
    std::lock_guard<std::mutex> lk(mtx_);
    UiTelemetrySnapshot snap{};
    snap.bridge_ready      = game_.verified && natives_resolved_;
    snap.in_vehicle        = in_vehicle_;
    snap.model_hash        = cur_model_hash_;
    std::snprintf(snap.plate, sizeof(snap.plate), "%s", cur_plate_.c_str());
    snap.wheel_count       = static_cast<int>(live_wheels_.size());
    for (const auto& w : live_wheels_) {
        if (w.is_rear) ++snap.rear_count;
        else           ++snap.front_count;
    }
    std::string ck = make_car_key(cur_model_hash_, cur_plate_);
    snap.has_car_preset    = (!ck.empty() && car_presets_.count(ck) > 0);
    snap.has_model_preset  = (cur_model_hash_ != 0 && model_presets_.count(cur_model_hash_) > 0);
    snap.auto_apply_cars    = auto_apply_cars_;
    snap.auto_apply_models  = auto_apply_models_;
    snap.lock_sidewall      = lock_sidewall_;
    snap.auto_match_damping = auto_match_damping_;
    snap.lock_controls      = lock_controls_;
    snap.controls_locked   = controls_locked_.load(std::memory_order_relaxed);
    snap.advanced_mode     = advanced_mode_;
    snap.menu_pos_right    = menu_pos_right_;
    snap.accent_color      = accent_color_;
    snap.menu_key          = menu_key_;
    snap.pad_menu_bind     = pad_menu_bind_;
    std::snprintf(snap.status_message, sizeof(snap.status_message), "%s", status_message_.c_str());
    snap.toast_timer_s     = toast_timer_s_;
    std::snprintf(snap.toast_text, sizeof(snap.toast_text), "%s", toast_text_.c_str());
    snap.tuning            = cur_tuning_;
    snap.has_steer_lock    = cur_has_steer_lock_;
    snap.stock_steer_deg   = cur_stock_steer_deg_;
    snap.live_steer_deg    = cur_live_steer_deg_;
    snap.live_wheel_count  = std::min(static_cast<int>(live_wheels_.size()), 16);
    for (int i = 0; i < snap.live_wheel_count; ++i) snap.live_wheels[i] = live_wheels_[i];
    snap.stock_wheel_count = std::min(static_cast<int>(cur_stock_wheels_.size()), 16);
    for (int i = 0; i < snap.stock_wheel_count; ++i) snap.stock_wheels[i] = cur_stock_wheels_[i];
    for (int i = 0; i < 5; ++i) snap.custom_slot_used[i] = custom_slot_used_[i];
    return snap;
}

void StanceEngine::set_tuning(const VehicleTuning& t, bool mark_dirty) {
    std::lock_guard<std::mutex> lk(mtx_);
    cur_tuning_ = t;
    if (cur_tuning_.sync_axles) {
        cur_tuning_.rear = cur_tuning_.front;
    }
    if (mark_dirty) {
        dirty_apply_ = true;
        dirty_visuals_ = true;
        pending_work_atomic_.store(true, std::memory_order_release);
    }
}

void StanceEngine::apply_builtin_preset(int index) {
    int count = 0;
    const NamedPreset* presets = builtin_presets(&count);
    if (index < 0 || index >= count) return;
    if (index == 0) {
        reset_current_to_stock();
        return;
    }
    {
        std::lock_guard<std::mutex> lk(mtx_);
        cur_tuning_ = presets[index].tuning;
        dirty_apply_ = true;
        dirty_visuals_ = true;
        pending_work_atomic_.store(true, std::memory_order_release);
        toast_text_ = std::string("Applied preset: ") + presets[index].name;
        toast_timer_s_ = 2.4;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
}

void StanceEngine::reset_current_to_stock() {
    std::lock_guard<std::mutex> lk(mtx_);
    pending_reset_ = true;
    pending_work_atomic_.store(true, std::memory_order_release);
    toast_text_ = "Restored stock suspension & wheels";
    toast_timer_s_ = 2.4;
    has_active_toast_.store(true, std::memory_order_relaxed);
}

void StanceEngine::settle_vehicle_on_ground() {
    std::lock_guard<std::mutex> lk(mtx_);
    pending_settle_ = true;
    pending_work_atomic_.store(true, std::memory_order_release);
    toast_text_ = "Settled vehicle on ground";
    toast_timer_s_ = 1.8;
    has_active_toast_.store(true, std::memory_order_relaxed);
}

void StanceEngine::repair_and_clean_wheels() {
    std::lock_guard<std::mutex> lk(mtx_);
    pending_fix_tyres_ = true;
    dirty_apply_ = true;
    dirty_visuals_ = true;
    pending_work_atomic_.store(true, std::memory_order_release);
    toast_text_ = "Repaired tyres & refreshed stance";
    toast_timer_s_ = 2.0;
    has_active_toast_.store(true, std::memory_order_relaxed);
}

void StanceEngine::save_car_preset() {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (cur_model_hash_ == 0 || !in_vehicle_) {
            toast_text_ = "Enter a vehicle first to save for this car";
            toast_timer_s_ = 2.2;
            has_active_toast_.store(true, std::memory_order_relaxed);
            return;
        }
        std::string ck = make_car_key(cur_model_hash_, cur_plate_);
        if (ck.empty()) {
            toast_text_ = "This vehicle has no license plate - use Model Preset";
            toast_timer_s_ = 2.6;
            has_active_toast_.store(true, std::memory_order_relaxed);
            return;
        }
        car_presets_[ck] = cur_tuning_;
        update_auto_apply_flag_locked();
        toast_text_ = "Saved stance to THIS car [" + cur_plate_ + "]";
        toast_timer_s_ = 2.6;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_presets_ini();
}

void StanceEngine::delete_car_preset() {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        std::string ck = make_car_key(cur_model_hash_, cur_plate_);
        if (ck.empty() || car_presets_.erase(ck) == 0) {
            toast_text_ = "No saved preset for this specific car";
            toast_timer_s_ = 2.0;
            has_active_toast_.store(true, std::memory_order_relaxed);
            return;
        }
        update_auto_apply_flag_locked();
        toast_text_ = "Deleted saved preset for car [" + cur_plate_ + "]";
        toast_timer_s_ = 2.4;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_presets_ini();
}

void StanceEngine::save_model_preset() {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (cur_model_hash_ == 0) {
            toast_text_ = "Enter a vehicle first to save model preset";
            toast_timer_s_ = 2.2;
            has_active_toast_.store(true, std::memory_order_relaxed);
            return;
        }
        model_presets_[cur_model_hash_] = cur_tuning_;
        char buf[96];
        std::snprintf(buf, sizeof(buf), "Saved auto-preset for model 0x%08X", cur_model_hash_);
        toast_text_ = buf;
        toast_timer_s_ = 2.6;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_presets_ini();
}

void StanceEngine::delete_model_preset() {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (cur_model_hash_ == 0 || model_presets_.erase(cur_model_hash_) == 0) {
            toast_text_ = "No saved preset for this vehicle model";
            toast_timer_s_ = 2.0;
            has_active_toast_.store(true, std::memory_order_relaxed);
            return;
        }
        toast_text_ = "Deleted saved preset for this vehicle model";
        toast_timer_s_ = 2.4;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_presets_ini();
}

void StanceEngine::save_custom_slot(int slot_idx) {
    if (slot_idx < 0 || slot_idx >= 5) return;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        custom_slots_[slot_idx] = cur_tuning_;
        custom_slot_used_[slot_idx] = true;
        toast_text_ = "Saved to Custom Slot " + std::to_string(slot_idx + 1);
        toast_timer_s_ = 2.2;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_presets_ini();
}

void StanceEngine::load_custom_slot(int slot_idx) {
    if (slot_idx < 0 || slot_idx >= 5) return;
    std::lock_guard<std::mutex> lk(mtx_);
    if (!custom_slot_used_[slot_idx]) {
        toast_text_ = "Custom Slot " + std::to_string(slot_idx + 1) + " is empty";
        toast_timer_s_ = 2.0;
        has_active_toast_.store(true, std::memory_order_relaxed);
        return;
    }
    cur_tuning_ = custom_slots_[slot_idx];
    dirty_apply_ = true;
    dirty_visuals_ = true;
    pending_work_atomic_.store(true, std::memory_order_release);
    toast_text_ = "Loaded Custom Slot " + std::to_string(slot_idx + 1);
    toast_timer_s_ = 2.2;
    has_active_toast_.store(true, std::memory_order_relaxed);
}

void StanceEngine::set_auto_apply_cars(bool enabled) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        auto_apply_cars_ = enabled;
        update_auto_apply_flag_locked();
    }
    save_config_ini();
}

void StanceEngine::set_auto_apply_models(bool enabled) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        auto_apply_models_ = enabled;
    }
    save_config_ini();
}

void StanceEngine::set_lock_sidewall(bool enabled) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        lock_sidewall_ = enabled;
    }
    save_config_ini();
}

void StanceEngine::set_auto_match_damping(bool enabled) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        auto_match_damping_ = enabled;
        toast_text_ = enabled ? "Auto-Match Shock Damping: ON" : "Auto-Match Shock Damping: OFF (manual)";
        toast_timer_s_ = 2.0;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_config_ini();
}

void StanceEngine::set_lock_controls(bool enabled) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        lock_controls_ = enabled;
        lock_controls_atomic_.store(enabled, std::memory_order_relaxed);
        toast_text_ = enabled ? "Game controls LOCKED while menu is open" : "Game controls UNLOCKED while menu is open";
        toast_timer_s_ = 2.0;
        has_active_toast_.store(true, std::memory_order_relaxed);
    }
    save_config_ini();
}

void StanceEngine::show_toast(const std::string& msg, double duration_s) {
    std::lock_guard<std::mutex> lk(mtx_);
    toast_text_ = msg;
    toast_timer_s_ = duration_s;
    has_active_toast_.store(duration_s > 0.0 && !msg.empty(), std::memory_order_relaxed);
}

void StanceEngine::load_config_ini() {
    std::ifstream in(config_path_);
    if (!in.is_open()) {
        save_config_ini(false);
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        if (k == "menu_key") {
            menu_key_ = parse_hotkey_string(v, menu_key_);
        } else if (k == "pad_menu_bind") {
            pad_menu_bind_ = parse_pad_binding(v, pad_menu_bind_);
        } else if (k == "toggle_vk") {
            unsigned long vk = std::strtoul(v.c_str(), nullptr, 0);
            if (vk >= 0x08 && vk <= 0xFE) menu_key_ = { static_cast<uint32_t>(vk), MOD_NONE };
        } else if (k == "accent_color") {
            accent_color_ = parse_accent_color(v, accent_color_);
        } else if (k == "overlay_mode") {
            if (v == "vise_hud" || v == "dx12" || v == "inprocess" || v == "internal") {
                overlay_mode_ = OverlayMode::ViseHud;
            } else {
                overlay_mode_ = OverlayMode::External;
            }
        } else if (k == "auto_apply_cars") {
            auto_apply_cars_ = (v == "1" || v == "true" || v == "True");
        } else if (k == "auto_apply_models") {
            auto_apply_models_ = (v == "1" || v == "true" || v == "True");
        } else if (k == "lock_sidewall") {
            lock_sidewall_ = (v == "1" || v == "true" || v == "True");
        } else if (k == "auto_match_damping") {
            auto_match_damping_ = (v == "1" || v == "true" || v == "True");
        } else if (k == "lock_controls") {
            lock_controls_ = (v == "1" || v == "true" || v == "True");
        } else if (k == "ui_mode") {
            advanced_mode_ = (v == "advanced" || v == "Advanced" || v == "ADVANCED" || v == "1" || v == "true");
            advanced_mode_atomic_.store(advanced_mode_, std::memory_order_relaxed);
        } else if (k == "menu_position") {
            menu_pos_right_ = (v == "right" || v == "Right" || v == "RIGHT" || v == "top_right" || v == "1");
            menu_pos_right_atomic_.store(menu_pos_right_, std::memory_order_relaxed);
        } else if (k == "last_tab") {
            int lt = std::atoi(v.c_str());
            if (lt >= 0 && lt < 6) {
                last_tab_ = lt;
                last_tab_atomic_.store(lt, std::memory_order_relaxed);
            }
        } else if (k == "last_basic_tab") {
            int bt = std::atoi(v.c_str());
            if (bt >= 0 && bt < 2) {
                last_basic_tab_ = bt;
                last_basic_tab_atomic_.store(bt, std::memory_order_relaxed);
            }
        }
    }
}

HotkeyBinding StanceEngine::menu_key() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return menu_key_;
}

void StanceEngine::set_menu_key(HotkeyBinding b) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        menu_key_ = b;
    }
    save_config_ini(true);
    show_toast("Menu Hotkey set to " + format_hotkey(b), 2.4);
}

PadBinding StanceEngine::pad_menu_bind() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return pad_menu_bind_;
}

void StanceEngine::set_pad_menu_bind(PadBinding b) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        pad_menu_bind_ = b;
        pad_bind_atomic_.store(b.mask, std::memory_order_relaxed);
    }
    save_config_ini(true);
    show_toast("Controller Bind set to " + format_pad_binding(b), 2.4);
}

void StanceEngine::cycle_pad_menu_bind(int dir) {
    PadBinding next{};
    {
        std::lock_guard<std::mutex> lk(mtx_);
        next = cycle_pad_preset(pad_menu_bind_, dir);
        pad_menu_bind_ = next;
        pad_bind_atomic_.store(next.mask, std::memory_order_relaxed);
    }
    save_config_ini(true);
    show_toast("Controller Bind: " + format_pad_binding(next), 2.0);
}

AccentColor StanceEngine::accent_color() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return accent_color_;
}

void StanceEngine::cycle_accent_color(int dir) {
    AccentColor next = AccentColor::Magenta;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        int n = static_cast<int>(AccentColor::Count);
        next = static_cast<AccentColor>((static_cast<int>(accent_color_) + dir + n) % n);
        accent_color_ = next;
    }
    save_config_ini(true);
    show_toast(std::string("Accent: ") + accent_info(next).name, 1.8);
}

void StanceEngine::set_advanced_mode(bool adv) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        advanced_mode_ = adv;
        advanced_mode_atomic_.store(adv, std::memory_order_relaxed);
    }
    save_config_ini(true);
    show_toast(adv ? "UI Mode: Advanced (all per-axle tabs)" : "UI Mode: Basic (Quick Tune)", 2.0);
}

void StanceEngine::toggle_advanced_mode() {
    set_advanced_mode(!advanced_mode());
}

void StanceEngine::set_menu_pos_right(bool right) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        menu_pos_right_ = right;
        menu_pos_right_atomic_.store(right, std::memory_order_relaxed);
    }
    save_config_ini(true);
    show_toast(right ? "Menu Position: Top-Right" : "Menu Position: Top-Left", 1.8);
}

void StanceEngine::toggle_menu_pos() {
    set_menu_pos_right(!menu_pos_right());
}

void StanceEngine::set_last_tabs(int adv_tab, int basic_tab) {
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (adv_tab >= 0 && adv_tab < 6 && adv_tab != last_tab_) {
            last_tab_ = adv_tab;
            last_tab_atomic_.store(adv_tab, std::memory_order_relaxed);
            changed = true;
        }
        if (basic_tab >= 0 && basic_tab < 2 && basic_tab != last_basic_tab_) {
            last_basic_tab_ = basic_tab;
            last_basic_tab_atomic_.store(basic_tab, std::memory_order_relaxed);
            changed = true;
        }
    }
    if (changed) {
        save_config_ini(true);
    }
}

void StanceEngine::save_config_ini(bool async) {
    std::ostringstream out;
    std::string path;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        path = config_path_;
        out << "# VIStancer v1.5.0 by Bepsi (GTA VI 1.0.2.1 / VISE)\n";
        out << "# Independent mod - not affiliated with the original VStancer team.\n";
        out << "[vistancer]\n";
        out << "# Menu mode: basic (Quick Tune) or advanced (all per-axle tabs)\n";
        out << "ui_mode = " << (advanced_mode_ ? "advanced" : "basic") << "\n";
        out << "# Menu screen position: left (Top-Left) or right (Top-Right)\n";
        out << "menu_position = " << (menu_pos_right_ ? "right" : "left") << "\n";
        out << "# Last opened tab index (auto-saved across game restarts)\n";
        out << "last_tab = " << last_tab_ << "\n";
        out << "last_basic_tab = " << last_basic_tab_ << "\n";
        out << "# Menu open/close keyboard hotkey (rebindable live inside SETTINGS tab; e.g. Ctrl+[, F7, Ctrl+F7)\n";
        out << "menu_key = " << format_hotkey(menu_key_) << "\n";
        out << "# Controller open/close combo (rebindable live in SETTINGS; e.g. LB+Down, RB+Left, LB+RB, L3+R3, Disabled)\n";
        out << "pad_menu_bind = " << format_pad_binding(pad_menu_bind_) << "\n";
        out << "# UI accent colour: cyan | magenta | amber | white | mint | red | blue | violet\n";
        out << "accent_color = " << accent_info(accent_color_).token << "\n";
        out << "# Overlay backend: external (recommended, Frame-Gen safe) or vise_hud (in-process DX12)\n";
        out << "overlay_mode = " << (overlay_mode_ == OverlayMode::ViseHud ? "vise_hud" : "external") << "\n";
        out << "auto_apply_cars = " << (auto_apply_cars_ ? "true" : "false") << "\n";
        out << "auto_apply_models = " << (auto_apply_models_ ? "true" : "false") << "\n";
        out << "lock_sidewall = " << (lock_sidewall_ ? "true" : "false") << "\n";
        out << "auto_match_damping = " << (auto_match_damping_ ? "true" : "false") << "\n";
        out << "lock_controls = " << (lock_controls_ ? "true" : "false") << "\n";
    }
    if (async) {
        enqueue_file_write(std::move(path), out.str());
    } else {
        std::ofstream f(path, std::ios::trunc);
        if (f.is_open()) {
            std::string s = out.str();
            f.write(s.data(), static_cast<std::streamsize>(s.size()));
            f.flush();
        }
    }
}

void StanceEngine::load_presets_ini() {
    std::ifstream in(presets_path_);
    if (!in.is_open()) return;

    std::string section;
    VehicleTuning cur{};
    bool in_car = false;
    std::string car_key;
    bool in_model = false;
    uint32_t model_hash = 0;
    int slot_idx = -1;

    auto commit = [&]() {
        if (in_car && !car_key.empty()) {
            car_presets_[car_key] = cur;
        } else if (in_model && model_hash != 0) {
            model_presets_[model_hash] = cur;
        } else if (slot_idx >= 0 && slot_idx < 5) {
            custom_slots_[slot_idx] = cur;
            custom_slot_used_[slot_idx] = true;
        }
    };

    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            commit();
            cur = VehicleTuning{};
            in_car = false;
            car_key.clear();
            in_model = false;
            model_hash = 0;
            slot_idx = -1;
            section = trim(line.substr(1, line.size() - 2));
            if (section.rfind("car:", 0) == 0) {
                car_key = trim(section.substr(4));
                in_car = !car_key.empty();
            } else if (section.rfind("model:", 0) == 0) {
                model_hash = static_cast<uint32_t>(std::strtoul(section.c_str() + 6, nullptr, 16));
                in_model = (model_hash != 0);
            } else if (section.rfind("slot:", 0) == 0) {
                int s = std::atoi(section.c_str() + 5) - 1;
                if (s >= 0 && s < 5) slot_idx = s;
            }
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        if (k == "sync_axles") {
            cur.sync_axles = (v == "1" || v == "true");
        } else if (k == "custom_brakes") {
            cur.custom_brakes = (v == "1" || v == "true");
        } else if (k == "steering_lock_delta_deg") {
            cur.steering_lock_delta_deg = clampf(std::strtof(v.c_str(), nullptr), -20.0f, 35.0f);
        } else {
            float fv = std::strtof(v.c_str(), nullptr);
            if (!parse_axle_kv(k, fv, "front.", cur.front)) {
                parse_axle_kv(k, fv, "rear.", cur.rear);
            }
        }
    }
    commit();
}

void StanceEngine::save_presets_ini(bool async) {
    std::ostringstream out;
    std::string path;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        path = presets_path_;
        out << "# VIStancer by Bepsi - Saved Presets\n\n";

        for (int i = 0; i < 5; ++i) {
            if (!custom_slot_used_[i]) continue;
            out << "[slot:" << (i + 1) << "]\n";
            out << "sync_axles=" << (custom_slots_[i].sync_axles ? 1 : 0) << "\n";
            out << "custom_brakes=" << (custom_slots_[i].custom_brakes ? 1 : 0) << "\n";
            out << "steering_lock_delta_deg=" << custom_slots_[i].steering_lock_delta_deg << "\n";
            write_axle_ini(out, "front.", custom_slots_[i].front);
            write_axle_ini(out, "rear.",  custom_slots_[i].rear);
            out << "\n";
        }

        for (const auto& kv : car_presets_) {
            out << "[car:" << kv.first << "]\n";
            out << "sync_axles=" << (kv.second.sync_axles ? 1 : 0) << "\n";
            out << "custom_brakes=" << (kv.second.custom_brakes ? 1 : 0) << "\n";
            out << "steering_lock_delta_deg=" << kv.second.steering_lock_delta_deg << "\n";
            write_axle_ini(out, "front.", kv.second.front);
            write_axle_ini(out, "rear.",  kv.second.rear);
            out << "\n";
        }

        for (const auto& kv : model_presets_) {
            char hdr[32];
            std::snprintf(hdr, sizeof(hdr), "[model:%08X]\n", kv.first);
            out << hdr;
            out << "sync_axles=" << (kv.second.sync_axles ? 1 : 0) << "\n";
            out << "custom_brakes=" << (kv.second.custom_brakes ? 1 : 0) << "\n";
            out << "steering_lock_delta_deg=" << kv.second.steering_lock_delta_deg << "\n";
            write_axle_ini(out, "front.", kv.second.front);
            write_axle_ini(out, "rear.",  kv.second.rear);
            out << "\n";
        }
    }
    if (async) {
        enqueue_file_write(std::move(path), out.str());
    } else {
        std::ofstream f(path, std::ios::trunc);
        if (f.is_open()) {
            std::string s = out.str();
            f.write(s.data(), static_cast<std::streamsize>(s.size()));
        }
    }
}

} // namespace vstancer
