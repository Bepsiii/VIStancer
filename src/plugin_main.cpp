#include <vise.h>
#include "external_overlay.hpp"
#include "stance_engine.hpp"
#include "ui_menu.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

namespace {

HMODULE g_module = nullptr;

struct PluginState {
    const vise_host_api_v1*                    host = nullptr;
    std::unique_ptr<vstancer::StanceEngine>    engine;
    std::unique_ptr<vstancer::UiMenu>          menu;
    std::unique_ptr<vstancer::ExternalOverlay> ext_overlay;
    bool                                       use_external_overlay = true;
    vise_handle_t                              h_tick{};
    vise_handle_t                              h_hud{};
    vise_handle_t                              h_key{};
    vise_handle_t                              h_evt_toggle{};
    vise_handle_t                              h_evt_reset{};
    vise_handle_t                              h_evt_preset{};
    uint64_t                                   tick_count = 0;
    bool                                       hud_seen   = false;
};

PluginState* g_state = nullptr;

static inline vise_str_view_t sv(const char* s) {
    return vise_str_view_t{ s, s ? std::strlen(s) : 0 };
}

static std::string resolve_plugin_dir() {
    char path[MAX_PATH] = {};
    if (g_module && GetModuleFileNameA(g_module, path, MAX_PATH) > 0) {
        std::string full(path);
        size_t sep = full.find_last_of("\\/");
        if (sep != std::string::npos) {
            return full.substr(0, sep);
        }
    }
    return ".";
}

static void VISE_CALL cb_tick(void* user, double dt_seconds) {
    auto* st = static_cast<PluginState*>(user);
    if (!st || !st->engine || !st->menu) return;

    // Clamp dt so a large first-tick or loading hitch delta never trips timers immediately
    if (!std::isfinite(dt_seconds) || dt_seconds < 0.0) dt_seconds = 0.0;
    if (dt_seconds > 0.1) dt_seconds = 0.1;

    // Boot-settle guard: let GTA VI finish spawning the world and VISE finish locking
    // onto its rich script-thread bridge before calling natives, game memory, or SDL3.
    ++st->tick_count;
    if (st->tick_count == 1) {
        if (st->host && st->host->log) {
            st->host->log(st->host->ctx, VISE_LOG_INFO,
                sv("[VIStancer] First script tick received; waiting for world settle..."));
        }
        return;
    }
    if (st->tick_count < 60) {
        return;
    }
    if (st->tick_count == 60) {
        st->menu->start_pad_thread();
        if (st->use_external_overlay && st->ext_overlay) {
            st->ext_overlay->start(st->host);
        }
        if (st->host && st->host->log) {
            st->host->log(st->host->ctx, VISE_LOG_INFO,
                sv("[VIStancer] World settled; live vehicle & async input loop active"));
        }
    }

    st->menu->tick_input(dt_seconds);
    st->engine->on_tick(dt_seconds);
}

static void VISE_CALL cb_hud(void* user, const vise_draw_api_v1* draw) {
    auto* st = static_cast<PluginState*>(user);
    if (!st || !st->menu) return;
    if (!st->hud_seen) {
        st->hud_seen = true;
        if (st->host && st->host->log) {
            st->host->log(st->host->ctx, VISE_LOG_INFO,
                sv("[VIStancer] Overlay HUD attached"));
        }
    }
    st->menu->render(draw);
}

static void VISE_CALL cb_key(void* user, uint32_t vk_code, int32_t down, uint32_t modifiers) {
    auto* st = static_cast<PluginState*>(user);
    if (!st || !st->menu) return;
    st->menu->on_key(vk_code, down, modifiers);
    if (st->ext_overlay) st->ext_overlay->wake();
}

static void wake_ext_overlay_cb(void* ctx) {
    auto* ov = static_cast<vstancer::ExternalOverlay*>(ctx);
    if (ov) ov->wake();
}

static void VISE_CALL cb_evt_toggle(void* user, vise_str_view_t, vise_str_view_t) {
    auto* st = static_cast<PluginState*>(user);
    if (st && st->menu) st->menu->toggle();
}

static void VISE_CALL cb_evt_reset(void* user, vise_str_view_t, vise_str_view_t) {
    auto* st = static_cast<PluginState*>(user);
    if (st && st->engine) st->engine->reset_current_to_stock();
}

static void VISE_CALL cb_evt_preset(void* user, vise_str_view_t, vise_str_view_t payload) {
    auto* st = static_cast<PluginState*>(user);
    if (!st || !st->engine || !payload.data || payload.len == 0) return;
    std::string raw(payload.data, payload.len);
    int idx = std::atoi(raw.c_str());
    st->engine->apply_builtin_preset(idx);
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = hinst;
        DisableThreadLibraryCalls(hinst);
    }
    return TRUE;
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info) return VISE_ERR_INVALID_ARG;
    // Accept ABI 1.4+ (we use target_image 1.2, events 1.3, hud/key 1.4, and guard 1.8+/1.10+ draw calls by size)
    if (host->abi_major != VISE_ABI_MAJOR || host->abi_minor < 4) {
        return VISE_ERR_ABI_MISMATCH;
    }

    info->size      = sizeof(vise_plugin_info_v1);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = host->abi_minor;
    info->name      = sv("VIStancer");
    info->version   = sv("1.5.0");
    info->author    = sv("Bepsi");

    auto* st = new PluginState();
    st->host   = host;
    st->engine = std::make_unique<vstancer::StanceEngine>();
    st->menu   = std::make_unique<vstancer::UiMenu>(*st->engine);

    std::string plugin_dir = resolve_plugin_dir();
    st->engine->init(host, plugin_dir);
    st->menu->sync_from_engine();
    st->use_external_overlay = (st->engine->overlay_mode() == vstancer::OverlayMode::External);

    if (host->register_tick) {
        host->register_tick(host->ctx, &cb_tick, st, &st->h_tick);
    }
    if (st->use_external_overlay) {
        // External Direct2D overlay handles keyboard via multi-plugin WH_KEYBOARD_LL
        // (works in Frame-Generation Safe Mode where VISE skips DX12 WndProc hooks!)
        st->ext_overlay = std::make_unique<vstancer::ExternalOverlay>(*st->menu);
        st->menu->set_wake_callback(&wake_ext_overlay_cb, st->ext_overlay.get());
    } else {
        if (host->register_key) {
            host->register_key(host->ctx, &cb_key, st, &st->h_key);
        }
        if (host->register_hud) {
            host->register_hud(host->ctx, &cb_hud, st, &st->h_hud);
        }
    }
    if (host->subscribe_event) {
        host->subscribe_event(host->ctx, sv("vistancer:toggle"), &cb_evt_toggle, st, &st->h_evt_toggle);
        host->subscribe_event(host->ctx, sv("vistancer:reset"),  &cb_evt_reset,  st, &st->h_evt_reset);
        host->subscribe_event(host->ctx, sv("vistancer:preset"), &cb_evt_preset, st, &st->h_evt_preset);
    }

    g_state = st;

    if (host->log) {
        std::string hk = vstancer::format_hotkey(st->engine->menu_key());
        std::string pb = vstancer::format_pad_binding(st->engine->pad_menu_bind());
        std::string msg = st->use_external_overlay
            ? "[VIStancer] Loaded v1.5.0 by Bepsi (Basic/Advanced Carbon Black Frame-Gen-safe overlay; DualSense HID/GameInput, real steering lock & auto-damped springs) - Press " + hk + " (or " + pb + ") to open"
            : "[VIStancer] Loaded v1.5.0 by Bepsi (Basic/Advanced in-process VISE HUD; DualSense HID/GameInput, real steering lock & auto-damped springs) - Press " + hk + " (or " + pb + ") to open";
        host->log(host->ctx, VISE_LOG_INFO, sv(msg.c_str()));
    }
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    PluginState* st = g_state;
    g_state = nullptr;
    if (!st) return;

    if (host) {
        if (host->unregister_tick && vise_handle_valid(st->h_tick))   host->unregister_tick(host->ctx, st->h_tick);
        if (host->unregister_hud  && vise_handle_valid(st->h_hud))    host->unregister_hud(host->ctx, st->h_hud);
        if (host->unregister_key  && vise_handle_valid(st->h_key))    host->unregister_key(host->ctx, st->h_key);
        if (host->unsubscribe_event) {
            if (vise_handle_valid(st->h_evt_toggle)) host->unsubscribe_event(host->ctx, st->h_evt_toggle);
            if (vise_handle_valid(st->h_evt_reset))  host->unsubscribe_event(host->ctx, st->h_evt_reset);
            if (vise_handle_valid(st->h_evt_preset)) host->unsubscribe_event(host->ctx, st->h_evt_preset);
        }
    }

    if (st->menu)        st->menu->set_wake_callback(nullptr, nullptr);
    if (st->ext_overlay) st->ext_overlay->shutdown();
    if (st->menu)        st->menu->shutdown();
    if (st->engine)      st->engine->shutdown();
    delete st;
}
