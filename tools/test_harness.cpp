#include <vise.h>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

static int g_draw_rects = 0;
static int g_draw_texts = 0;
static int g_logs = 0;
static vise_tick_fn g_tick = nullptr; void* g_tick_u = nullptr;
static vise_hud_fn  g_hud  = nullptr; void* g_hud_u  = nullptr;
static vise_key_fn  g_key  = nullptr; void* g_key_u  = nullptr;

static void VISE_CALL mock_log(void*, vise_log_level_t lvl, vise_str_view_t msg) {
    ++g_logs;
    std::printf("  [LOG lvl=%d] %.*s\n", (int)lvl, (int)msg.len, msg.data);
}
static vise_status_t VISE_CALL mock_reg_tick(void*, vise_tick_fn fn, void* u, vise_handle_t* h) {
    g_tick = fn; g_tick_u = u; h->id = 1; h->generation = 1; return VISE_OK;
}
static vise_status_t VISE_CALL mock_unreg(void*, vise_handle_t) { return VISE_OK; }
static vise_status_t VISE_CALL mock_reg_hud(void*, vise_hud_fn fn, void* u, vise_handle_t* h) {
    g_hud = fn; g_hud_u = u; h->id = 2; h->generation = 1; return VISE_OK;
}
static vise_status_t VISE_CALL mock_reg_key(void*, vise_key_fn fn, void* u, vise_handle_t* h) {
    g_key = fn; g_key_u = u; h->id = 3; h->generation = 1; return VISE_OK;
}
static vise_status_t VISE_CALL mock_sub_evt(void*, vise_str_view_t, vise_event_fn, void*, vise_handle_t* h) {
    h->id = 4; h->generation = 1; return VISE_OK;
}
static vise_status_t VISE_CALL mock_target_img(void*, vise_target_image_info_v1*) { return VISE_ERR_UNAVAILABLE; }
static vise_status_t VISE_CALL mock_resolve_nat(void*, vise_str_view_t, uint64_t* out) { *out = 0; return VISE_ERR_NOT_FOUND; }

static void VISE_CALL d_rect(void*, float, float, float, float, float, float, float, float, float) { ++g_draw_rects; }
static void VISE_CALL d_outline(void*, float, float, float, float, float, float, float, float, float, float) { ++g_draw_rects; }
static void VISE_CALL d_line(void*, float, float, float, float, float, float, float, float, float) {}
static void VISE_CALL d_text(void*, float, float, vise_str_view_t, float, float, float, float, float, int32_t) { ++g_draw_texts; }
static void VISE_CALL d_measure(void*, vise_str_view_t, float, float* w, float* h) { if (w) *w = 80; if (h) *h = 16; }
static void VISE_CALL d_text_px(void*, float, float, vise_str_view_t, float, int32_t, float, float, float, float, int32_t) { ++g_draw_texts; }
static void VISE_CALL d_measure_px(void*, vise_str_view_t, float, int32_t, float* w, float* h) { if (w) *w = 80; if (h) *h = 16; }
static void VISE_CALL d_grad(void*, float, float, float, float, float, float, float, float, float, float, float, float, int32_t) { ++g_draw_rects; }

int main(int argc, char** argv) {
    const char* asi_path = (argc > 1) ? argv[1] : "build\\VIStancer.asi";
    HMODULE mod = LoadLibraryA(asi_path);
    if (!mod) {
        std::printf("FAIL: LoadLibraryA(%s) err=%lu\n", asi_path, GetLastError());
        return 1;
    }
    auto p_init = reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(mod, "vise_plugin_init"));
    auto p_shut = reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(mod, "vise_plugin_shutdown"));
    if (!p_init || !p_shut) {
        std::printf("FAIL: missing exports init=%p shut=%p\n", (void*)p_init, (void*)p_shut);
        return 2;
    }

    vise_host_api_v1 host{};
    host.size               = sizeof(host);
    host.abi_major          = VISE_ABI_MAJOR;
    host.abi_minor          = VISE_ABI_MINOR;
    host.log                = &mock_log;
    host.register_tick      = &mock_reg_tick;
    host.unregister_tick    = &mock_unreg;
    host.register_hud       = &mock_reg_hud;
    host.unregister_hud     = &mock_unreg;
    host.register_key       = &mock_reg_key;
    host.unregister_key     = &mock_unreg;
    host.subscribe_event    = &mock_sub_evt;
    host.unsubscribe_event  = &mock_unreg;
    host.target_image       = &mock_target_img;
    host.resolve_native_name= &mock_resolve_nat;

    vise_plugin_info_v1 info{};
    info.size = sizeof(info);
    vise_status_t st = p_init(&host, &info);
    if (st != VISE_OK) {
        std::printf("FAIL: vise_plugin_init returned %d\n", (int)st);
        return 3;
    }
    std::printf("OK: init name='%.*s' ver='%.*s' author='%.*s'\n",
        (int)info.name.len, info.name.data,
        (int)info.version.len, info.version.data,
        (int)info.author.len, info.author.data);

    vise_draw_api_v1 draw{};
    draw.size               = sizeof(draw);
    draw.viewport_width     = 2560.0f;
    draw.viewport_height    = 1440.0f;
    draw.draw_rect          = &d_rect;
    draw.draw_rect_outline  = &d_outline;
    draw.draw_line          = &d_line;
    draw.draw_text          = &d_text;
    draw.measure_text       = &d_measure;
    draw.draw_text_px       = &d_text_px;
    draw.measure_text_px    = &d_measure_px;
    draw.draw_rect_gradient = &d_grad;

    // Simulate 62 boot-settle ticks so async pad thread (& external overlay if enabled) start cleanly
    for (int t = 0; t < 62; ++t) {
        g_tick(g_tick_u, 0.016);
    }
    if (g_hud && g_key) {
        // In-process VISE HUD mode
        g_key(g_key_u, VK_F7, 1, 0);
        g_key(g_key_u, VK_F7, 0, 0);
        for (int tab = 0; tab < 5; ++tab) {
            g_tick(g_tick_u, 0.016);
            g_hud(g_hud_u, &draw);
            g_key(g_key_u, VK_DOWN, 1, 0); g_key(g_key_u, VK_DOWN, 0, 0);
            g_key(g_key_u, VK_RIGHT, 1, 0); g_key(g_key_u, VK_RIGHT, 0, 0);
            g_key(g_key_u, 'R', 1, 0); g_key(g_key_u, 'R', 0, 0);
            g_key(g_key_u, 'E', 1, 0); g_key(g_key_u, 'E', 0, 0);
        }
        std::printf("OK: vise_hud rendered 5 tabs -> rects=%d texts=%d logs=%d\n", g_draw_rects, g_draw_texts, g_logs);
    } else {
        // External Frame-Gen-Safe overlay mode: confirm register_hud was NOT called
        Sleep(120);
        for (int t = 0; t < 5; ++t) g_tick(g_tick_u, 0.016);
        std::printf("OK: external overlay mode verified (register_hud=%s, logs=%d)\n",
            g_hud ? "CALLED_UNEXPECTED" : "not_called_fg_safe", g_logs);
        if (g_hud) return 4;
    }

    p_shut(&host);
    FreeLibrary(mod);
    std::printf("OK: clean shutdown\n");
    return 0;
}
