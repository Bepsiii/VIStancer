#pragma once

#include <vise.h>
#include "stance_engine.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace vstancer {

class UiMenu {
public:
    explicit UiMenu(StanceEngine& engine);
    ~UiMenu();

    // Starts/stops the dedicated background gamepad polling thread so XInput / SDL3
    // device enumeration or disconnects can NEVER stall GTA VI's script thread.
    void start_pad_thread();
    void shutdown();

    void sync_from_engine();
    void set_wake_callback(void (*fn)(void*), void* ctx) noexcept {
        wake_fn_  = fn;
        wake_ctx_ = ctx;
    }

    void toggle();
    bool is_open() const;
    bool needs_render() const noexcept {
        return open_atomic_.load(std::memory_order_relaxed) || engine_.has_active_toast();
    }

    // Called from VISE keyboard callback (may be window thread - thread safe, no natives)
    void on_key(uint32_t vk_code, int32_t down, uint32_t modifiers);

    // Called from VISE script tick thread (strictly non-blocking, lock-free gamepad read)
    void tick_input(double dt_seconds);

    // Called from VISE HUD render thread (pure 2D draw via vise_draw_api_v1, zero natives, zero allocs)
    void render(const vise_draw_api_v1* draw);

private:
    enum class Tab : int {
        Suspension = 0,
        Wheels     = 1,
        Stance     = 2,
        Presets    = 3,
        LiveInfo   = 4,
        Settings   = 5,
        Count      = 6
    };

    enum class Submenu : uint8_t {
        None            = 0,
        BasicSusp       = 1,
        BasicWheels     = 2,
        BasicStance     = 3,
        AdvSuspHeight   = 4,
        AdvSuspPhysics  = 5,
        AdvWheelsDims   = 7,
        AdvWheelsBrakes = 8,
        AdvStanceTrack  = 9,
        AdvStanceCamber = 10,
        AdvPresetsBuilt = 11,
        AdvPresetsCar   = 12,
        AdvPresetsModel = 13,
        AdvPresetsSlots = 14,
        SettingsLook    = 15,
        SettingsBinds   = 16,
        SettingsBehav   = 17
    };

    void handle_action_up();
    void handle_action_down();
    void handle_action_adjust(int dir, bool fine, bool coarse);
    void handle_action_accept();
    void handle_action_back();
    void handle_action_reset_item();
    void handle_tab_delta(int delta);
    void handle_toggle_ui_mode();
    void enter_submenu(Submenu sub);
    void exit_submenu();
    void clamp_selection_to_interactive();

    void pad_thread_main();
    void process_gamepad_state(double dt_seconds, uint64_t packed);
    void wake_overlay() const noexcept {
        if (wake_fn_) wake_fn_(wake_ctx_);
    }

    StanceEngine& engine_;
    void (*wake_fn_)(void*) = nullptr;
    void*  wake_ctx_        = nullptr;
    mutable std::mutex mtx_;

    bool     open_          = false;
    std::atomic<bool> open_atomic_{ false };
    Tab      tab_           = Tab::Suspension;
    int      basic_tab_     = 0; // 0 = Quick Tune, 1 = Settings
    int      basic_preset_  = 0;
    Submenu  submenu_       = Submenu::None;
    int      parent_row_    = 0;
    int      selected_row_  = 0;
    int      scroll_offset_ = 0;
    bool     capturing_hotkey_= false;
    bool     capturing_pad_   = false;
    bool     pad_capture_armed_ = false;
    uint16_t pad_capture_peak_  = 0;

    // Keyboard repeat state
    bool     held_left_     = false;
    bool     held_right_    = false;
    bool     held_up_       = false;
    bool     held_down_     = false;
    bool     mod_shift_     = false;
    bool     mod_ctrl_      = false;
    double   repeat_timer_  = 0.0;
    double   repeat_delay_  = 0.0;

    // Gamepad edge state (consumed lock-free on script tick from background pad_thread_)
    uint16_t prev_pad_btns_           = 0;
    uint16_t prev_nav_dirs_           = 0;
    double   pad_repeat_t_            = 0.0;
    double   lock_release_cooldown_s_ = 0.0;

    // Background gamepad polling thread state
    std::atomic<uint64_t> pad_atomic_state_{ 0 };
    std::mutex            pad_stop_mtx_;
    std::condition_variable pad_cv_;
    bool                  pad_stop_    = false;
    bool                  pad_started_ = false;
    std::thread           pad_thread_;
};

} // namespace vstancer
