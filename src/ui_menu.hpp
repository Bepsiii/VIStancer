#pragma once

#include <vise.h>
#include "stance_engine.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>

namespace vstancer {

class UiMenu {
public:
    explicit UiMenu(StanceEngine& engine);

    void toggle();
    bool is_open() const;

    // Called from VISE keyboard callback (may be window thread - thread safe, no natives)
    void on_key(uint32_t vk_code, int32_t down, uint32_t modifiers);

    // Called from VISE script tick thread (processes held key repeat + optional XInput gamepad)
    void tick_input(double dt_seconds);

    // Called from VISE HUD render thread (pure 2D draw via vise_draw_api_v1, zero natives)
    void render(const vise_draw_api_v1* draw);

private:
    enum class Tab : int {
        Suspension = 0,
        Wheels     = 1,
        Stance     = 2,
        Presets    = 3,
        LiveInfo   = 4,
        Count      = 5
    };

    void handle_action_up();
    void handle_action_down();
    void handle_action_adjust(int dir, bool fine, bool coarse);
    void handle_action_accept();
    void handle_action_reset_item();
    void handle_tab_delta(int delta);
    int  current_tab_item_count() const;

    void poll_gamepad(double dt_seconds);

    StanceEngine& engine_;
    mutable std::mutex mtx_;

    bool     open_          = false;
    std::atomic<bool> open_atomic_{ false };
    Tab      tab_           = Tab::Suspension;
    int      selected_row_  = 0;
    int      scroll_offset_ = 0;

    // Keyboard repeat state
    bool     held_left_     = false;
    bool     held_right_    = false;
    bool     held_up_       = false;
    bool     held_down_     = false;
    bool     mod_shift_     = false;
    bool     mod_ctrl_      = false;
    double   repeat_timer_  = 0.0;
    double   repeat_delay_  = 0.0;

    // Gamepad edge state (supports BOTH XInput ports 0..3 AND SDL3 PlayStation/Xbox/Switch pads)
    uint16_t prev_pad_btns_           = 0;
    uint16_t prev_nav_dirs_           = 0;
    double   pad_repeat_t_            = 0.0;
    bool     xinput_tried_            = false;
    void*    xinput_fn_               = nullptr;
    bool     sdl_tried_               = false;
    void*    sdl_was_init_            = nullptr;
    void*    sdl_lock_joysticks_      = nullptr;
    void*    sdl_unlock_joysticks_    = nullptr;
    void*    sdl_get_gamepads_        = nullptr;
    void*    sdl_get_from_id_         = nullptr;
    void*    sdl_gamepad_connected_   = nullptr;
    void*    sdl_get_button_          = nullptr;
    void*    sdl_get_axis_            = nullptr;
    void*    sdl_free_                = nullptr;
    double   lock_release_cooldown_s_ = 0.0;
};

} // namespace vstancer
