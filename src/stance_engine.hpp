#pragma once

#include <vise.h>
#include "gta6_offsets.hpp"
#include "stance_types.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace vstancer {

struct VehicleStockSnapshot {
    void*                             vehicle_ptr     = nullptr;
    uint32_t                          model_hash      = 0;
    std::string                       plate;
    bool                              dims_modified   = false;
    bool                              brakes_modified = false;
    gta6::RawBrakeBaseline            brake_baseline{};
    std::vector<gta6::RawWheelState>  wheels;
};

// Zero-heap-allocation snapshot copied once per open HUD frame
struct UiTelemetrySnapshot {
    bool                 bridge_ready       = false;
    bool                 in_vehicle         = false;
    uint32_t             model_hash         = 0;
    char                 plate[16]{};
    int                  wheel_count        = 0;
    int                  front_count        = 0;
    int                  rear_count         = 0;
    bool                 has_car_preset     = false;
    bool                 has_model_preset   = false;
    bool                 auto_apply_cars    = true;
    bool                 auto_apply_models  = true;
    bool                 lock_sidewall      = true;
    bool                 auto_match_damping = true;
    bool                 lock_controls      = true;
    bool                 controls_locked    = false;
    bool                 advanced_mode      = false;
    bool                 menu_pos_right     = false;
    AccentColor          accent_color       = AccentColor::Magenta;
    HotkeyBinding        menu_key           = { 0xDB, MOD_CTRL };
    PadBinding           pad_menu_bind      = { static_cast<uint16_t>(PAD_LB | PAD_DOWN) };
    char                 status_message[96]{};
    double               toast_timer_s      = 0.0;
    char                 toast_text[160]{};
    VehicleTuning        tuning{};
    bool                 has_steer_lock     = false;
    float                stock_steer_deg    = 0.0f;
    float                live_steer_deg     = 0.0f;
    gta6::RawWheelState  live_wheels[16]{};
    int                  live_wheel_count   = 0;
    gta6::RawWheelState  stock_wheels[16]{};
    int                  stock_wheel_count  = 0;
    bool                 custom_slot_used[5] = { false, false, false, false, false };
};

enum class OverlayMode : uint8_t {
    External = 0, // Transparent Direct2D/DirectWrite overlay (Frame-Gen Safe Mode; zero DX12 hooks)
    ViseHud  = 1  // In-process VISE DX12 overlay (register_hud; for exclusive fullscreen / ReShade)
};

class StanceEngine {
public:
    StanceEngine() = default;
    ~StanceEngine();

    bool init(const vise_host_api_v1* host, const std::string& plugin_dir);
    void shutdown();

    // Called on VISE script tick thread
    void on_tick(double dt_seconds);

    // Thread-safe accessors for HUD/UI
    uint64_t target_image_base() const noexcept { return game_.image_base; }
    bool has_active_toast() const noexcept { return has_active_toast_.load(std::memory_order_relaxed); }
    void set_menu_open_hint(bool open) noexcept { menu_open_hint_.store(open, std::memory_order_relaxed); }
    UiTelemetrySnapshot snapshot_for_ui() const;

    // UI/Event commands (queued safely for script tick thread)
    void set_tuning(const VehicleTuning& t, bool mark_dirty = true);
    void apply_builtin_preset(int index);
    void reset_current_to_stock();
    void settle_vehicle_on_ground();
    void repair_and_clean_wheels();
    void save_car_preset();
    void delete_car_preset();
    void save_model_preset();
    void delete_model_preset();
    void save_custom_slot(int slot_idx);
    void load_custom_slot(int slot_idx);
    void set_auto_apply_cars(bool enabled);
    void set_auto_apply_models(bool enabled);
    void set_lock_sidewall(bool enabled);
    void set_auto_match_damping(bool enabled);
    void set_lock_controls(bool enabled);
    bool lock_controls() const noexcept { return lock_controls_atomic_.load(std::memory_order_relaxed); }
    bool is_other_vise_menu_open() const;
    void set_game_controls_locked(bool locked);
    void show_toast(const std::string& msg, double duration_s = 2.6);

    uint32_t      toggle_vk() const { return menu_key_.vk; }
    HotkeyBinding menu_key() const;
    void          set_menu_key(HotkeyBinding b);
    PadBinding    pad_menu_bind() const;
    uint16_t      pad_menu_bind_mask() const noexcept { return pad_bind_atomic_.load(std::memory_order_relaxed); }
    void          set_pad_menu_bind(PadBinding b);
    void          cycle_pad_menu_bind(int dir);
    AccentColor   accent_color() const;
    void          cycle_accent_color(int dir);
    bool          advanced_mode() const noexcept { return advanced_mode_atomic_.load(std::memory_order_relaxed); }
    void          set_advanced_mode(bool adv);
    void          toggle_advanced_mode();
    bool          menu_pos_right() const noexcept { return menu_pos_right_atomic_.load(std::memory_order_relaxed); }
    void          set_menu_pos_right(bool right);
    void          toggle_menu_pos();
    int           last_tab() const noexcept { return last_tab_atomic_.load(std::memory_order_relaxed); }
    int           last_basic_tab() const noexcept { return last_basic_tab_atomic_.load(std::memory_order_relaxed); }
    void          set_last_tabs(int adv_tab, int basic_tab);
    OverlayMode   overlay_mode() const noexcept { return overlay_mode_; }

private:
    void resolve_natives();
    bool call_native_h(uint64_t hash, uint64_t& out_lo, uint64_t& out_hi);
    bool call_native_get_veh(uint64_t ped_lo, uint64_t ped_hi, bool include_last, uint64_t& out_lo, uint64_t& out_hi);
    void maybe_auto_apply_last_vehicle(uint64_t ped_lo, uint64_t ped_hi);
    bool call_native_h_to_b(uint64_t hash, uint64_t lo, uint64_t hi, bool& out_val);
    bool call_native_h_to_u32(uint64_t hash, uint64_t lo, uint64_t hi, uint32_t& out_val);
    void call_native_settle(uint64_t lo, uint64_t hi);
    void call_native_activate_physics(uint64_t lo, uint64_t hi);
    void call_native_nudge_z(uint64_t lo, uint64_t hi, float delta_z);
    void call_native_lift_and_settle(uint64_t lo, uint64_t hi, float lift_z);
    void call_native_fix_tyres(uint64_t lo, uint64_t hi, int wheel_count);
    void call_native_allow_clearance(uint64_t lo, uint64_t hi);
    void call_native_disable_control(int32_t control_group, uint32_t action_hash, bool disable_related);
    void block_game_controls_frame();
    void resolve_input_lock_exports();
    void restore_active_steering_lock();
    void apply_steering_lock_for_current(void* wheel_mgr, const VehicleTuning& t);

    bool apply_tuning_live(void* veh_ptr, void* wheel_mgr, const VehicleStockSnapshot& stock, const VehicleTuning& t, bool refresh_visuals);
    void load_config_ini();
    void save_config_ini(bool async = true);
    void load_presets_ini();
    void save_presets_ini(bool async = true);
    void start_io_thread();
    void stop_io_thread();
    void enqueue_file_write(std::string path, std::string content);
    void io_thread_main();
    void update_auto_apply_flag_locked();

    void log(vise_log_level_t lvl, const std::string& msg) const;

    const vise_host_api_v1* host_ = nullptr;
    gta6::GameBridge        game_{};
    std::string             plugin_dir_;
    std::string             config_path_;
    std::string             presets_path_;

    // Resolved native hashes
    uint64_t h_player_ped_id_      = 0;
    uint64_t h_get_veh_using_      = 0;
    uint64_t h_does_entity_exist_  = 0;
    uint64_t h_is_entity_vehicle_  = 0;
    uint64_t h_get_entity_model_   = 0;
    uint64_t h_set_on_ground_              = 0;
    uint64_t h_set_can_clearance_          = 0;
    uint64_t h_set_tyre_fixed_             = 0;
    uint64_t h_disable_control_            = 0;
    uint64_t h_get_entity_coords_          = 0;
    uint64_t h_set_entity_coords_no_offset_= 0;
    uint64_t h_activate_physics_           = 0;
    bool     natives_resolved_             = false;

    // Dynamically resolved VISE / XInput / ViceHook control-lock functions (zero extra DLL imports)
    bool     input_lock_resolved_       = false;
    void*    fn_vise_set_menu_open_     = nullptr;
    void*    fn_vise_set_input_capture_ = nullptr;
    void*    fn_xinput_set_suppress_    = nullptr;
    void*    fn_xinput_get_suppress_    = nullptr;
    void*    fn_vh_block_game_input_    = nullptr;

    // Control lock & fast-path atomic state (zero-mutex reads on hot tick/HUD paths)
    std::atomic<bool> controls_locked_{ false };
    std::atomic<bool> has_active_toast_{ false };
    std::atomic<bool> menu_open_hint_{ false };
    std::atomic<bool> in_vehicle_atomic_{ false };
    std::atomic<bool> lock_controls_atomic_{ true };
    std::atomic<bool> has_car_presets_to_apply_{ false };
    std::atomic<bool> advanced_mode_atomic_{ false };
    std::atomic<bool> menu_pos_right_atomic_{ false };
    std::atomic<bool> pending_work_atomic_{ false };
    std::atomic<int>  last_tab_atomic_{ 0 };
    std::atomic<int>  last_basic_tab_atomic_{ 0 };
    std::atomic<uint16_t> pad_bind_atomic_{ static_cast<uint16_t>(PAD_LB | PAD_DOWN) };
    bool              we_set_menu_open_       = false;
    bool              we_set_input_capture_   = false;
    bool              we_set_xinput_suppress_ = false;

    // Cached last on-foot scanned vehicle to avoid redundant native/memory reads
    uint64_t          last_foot_veh_lo_       = 0;
    uint64_t          last_foot_veh_hi_       = 0;
    void*             last_foot_veh_ptr_      = nullptr;

    // Script-thread-only cached suspension targets for zero-lock 60 Hz air-suspension hold
    bool              has_susp_targets_       = false;
    int               susp_target_count_      = 0;
    float             target_susp_height_[16]{};
    float             target_hydro_raise_[16]{};

    // Script-thread-only DriveHandlingData* steering lock cache & active override tracking
    std::unordered_map<void*, float> stock_steer_by_drive_hdl_;
    void*             active_drive_hdl_       = nullptr;
    bool              active_steer_modified_  = false;
    bool              cur_has_steer_lock_     = false;
    float             cur_stock_steer_deg_    = 0.0f;
    float             cur_live_steer_deg_     = 0.0f;

    // Script-thread-only cached brake targets (re-applies after async DrawHandler wheel rebuilds)
    bool              has_brake_targets_      = false;
    int               brake_enforce_frames_   = 0;
    float             target_f_disc_scale_    = 1.0f;
    float             target_r_disc_scale_    = 1.0f;
    float             target_f_caliper_scale_ = 1.0f;
    float             target_r_caliper_scale_ = 1.0f;
    gta6::RawBrakeBaseline active_brake_base_{};
    int               active_brake_stock_n_   = 0;
    gta6::RawWheelState active_brake_stock_[16]{};

    mutable std::mutex mtx_;

    // Async disk I/O worker (keeps std::ofstream completely off script & WndProc threads)
    struct PendingWrite {
        std::string path;
        std::string content;
    };
    std::mutex              io_mtx_;
    std::condition_variable io_cv_;
    std::vector<PendingWrite> io_queue_;
    bool                    io_stop_    = false;
    bool                    io_started_ = false;
    std::thread             io_thread_;

    // Config
    HotkeyBinding menu_key_         = { 0xDB, MOD_CTRL }; // Ctrl+[ default (live-rebindable to any key/combo)
    PadBinding    pad_menu_bind_    = { static_cast<uint16_t>(PAD_LB | PAD_DOWN) }; // LB+Down default
    AccentColor   accent_color_     = AccentColor::Magenta;
    OverlayMode   overlay_mode_     = OverlayMode::External;
    bool          auto_apply_cars_    = true;
    bool          auto_apply_models_  = true;
    bool          lock_sidewall_      = true;
    bool          auto_match_damping_ = true;
    bool          lock_controls_      = true;
    bool     advanced_mode_      = false;
    bool     menu_pos_right_     = false;
    int      last_tab_           = 0;
    int      last_basic_tab_     = 0;

    // Live vehicle tracking
    bool                             in_vehicle_       = false;
    uint64_t                         cur_handle_lo_    = 0;
    uint64_t                         cur_handle_hi_    = 0;
    void*                            cur_veh_ptr_      = nullptr;
    void*                            cur_wheel_mgr_    = nullptr;
    uint32_t                         cur_model_hash_   = 0;
    std::string                      cur_plate_;
    double                           last_veh_scan_s_  = 0.0;
    double                           post_exit_watch_s_= 0.0;
    double                           plate_refresh_s_  = 0.0;
    VehicleTuning                    cur_tuning_{};
    std::vector<gta6::RawWheelState> live_wheels_;
    std::vector<gta6::RawWheelState> cur_stock_wheels_;
    std::string                      status_message_   = "Waiting for GTA VI 1.0.2.1...";
    std::string                      toast_text_;
    double                           toast_timer_s_    = 0.0;

    // Pending actions from UI / events
    bool dirty_apply_         = false;
    bool dirty_visuals_       = false;
    bool pending_reset_       = false;
    bool pending_settle_      = false;
    bool pending_fix_tyres_   = false;
    double watchdog_accum_s_  = 0.0;

    // Per-vehicle instance stock snapshots & active tunings (keyed by CVehicle*)
    std::unordered_map<void*, VehicleStockSnapshot> stock_by_veh_;
    std::unordered_map<void*, VehicleTuning>        tuning_by_veh_;

    // Persisted presets (car_presets_ keyed by "MODELHEX:PLATE", model_presets_ keyed by model_hash)
    std::unordered_map<std::string, VehicleTuning>  car_presets_;
    std::unordered_map<uint32_t, VehicleTuning>     model_presets_;
    bool                                            custom_slot_used_[5] = { false, false, false, false, false };
    VehicleTuning                                   custom_slots_[5]{};
};

} // namespace vstancer
