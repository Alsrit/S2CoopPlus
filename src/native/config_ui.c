#include "config_ui.h"
#include "il2cpp_api.h"
#include "hook_x64.h"
#include "../common/config_schema.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------- UI Constants & Value Types ---------------- */

#define S2CP_UI_ROW_POOL        17u
#define S2CP_UI_GC_CAP          2048u
#define S2CP_UI_CHAT_CTRL_CAP   4u
#define S2CP_UI_ROW_H           50.0f
#define S2CP_UI_ROW_STRIDE      62.0f
#define S2CP_UI_KEY_DELAY_MS    380ULL
#define S2CP_UI_KEY_REPEAT_MS   45ULL
#define S2CP_UI_FONT_RETRY_MS   500ULL
#define S2CP_UI_BLINK_MS        450ULL

/* TMPro.TextAlignmentOptions */
#define TMP_ALIGN_TOPLEFT       257
#define TMP_ALIGN_LEFT          513
#define TMP_ALIGN_CENTER        514
#define TMP_ALIGN_RIGHT         516

/* TMPro.TextOverflowModes */
#define TMP_OVERFLOW_OVERFLOW   0
#define TMP_OVERFLOW_ELLIPSIS   1
#define TMP_OVERFLOW_TRUNCATE   3

/* TMPro.FontStyles */
#define TMP_STYLE_NORMAL        0
#define TMP_STYLE_BOLD          1

typedef struct ui_vec2 {
    float x;
    float y;
} ui_vec2_t;

typedef struct ui_vec3 {
    float x;
    float y;
    float z;
} ui_vec3_t;

typedef struct ui_rect {
    float x;
    float y;
    float width;
    float height;
} ui_rect_t;

typedef struct ui_color {
    float r;
    float g;
    float b;
    float a;
} ui_color_t;

typedef enum ui_key_action {
    UI_KEY_NONE = 0,
    UI_KEY_UP,
    UI_KEY_DOWN,
    UI_KEY_LEFT,
    UI_KEY_RIGHT,
    UI_KEY_BACKSPACE
} ui_key_action_t;

/* ---------------- IL2CPP Reflection Cache ---------------- */

typedef const Il2CppType *(*fn_ui_class_get_type_t)(Il2CppClass *klass);
typedef Il2CppObject *(*fn_ui_type_get_object_t)(const Il2CppType *type);

static fn_ui_class_get_type_t  g_fn_cls_get_type  = NULL;
static fn_ui_type_get_object_t g_fn_type_get_obj  = NULL;

static Il2CppClass *g_cls_go             = NULL;
static Il2CppClass *g_cls_uobj           = NULL;
static Il2CppClass *g_cls_comp           = NULL;
static Il2CppClass *g_cls_tr             = NULL;
static Il2CppClass *g_cls_rt             = NULL;
static Il2CppClass *g_cls_rt_util        = NULL;
static Il2CppClass *g_cls_canvas         = NULL;
static Il2CppClass *g_cls_scaler         = NULL;
static Il2CppClass *g_cls_raycaster      = NULL;
static Il2CppClass *g_cls_image          = NULL;
static Il2CppClass *g_cls_mask2d         = NULL;
static Il2CppClass *g_cls_evtsys         = NULL;
static Il2CppClass *g_cls_resources      = NULL;
static Il2CppClass *g_cls_cursor         = NULL;
static Il2CppClass *g_cls_mouse          = NULL;
static Il2CppClass *g_cls_pointer        = NULL;
static Il2CppClass *g_cls_input_ctrl_ext = NULL;
static Il2CppClass *g_cls_input_ui_mod   = NULL;
static Il2CppClass *g_cls_keyboard       = NULL;
static Il2CppClass *g_cls_btn_ctrl       = NULL;
static Il2CppClass *g_cls_tmp_ugui       = NULL;
static Il2CppClass *g_cls_tmp_font       = NULL;
static Il2CppClass *g_cls_tmp_settings   = NULL;
static Il2CppClass *g_cls_pause_ctrl     = NULL;
static Il2CppClass *g_cls_pause_menu     = NULL;
static Il2CppClass *g_cls_ingame_menu_base = NULL;
static Il2CppClass *g_cls_bug_blocker    = NULL;
static Il2CppClass *g_cls_fw_env         = NULL;
static Il2CppClass *g_cls_campaign       = NULL;
static Il2CppClass *g_cls_entity_mgr     = NULL;
static Il2CppClass *g_cls_game_entity    = NULL;
static Il2CppClass *g_cls_base_player_ctrl = NULL;
static Il2CppClass *g_cls_iface_mgr      = NULL;
static Il2CppClass *g_cls_theme          = NULL;
static Il2CppClass *g_cls_typography     = NULL;

static int32_t g_off_uobj_cached_ptr = -1;

/* Methods */
static const MethodInfo *g_mi_go_ctor1            = NULL;
static const MethodInfo *g_mi_go_add_comp         = NULL;
static const MethodInfo *g_mi_go_set_active       = NULL;
static const MethodInfo *g_mi_go_get_tr           = NULL;
static const MethodInfo *g_mi_comp_get_comp       = NULL;
static const MethodInfo *g_mi_uobj_dont_destroy   = NULL;
static const MethodInfo *g_mi_uobj_find_all       = NULL;
static const MethodInfo *g_mi_uobj_get_name       = NULL;
static const MethodInfo *g_mi_res_find_all        = NULL;
static const MethodInfo *g_mi_tr_set_parent       = NULL;

static const MethodInfo *g_mi_rt_set_amin         = NULL;
static const MethodInfo *g_mi_rt_set_amax         = NULL;
static const MethodInfo *g_mi_rt_set_pivot        = NULL;
static const MethodInfo *g_mi_rt_set_apos         = NULL;
static const MethodInfo *g_mi_rt_set_size         = NULL;
static const MethodInfo *g_mi_rt_get_rect         = NULL;
static const MethodInfo *g_mi_rtu_contains        = NULL;
static const MethodInfo *g_mi_rtu_contains_2arg   = NULL;
static const MethodInfo *g_mi_rtu_screen_to_local = NULL;

static const MethodInfo *g_mi_canvas_set_rmode    = NULL;
static const MethodInfo *g_mi_canvas_set_order    = NULL;
static const MethodInfo *g_mi_scaler_set_mode     = NULL;
static const MethodInfo *g_mi_scaler_set_res      = NULL;
static const MethodInfo *g_mi_scaler_set_match    = NULL;

static const MethodInfo *g_mi_img_set_color       = NULL;
static const MethodInfo *g_mi_img_set_raycast     = NULL;
static const MethodInfo *g_mi_img_set_sprite      = NULL;
static const MethodInfo *g_mi_img_set_type        = NULL;
static const MethodInfo *g_mi_img_set_ppu         = NULL;

static const MethodInfo *g_mi_evtsys_get_cur      = NULL;
static const MethodInfo *g_mi_evtsys_get_sel      = NULL;
static const MethodInfo *g_mi_evtsys_set_sel      = NULL;
static const MethodInfo *g_mi_evtsys_get_nav      = NULL;
static const MethodInfo *g_mi_evtsys_set_nav      = NULL;

static const MethodInfo *g_mi_cursor_get_vis      = NULL;
static const MethodInfo *g_mi_cursor_set_vis      = NULL;
static const MethodInfo *g_mi_cursor_get_lock     = NULL;
static const MethodInfo *g_mi_cursor_set_lock     = NULL;

static const MethodInfo *g_mi_mouse_get_cur       = NULL;
static const MethodInfo *g_mi_mouse_get_scroll    = NULL;
static const MethodInfo *g_mi_mouse_get_left      = NULL;
static const MethodInfo *g_mi_ptr_get_cur         = NULL;
static const MethodInfo *g_mi_ptr_get_pos         = NULL;
static const MethodInfo *g_mi_ptr_get_press       = NULL;
static const MethodInfo *g_mi_ctrl_read_val_obj   = NULL;

static const MethodInfo *g_mi_uimod_get_lock_beh  = NULL;
static const MethodInfo *g_mi_uimod_set_lock_beh  = NULL;

static const MethodInfo *g_mi_kb_get_cur          = NULL;
static const MethodInfo *g_mi_btn_was_pressed     = NULL;
static const MethodInfo *g_mi_btn_is_pressed      = NULL;
static const MethodInfo *g_mi_btn_was_released    = NULL;

static const MethodInfo *g_mi_kb_f8               = NULL;
static const MethodInfo *g_mi_kb_esc              = NULL;
static const MethodInfo *g_mi_kb_up               = NULL;
static const MethodInfo *g_mi_kb_down             = NULL;
static const MethodInfo *g_mi_kb_left             = NULL;
static const MethodInfo *g_mi_kb_right            = NULL;
static const MethodInfo *g_mi_kb_enter            = NULL;
static const MethodInfo *g_mi_kb_num_enter        = NULL;
static const MethodInfo *g_mi_kb_tab              = NULL;
static const MethodInfo *g_mi_kb_backspace        = NULL;
static const MethodInfo *g_mi_kb_shift            = NULL;
static const MethodInfo *g_mi_kb_lshift           = NULL;
static const MethodInfo *g_mi_kb_rshift           = NULL;
static const MethodInfo *g_mi_kb_period           = NULL;
static const MethodInfo *g_mi_kb_num_period       = NULL;
static const MethodInfo *g_mi_kb_minus            = NULL;
static const MethodInfo *g_mi_kb_num_minus        = NULL;
static const MethodInfo *g_mi_kb_digits[10];
static const MethodInfo *g_mi_kb_numpads[10];

static const MethodInfo *g_mi_tmp_set_text        = NULL;
static const MethodInfo *g_mi_tmp_set_font        = NULL;
static const MethodInfo *g_mi_tmp_set_size        = NULL;
static const MethodInfo *g_mi_tmp_set_color       = NULL;
static const MethodInfo *g_mi_tmp_set_align       = NULL;
static const MethodInfo *g_mi_tmp_set_wrap        = NULL;
static const MethodInfo *g_mi_tmp_set_wrap_mode   = NULL;
static const MethodInfo *g_mi_tmp_set_overflow    = NULL;
static const MethodInfo *g_mi_tmp_set_style       = NULL;
static const MethodInfo *g_mi_tmp_set_raycast     = NULL;
static const MethodInfo *g_mi_tmp_set_rich        = NULL;
static const MethodInfo *g_mi_tmp_force_update    = NULL;
static const MethodInfo *g_mi_tmps_get_default    = NULL;
static const MethodInfo *g_mi_font_has_char1      = NULL;
static bool              g_font_has_char1_is_char = false;
static const MethodInfo *g_mi_font_has_char3      = NULL;

static const MethodInfo *g_mi_pause_get_inst      = NULL;
static const MethodInfo *g_mi_pause_is_open       = NULL;
static const MethodInfo *g_mi_pause_is_any_menu   = NULL;
static const MethodInfo *g_mi_fw_get_campaign     = NULL;
static const MethodInfo *g_mi_camp_is_mainmenu    = NULL;
static const MethodInfo *g_mi_em_get_inst         = NULL;
static const MethodInfo *g_mi_em_get_local_player = NULL;
static const MethodInfo *g_mi_ent_get_ctrl        = NULL;
static const MethodInfo *g_mi_bpc_reg_chat        = NULL;
static const MethodInfo *g_mi_bpc_unreg_chat      = NULL;
static const MethodInfo *g_mi_bpc_reset_input     = NULL;
static const MethodInfo *g_mi_bpc_is_enabled      = NULL;
static const MethodInfo *g_mi_im_get_inst         = NULL;
static const MethodInfo *g_mi_im_get_theme        = NULL;
static const MethodInfo *g_mi_im_get_color        = NULL;

/* ---------------- Hooks ---------------- */

typedef void (*fn_evtsys_update_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_pause_toggle_menu_t)(Il2CppObject *self,
                                       int32_t menu_type,
                                       uint64_t override_toggle,
                                       uint64_t state_to_go_to,
                                       const MethodInfo *mi);
typedef void (*fn_pause_open_input_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_pause_close_input_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_ingame_menu_close_input_t)(Il2CppObject *self, const MethodInfo *mi);

static s2cp_hook_t                  g_hk_evtsys_update;
static s2cp_hook_t                  g_hk_pause_toggle;
static s2cp_hook_t                  g_hk_pause_open;
static s2cp_hook_t                  g_hk_pause_close;
static s2cp_hook_t                  g_hk_ingame_menu_close;

static fn_evtsys_update_t           orig_evtsys_update       = NULL;
static fn_pause_toggle_menu_t       orig_pause_toggle        = NULL;
static fn_pause_open_input_t        orig_pause_open          = NULL;
static fn_pause_close_input_t       orig_pause_close         = NULL;
static fn_ingame_menu_close_input_t orig_ingame_menu_close   = NULL;

/* ---------------- UI Widget Tree & State ---------------- */

typedef struct ui_row_widgets {
    Il2CppObject *row_go;
    Il2CppObject *row_rt;
    Il2CppObject *row_bg;
    Il2CppObject *row_fill_img;
    Il2CppObject *row_sel_bar_img;
    Il2CppObject *lbl_name;
    Il2CppObject *lbl_key;

    Il2CppObject *btn_toggle_go;
    Il2CppObject *btn_toggle_rt;
    Il2CppObject *btn_toggle_img;
    Il2CppObject *lbl_toggle;

    Il2CppObject *slider_track_go;
    Il2CppObject *slider_track_rt;
    Il2CppObject *slider_track_img;
    Il2CppObject *slider_fill_rt;
    Il2CppObject *slider_fill_img;
    Il2CppObject *slider_knob_rt;
    Il2CppObject *slider_knob_img;

    Il2CppObject *btn_minus_go;
    Il2CppObject *btn_minus_rt;
    Il2CppObject *btn_minus_img;
    Il2CppObject *lbl_minus;

    Il2CppObject *input_box_go;
    Il2CppObject *input_box_rt;
    Il2CppObject *input_box_img;
    Il2CppObject *lbl_input;

    Il2CppObject *btn_plus_go;
    Il2CppObject *btn_plus_rt;
    Il2CppObject *btn_plus_img;
    Il2CppObject *lbl_plus;

    Il2CppObject *btn_reset_row_go;
    Il2CppObject *btn_reset_row_rt;
    Il2CppObject *btn_reset_row_img;
    Il2CppObject *lbl_reset_row;
} ui_row_widgets_t;

typedef struct ui_state {
    bool          installed;
    bool          built;
    bool          in_tick;
    bool          open;
    bool          lang_ru;
    bool          lang_initialized;
    bool          pill_visible;

    s2cp_config_t startup_cfg;
    s2cp_config_t saved_cfg;
    s2cp_config_t draft_cfg;
    s2cp_session_mode_t session_mode;
    s2cp_session_mode_t prev_mode;
    bool          has_remote_host_cfg;
    s2cp_config_t remote_host_cfg;
    uint16_t      remote_host_seq;
    char          ini_path[MAX_PATH * 4];

    s2cp_cfg_category_t active_tab;
    int32_t       selected_row;
    int32_t       hovered_row;
    float         scroll_px;
    float         panel_w;
    float         panel_h;
    float         viewport_h;

    int32_t       dragging_slider_row;
    bool          dragging_scrollbar;

    int32_t       edit_param_idx;
    char          edit_buf[32];
    bool          edit_replace_first;

    char          status_msg[256];
    bool          status_is_error;

    /* Cursor, UI navigation & BasePlayerController chat-source isolation */
    bool          prev_mouse_held;
    bool          saved_cursor_visible;
    int32_t       saved_cursor_lock;
    bool          saved_send_nav_events;
    bool          has_saved_send_nav_events;
    s2cp_gchandle_t evtsys_handle;
    int32_t       saved_cursor_lock_behavior;
    bool          has_saved_cursor_lock_behavior;
    s2cp_gchandle_t ui_mod_handle;
    s2cp_gchandle_t chat_source_handle;
    s2cp_gchandle_t registered_chat_handles[S2CP_UI_CHAT_CTRL_CAP];
    bool          registered_chat_valid[S2CP_UI_CHAT_CTRL_CAP];
    uint64_t      suppress_pause_until_ms;

    /* Native theme & asset discovery */
    bool          theme_resolved;
    bool          theme_applied_to_tree;
    Il2CppObject *theme_spr_bg;
    s2cp_gchandle_t theme_spr_bg_gc;
    Il2CppObject *theme_spr_int;
    s2cp_gchandle_t theme_spr_int_gc;
    Il2CppObject *theme_font;
    s2cp_gchandle_t theme_font_gc;

    /* Font discovery */
    Il2CppObject *cyrillic_font;
    s2cp_gchandle_t cyrillic_font_gc;
    uint64_t      last_font_probe_ms;
    bool          font_logged;

    /* Key repeat */
    ui_key_action_t repeat_key;
    uint64_t        repeat_next_ms;

    /* GCHandle tracking for persistent managed wrappers */
    s2cp_gchandle_t gc_handles[S2CP_UI_GC_CAP];
    size_t        gc_count;

    /* Persistent label list for late font application */
    Il2CppObject *all_labels[S2CP_UI_ROW_POOL * 8u + 48u];
    size_t        all_label_count;

    /* Root objects */
    Il2CppObject *root_go;
    Il2CppObject *root_rt;
    Il2CppObject *canvas;

    /* Corner tactical badge */
    Il2CppObject *pill_go;
    Il2CppObject *pill_rt;
    Il2CppObject *pill_img;
    Il2CppObject *pill_fill_img;
    Il2CppObject *pill_stripe_img;
    Il2CppObject *pill_lbl;

    /* Modal backdrop + panel + frame */
    Il2CppObject *backdrop_go;
    Il2CppObject *backdrop_rt;
    Il2CppObject *backdrop_img;
    Il2CppObject *panel_go;
    Il2CppObject *panel_rt;
    Il2CppObject *panel_img;
    Il2CppObject *panel_frame_img;
    Il2CppObject *panel_border_imgs[4];
    Il2CppObject *panel_top_accent_img;

    /* Header */
    Il2CppObject *hdr_img;
    Il2CppObject *hdr_div_img;
    Il2CppObject *lbl_title;
    Il2CppObject *lbl_version;
    Il2CppObject *lbl_header_badge;
    Il2CppObject *btn_lang_rt;
    Il2CppObject *btn_lang_img;
    Il2CppObject *lbl_lang;
    Il2CppObject *btn_close_x_rt;
    Il2CppObject *btn_close_x_img;
    Il2CppObject *lbl_close_x;

    /* Category tabs */
    Il2CppObject *tab_rt[S2CP_CFG_CAT_COUNT];
    Il2CppObject *tab_img[S2CP_CFG_CAT_COUNT];
    Il2CppObject *tab_fill_img[S2CP_CFG_CAT_COUNT];
    Il2CppObject *tab_ind_img[S2CP_CFG_CAT_COUNT];
    Il2CppObject *lbl_tab[S2CP_CFG_CAT_COUNT];

    /* Scrollable viewport + scrollbar */
    Il2CppObject *viewport_rt;
    Il2CppObject *viewport_img;
    Il2CppObject *content_rt;
    Il2CppObject *sb_track_rt;
    Il2CppObject *sb_track_img;
    Il2CppObject *sb_thumb_rt;
    Il2CppObject *sb_thumb_img;

    /* Parameter row pool */
    ui_row_widgets_t rows[S2CP_UI_ROW_POOL];
    size_t           tab_param_indices[S2CP_UI_ROW_POOL];
    size_t           tab_param_count;

    /* Inspector footer */
    Il2CppObject *insp_div_img;
    Il2CppObject *insp_img;
    Il2CppObject *lbl_insp_title;
    Il2CppObject *lbl_insp_desc;
    Il2CppObject *lbl_insp_meta;
    Il2CppObject *lbl_insp_status;

    /* Action footer buttons */
    Il2CppObject *lbl_ftr_hint;
    Il2CppObject *btn_save_rt;
    Il2CppObject *btn_save_img;
    Il2CppObject *lbl_save;
    Il2CppObject *btn_reload_rt;
    Il2CppObject *btn_reload_img;
    Il2CppObject *lbl_reload;
    Il2CppObject *btn_reset_rt;
    Il2CppObject *btn_reset_img;
    Il2CppObject *lbl_reset;
    Il2CppObject *btn_close_rt;
    Il2CppObject *btn_close_img;
    Il2CppObject *lbl_close;
} ui_state_t;

static ui_state_t g_ui;

/* ---------------- Tactical Synthetik 2 Palette ---------------- */

typedef struct ui_palette {
    ui_color_t backdrop;
    ui_color_t panel_bg;
    ui_color_t header_bg;
    ui_color_t viewport_bg;
    ui_color_t insp_bg;
    ui_color_t pill_bg;
    ui_color_t pill_hover;

    ui_color_t border;
    ui_color_t border_bright;
    ui_color_t accent;
    ui_color_t accent_dim;

    ui_color_t tab_active;
    ui_color_t tab_idle;
    ui_color_t tab_hover;

    ui_color_t card_bg;
    ui_color_t card_alt;
    ui_color_t card_hover;
    ui_color_t card_sel;

    ui_color_t btn_idle;
    ui_color_t btn_hover;
    ui_color_t btn_save;
    ui_color_t btn_save_hov;
    ui_color_t btn_danger;
    ui_color_t btn_danger_hov;

    ui_color_t toggle_on;
    ui_color_t toggle_off;
    ui_color_t banner_pill;

    ui_color_t track;
    ui_color_t fill;
    ui_color_t knob;
    ui_color_t input_idle;
    ui_color_t input_edit;

    ui_color_t text_main;
    ui_color_t text_dim;
    ui_color_t text_accent;
    ui_color_t text_warn;
    ui_color_t text_error;
    ui_color_t text_ok;
} ui_palette_t;

static ui_palette_t g_pal;

static void init_default_tactical_palette(void) {
    g_pal.backdrop       = (ui_color_t){ 0.020f, 0.025f, 0.030f, 0.80f };
    g_pal.panel_bg       = (ui_color_t){ 0.080f, 0.085f, 0.095f, 0.97f };
    g_pal.header_bg      = (ui_color_t){ 0.055f, 0.060f, 0.068f, 1.00f };
    g_pal.viewport_bg    = (ui_color_t){ 0.048f, 0.052f, 0.060f, 0.97f };
    g_pal.insp_bg        = (ui_color_t){ 0.055f, 0.060f, 0.068f, 0.98f };
    g_pal.pill_bg        = (ui_color_t){ 0.080f, 0.085f, 0.095f, 0.94f };
    g_pal.pill_hover     = (ui_color_t){ 0.145f, 0.152f, 0.165f, 0.98f };

    g_pal.border         = (ui_color_t){ 0.300f, 0.320f, 0.350f, 0.90f };
    g_pal.border_bright  = (ui_color_t){ 0.760f, 0.780f, 0.800f, 0.95f };
    g_pal.accent         = (ui_color_t){ 0.880f, 0.440f, 0.100f, 1.00f };
    g_pal.accent_dim     = (ui_color_t){ 0.620f, 0.300f, 0.080f, 1.00f };

    g_pal.tab_active     = (ui_color_t){ 0.170f, 0.145f, 0.120f, 1.00f };
    g_pal.tab_idle       = (ui_color_t){ 0.100f, 0.105f, 0.116f, 1.00f };
    g_pal.tab_hover      = (ui_color_t){ 0.155f, 0.162f, 0.175f, 1.00f };

    g_pal.card_bg        = (ui_color_t){ 0.115f, 0.120f, 0.132f, 0.96f };
    g_pal.card_alt       = (ui_color_t){ 0.100f, 0.105f, 0.116f, 0.96f };
    g_pal.card_hover     = (ui_color_t){ 0.155f, 0.162f, 0.175f, 0.98f };
    g_pal.card_sel       = (ui_color_t){ 0.165f, 0.145f, 0.125f, 0.99f };

    g_pal.btn_idle       = (ui_color_t){ 0.140f, 0.148f, 0.162f, 1.00f };
    g_pal.btn_hover      = (ui_color_t){ 0.215f, 0.225f, 0.245f, 1.00f };
    g_pal.btn_save       = (ui_color_t){ 0.720f, 0.350f, 0.080f, 1.00f };
    g_pal.btn_save_hov   = (ui_color_t){ 0.880f, 0.440f, 0.100f, 1.00f };
    g_pal.btn_danger     = (ui_color_t){ 0.620f, 0.150f, 0.150f, 1.00f };
    g_pal.btn_danger_hov = (ui_color_t){ 0.800f, 0.200f, 0.200f, 1.00f };

    g_pal.toggle_on      = (ui_color_t){ 0.240f, 0.560f, 0.300f, 1.00f };
    g_pal.toggle_off     = (ui_color_t){ 0.260f, 0.160f, 0.160f, 1.00f };
    g_pal.banner_pill    = (ui_color_t){ 0.620f, 0.300f, 0.080f, 1.00f };

    g_pal.track          = (ui_color_t){ 0.180f, 0.195f, 0.215f, 1.00f };
    g_pal.fill           = (ui_color_t){ 0.920f, 0.540f, 0.140f, 1.00f };
    g_pal.knob           = (ui_color_t){ 0.880f, 0.900f, 0.920f, 1.00f };
    g_pal.input_idle     = (ui_color_t){ 0.045f, 0.050f, 0.058f, 1.00f };
    g_pal.input_edit     = (ui_color_t){ 0.180f, 0.130f, 0.080f, 1.00f };

    g_pal.text_main      = (ui_color_t){ 0.910f, 0.920f, 0.930f, 1.00f };
    g_pal.text_dim       = (ui_color_t){ 0.580f, 0.600f, 0.630f, 1.00f };
    g_pal.text_accent    = (ui_color_t){ 0.960f, 0.640f, 0.220f, 1.00f };
    g_pal.text_warn      = (ui_color_t){ 0.960f, 0.720f, 0.240f, 1.00f };
    g_pal.text_error     = (ui_color_t){ 0.940f, 0.340f, 0.300f, 1.00f };
    g_pal.text_ok        = (ui_color_t){ 0.280f, 0.680f, 0.360f, 1.00f };
}

/* ---------------- Low-Level Helpers ---------------- */

static Il2CppClass *find_class_any(const char *img1,
                                   const char *img2,
                                   const char *img3,
                                   const char *ns,
                                   const char *name) {
    Il2CppClass *c = NULL;
    if (img1) c = s2cp_il2cpp_find_class(img1, ns, name);
    if (!c && img2) c = s2cp_il2cpp_find_class(img2, ns, name);
    if (!c && img3) c = s2cp_il2cpp_find_class(img3, ns, name);
    return c;
}

static const MethodInfo *find_method_hier(Il2CppClass *cls, const char *name, int argc) {
    Il2CppClass *cur = cls;
    while (cur) {
        const MethodInfo *m = s2cp_il2cpp_find_method(cur, name, argc);
        if (m) return m;
        cur = g_il2cpp.class_get_parent ? g_il2cpp.class_get_parent(cur) : NULL;
    }
    return NULL;
}

static Il2CppObject *get_sys_type(Il2CppClass *cls) {
    if (!cls || !g_fn_cls_get_type || !g_fn_type_get_obj) return NULL;
    const Il2CppType *t = g_fn_cls_get_type(cls);
    return t ? g_fn_type_get_obj(t) : NULL;
}

static bool is_unity_alive(Il2CppObject *obj) {
    if (!obj || !s2cp_is_readable_ptr(obj, 32u)) return false;
    if (g_off_uobj_cached_ptr >= 0) {
        const uint8_t *p = (const uint8_t *)obj + g_off_uobj_cached_ptr;
        if (!s2cp_is_readable_ptr(p, sizeof(void *))) return false;
        void *cached = NULL;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            cached = *(void *const *)p;
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            return false;
        }
        return cached != NULL;
    }
    return true;
}

static bool is_class_subclass_of(Il2CppClass *cls, Il2CppClass *base) {
    if (!cls || !base) return false;
    while (cls) {
        if (cls == base) return true;
        cls = g_il2cpp.class_get_parent ? g_il2cpp.class_get_parent(cls) : NULL;
    }
    return false;
}

static bool is_managed_obj_alive(Il2CppObject *obj) {
    if (!obj || !s2cp_is_readable_ptr(obj, 32u)) return false;
    if (g_il2cpp.object_get_class && g_cls_uobj) {
        Il2CppClass *cls = NULL;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            cls = g_il2cpp.object_get_class(obj);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            return false;
        }
        if (is_class_subclass_of(cls, g_cls_uobj)) {
            return is_unity_alive(obj);
        }
        return cls != NULL;
    }
    return true;
}

static s2cp_gchandle_t safe_gchandle_new(Il2CppObject *obj, bool pinned) {
    if (!g_il2cpp.ready || !g_il2cpp.gchandle_new || !obj ||
        !s2cp_is_readable_ptr(obj, sizeof(void *))) {
        return 0u;
    }
    s2cp_gchandle_t h = 0u;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        h = g_il2cpp.gchandle_new(obj, pinned);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "ERR: VEH caught fault 0x%08lX at 0x%llX in safe_gchandle_new(obj=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr,
                 (unsigned long long)(uintptr_t)obj);
        return 0u;
    }
    return h;
}

static Il2CppObject *safe_gchandle_get_target(s2cp_gchandle_t h) {
    if (!g_il2cpp.ready || !g_il2cpp.gchandle_get_target || h == 0u) {
        return NULL;
    }
    if (!s2cp_is_readable_ptr((const void *)h, sizeof(void *))) {
        s2cp_log(0, "ERR: Invalid GCHandle pointer 0x%llX in safe_gchandle_get_target",
                 (unsigned long long)h);
        return NULL;
    }
    Il2CppObject *target = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        target = g_il2cpp.gchandle_get_target(h);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "ERR: VEH caught fault 0x%08lX at 0x%llX in safe_gchandle_get_target(h=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr,
                 (unsigned long long)h);
        return NULL;
    }
    return target;
}

static void safe_gchandle_free(s2cp_gchandle_t h) {
    if (!g_il2cpp.ready || !g_il2cpp.gchandle_free || h == 0u) {
        return;
    }
    if (!s2cp_is_readable_ptr((const void *)h, sizeof(void *))) {
        s2cp_log(0, "ERR: Invalid GCHandle pointer 0x%llX in safe_gchandle_free",
                 (unsigned long long)h);
        return;
    }
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        g_il2cpp.gchandle_free(h);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "ERR: VEH caught fault 0x%08lX at 0x%llX in safe_gchandle_free(h=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr,
                 (unsigned long long)h);
    }
}

static Il2CppObject *resolve_pinned_unity_obj(s2cp_gchandle_t *gc_slot, Il2CppObject **cached_ptr) {
    Il2CppObject *obj = NULL;
    if (gc_slot && *gc_slot != 0u) {
        obj = safe_gchandle_get_target(*gc_slot);
        if (!is_unity_alive(obj)) {
            safe_gchandle_free(*gc_slot);
            *gc_slot = 0u;
            obj = NULL;
        }
    }
    if (!obj && cached_ptr && is_unity_alive(*cached_ptr)) {
        obj = *cached_ptr;
    }
    if (cached_ptr) {
        *cached_ptr = obj;
    }
    return obj;
}

static void track_gc(Il2CppObject *obj) {
    if (!obj) return;
    if (g_ui.gc_count < S2CP_UI_GC_CAP) {
        s2cp_gchandle_t h = safe_gchandle_new(obj, false);
        if (h != 0u) {
            g_ui.gc_handles[g_ui.gc_count++] = h;
        }
    }
}

static void release_all_gc(void) {
    for (size_t i = 0u; i < g_ui.gc_count; ++i) {
        if (g_ui.gc_handles[i] != 0u) {
            safe_gchandle_free(g_ui.gc_handles[i]);
            g_ui.gc_handles[i] = 0u;
        }
    }
    g_ui.gc_count = 0u;
    g_ui.all_label_count = 0u;
}

static bool invoke_bool0(const MethodInfo *mi, Il2CppObject *obj, bool *out_val) {
    if (out_val) *out_val = false;
    if (!mi || !g_il2cpp.object_unbox) return false;
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (!ok || !res) return false;
    const uint8_t *p = (const uint8_t *)g_il2cpp.object_unbox(res);
    if (!p || !s2cp_is_readable_ptr(p, 1u)) return false;
    if (out_val) *out_val = (*p != 0u);
    return true;
}

static bool invoke_i32_0(const MethodInfo *mi, Il2CppObject *obj, int32_t *out_val) {
    if (out_val) *out_val = 0;
    if (!mi || !g_il2cpp.object_unbox) return false;
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (!ok || !res) return false;
    const int32_t *p = (const int32_t *)g_il2cpp.object_unbox(res);
    if (!p || !s2cp_is_readable_ptr(p, sizeof(int32_t))) return false;
    if (out_val) *out_val = *p;
    return true;
}

static void invoke_set_bool1(const MethodInfo *mi, Il2CppObject *obj, bool v) {
    if (!mi) return;
    uint8_t b = v ? 1u : 0u;
    void *a[1] = { &b };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, a, &ok);
}

static void invoke_set_i32_1(const MethodInfo *mi, Il2CppObject *obj, int32_t v) {
    if (!mi) return;
    void *a[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, a, &ok);
}

static void invoke_set_f32_1(const MethodInfo *mi, Il2CppObject *obj, float v) {
    if (!mi) return;
    void *a[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, a, &ok);
}

static void invoke_set_vec2_1(const MethodInfo *mi, Il2CppObject *obj, float x, float y) {
    if (!mi || !obj) return;
    ui_vec2_t v = { x, y };
    void *a[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, a, &ok);
}

static void invoke_set_color1(const MethodInfo *mi, Il2CppObject *obj, ui_color_t c) {
    if (!mi || !obj) return;
    void *a[1] = { &c };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, a, &ok);
}

static void ui_set_rect(Il2CppObject *rt,
                        float min_x, float min_y,
                        float max_x, float max_y,
                        float piv_x, float piv_y,
                        float pos_x, float pos_y,
                        float size_x, float size_y) {
    if (!is_unity_alive(rt)) return;
    invoke_set_vec2_1(g_mi_rt_set_amin, rt, min_x, min_y);
    invoke_set_vec2_1(g_mi_rt_set_amax, rt, max_x, max_y);
    invoke_set_vec2_1(g_mi_rt_set_pivot, rt, piv_x, piv_y);
    invoke_set_vec2_1(g_mi_rt_set_apos, rt, pos_x, pos_y);
    invoke_set_vec2_1(g_mi_rt_set_size, rt, size_x, size_y);
}

static void ui_set_go_active(Il2CppObject *go, bool active) {
    if (!is_unity_alive(go) || !g_mi_go_set_active) return;
    invoke_set_bool1(g_mi_go_set_active, go, active);
}

static void ui_set_text(Il2CppObject *tmp, const char *utf8) {
    if (!is_unity_alive(tmp) || !g_mi_tmp_set_text || !g_il2cpp.string_new) return;
    Il2CppString *s = g_il2cpp.string_new(utf8 ? utf8 : "");
    if (!s) return;
    void *a[1] = { s };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(g_mi_tmp_set_text, tmp, a, &ok);
}

static Il2CppObject *ui_add_component(Il2CppObject *go, Il2CppClass *comp_cls) {
    if (!is_unity_alive(go) || !comp_cls || !g_mi_go_add_comp) return NULL;
    Il2CppObject *sys_t = get_sys_type(comp_cls);
    if (!sys_t) return NULL;
    void *a[1] = { sys_t };
    bool ok = false;
    Il2CppObject *comp = s2cp_il2cpp_invoke_safe(g_mi_go_add_comp, go, a, &ok);
    if (!ok || !is_unity_alive(comp)) return NULL;
    return comp;
}

static Il2CppObject *ui_new_gameobject(const char *name, Il2CppObject *parent_rt) {
    if (!g_cls_go || !g_mi_go_ctor1 || !g_il2cpp.object_new || !g_il2cpp.string_new) {
        return NULL;
    }
    Il2CppObject *go = g_il2cpp.object_new(g_cls_go);
    if (!go) return NULL;
    Il2CppString *s = g_il2cpp.string_new(name ? name : "S2CP_Obj");
    void *a[1] = { s };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(g_mi_go_ctor1, go, a, &ok);
    if (!ok || !is_unity_alive(go)) return NULL;
    track_gc(go);

    if (parent_rt && g_mi_go_get_tr && g_mi_tr_set_parent) {
        /* Add RectTransform first so UI children always have RectTransform before SetParent */
        (void)ui_add_component(go, g_cls_rt);
        bool ok_tr = false;
        Il2CppObject *tr = s2cp_il2cpp_invoke_safe(g_mi_go_get_tr, go, NULL, &ok_tr);
        if (ok_tr && is_unity_alive(tr)) {
            uint8_t world_stays = 0u;
            void *pa[2] = { parent_rt, &world_stays };
            bool ok_p = false;
            (void)s2cp_il2cpp_invoke_safe(g_mi_tr_set_parent, tr, pa, &ok_p);
        }
    }
    return go;
}

static Il2CppObject *ui_get_rt(Il2CppObject *go) {
    if (!is_unity_alive(go) || !g_mi_go_get_tr) return NULL;
    bool ok = false;
    Il2CppObject *tr = s2cp_il2cpp_invoke_safe(g_mi_go_get_tr, go, NULL, &ok);
    if (!ok || !is_unity_alive(tr)) return NULL;
    track_gc(tr);
    return tr;
}

static Il2CppObject *ui_create_panel(const char *name,
                                     Il2CppObject *parent_rt,
                                     ui_color_t color,
                                     bool raycast,
                                     Il2CppObject **out_go,
                                     Il2CppObject **out_rt) {
    Il2CppObject *go = ui_new_gameobject(name, parent_rt);
    if (!go) return NULL;
    Il2CppObject *img = ui_add_component(go, g_cls_image);
    Il2CppObject *rt = ui_get_rt(go);
    if (img) {
        track_gc(img);
        invoke_set_color1(g_mi_img_set_color, img, color);
        invoke_set_bool1(g_mi_img_set_raycast, img, raycast);
    }
    if (out_go) *out_go = go;
    if (out_rt) *out_rt = rt;
    return img;
}

static Il2CppObject *ui_create_label(const char *name,
                                     Il2CppObject *parent_rt,
                                     float font_size,
                                     ui_color_t color,
                                     int32_t align,
                                     bool bold,
                                     bool wrap,
                                     int32_t overflow,
                                     Il2CppObject **out_rt) {
    Il2CppObject *go = ui_new_gameobject(name, parent_rt);
    if (!go) {
        if (out_rt) *out_rt = NULL;
        return NULL;
    }
    Il2CppObject *tmp = ui_add_component(go, g_cls_tmp_ugui);
    if (!tmp) {
        if (out_rt) *out_rt = NULL;
        return NULL;
    }
    track_gc(tmp);

    Il2CppObject *rt = ui_get_rt(go);
    ui_set_rect(rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f);
    if (out_rt) *out_rt = rt;

    Il2CppObject *cfont = resolve_pinned_unity_obj(&g_ui.cyrillic_font_gc, &g_ui.cyrillic_font);
    if (is_unity_alive(cfont) && g_mi_tmp_set_font) {
        void *fa[1] = { cfont };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_tmp_set_font, tmp, fa, &ok);
    }
    invoke_set_f32_1(g_mi_tmp_set_size, tmp, font_size);
    invoke_set_color1(g_mi_tmp_set_color, tmp, color);
    invoke_set_i32_1(g_mi_tmp_set_align, tmp, align);
    invoke_set_i32_1(g_mi_tmp_set_style, tmp, bold ? TMP_STYLE_BOLD : TMP_STYLE_NORMAL);
    if (g_mi_tmp_set_wrap) {
        invoke_set_bool1(g_mi_tmp_set_wrap, tmp, wrap);
    } else if (g_mi_tmp_set_wrap_mode) {
        invoke_set_i32_1(g_mi_tmp_set_wrap_mode, tmp, wrap ? 1 : 0);
    }
    invoke_set_i32_1(g_mi_tmp_set_overflow, tmp, overflow);
    invoke_set_bool1(g_mi_tmp_set_raycast, tmp, false);
    invoke_set_bool1(g_mi_tmp_set_rich, tmp, false);

    if (g_ui.all_label_count < sizeof(g_ui.all_labels) / sizeof(g_ui.all_labels[0])) {
        g_ui.all_labels[g_ui.all_label_count++] = tmp;
    }
    return tmp;
}

/* ---------------- INI Path Resolution (Matches dllmain.c) ---------------- */

static void resolve_ini_path(char *out_utf8, size_t cap) {
    if (!out_utf8 || cap == 0u) return;
    out_utf8[0] = '\0';

    WCHAR dir_w[MAX_PATH * 2];
    dir_w[0] = L'\0';
    if (g_mod_dir[0] != L'\0') {
        wcsncpy(dir_w, g_mod_dir, (sizeof(dir_w) / sizeof(dir_w[0])) - 1u);
        dir_w[(sizeof(dir_w) / sizeof(dir_w[0])) - 1u] = L'\0';
    } else {
        HMODULE self = GetModuleHandleW(L"S2CoopPlus.dll");
        DWORD len = GetModuleFileNameW(self, dir_w, (DWORD)(sizeof(dir_w) / sizeof(dir_w[0]) - 32u));
        if (len > 0 && len < (DWORD)(sizeof(dir_w) / sizeof(dir_w[0]))) {
            DWORD sep = 0;
            for (DWORD i = len; i > 0; --i) {
                if (dir_w[i - 1] == L'\\' || dir_w[i - 1] == L'/') {
                    sep = i;
                    break;
                }
            }
            dir_w[sep] = L'\0';
        } else {
            wcscpy(dir_w, L".\\");
        }
    }

    size_t len = wcslen(dir_w);
    if (len + 32u < sizeof(dir_w) / sizeof(dir_w[0])) {
        if (len > 0u && dir_w[len - 1u] != L'\\' && dir_w[len - 1u] != L'/') {
            dir_w[len++] = L'\\';
            dir_w[len] = L'\0';
        }
        wcscat(dir_w, L"S2CoopPlus.ini");
        int n = WideCharToMultiByte(CP_UTF8, 0, dir_w, -1, out_utf8, (int)cap, NULL, NULL);
        if (n <= 0) {
            out_utf8[0] = '\0';
        }
    }
}

static bool il2cpp_str_to_utf8(Il2CppString *s, char *out, size_t cap) {
    if (!out || cap == 0u) return false;
    out[0] = '\0';
    if (!s || !g_il2cpp.string_chars || !g_il2cpp.string_length) return false;
    int32_t len = g_il2cpp.string_length(s);
    if (len <= 0) return false;
    const uint16_t *chars = g_il2cpp.string_chars(s);
    if (!chars) return false;
    int n = WideCharToMultiByte(CP_UTF8, 0, (LPCWCH)chars, len, out, (int)(cap - 1u), NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
        return false;
    }
    out[n] = '\0';
    return true;
}

static bool get_uobj_name(Il2CppObject *obj, char *out, size_t cap) {
    if (!out || cap == 0u) return false;
    out[0] = '\0';
    if (!is_unity_alive(obj) || !g_mi_uobj_get_name) return false;
    bool ok = false;
    Il2CppString *s = (Il2CppString *)s2cp_il2cpp_invoke_safe(g_mi_uobj_get_name, obj, NULL, &ok);
    if (!ok || !s) return false;
    return il2cpp_str_to_utf8(s, out, cap);
}

static bool query_palette_color(Il2CppObject *mgr, int32_t style, ui_color_t *out_col) {
    if (!mgr || !g_mi_im_get_color || !g_il2cpp.object_unbox || !out_col) return false;
    void *a[1] = { &style };
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_im_get_color, mgr, a, &ok);
    if (!ok || !res) return false;
    const ui_color_t *c = (const ui_color_t *)g_il2cpp.object_unbox(res);
    if (!c || !s2cp_is_readable_ptr(c, sizeof(ui_color_t))) return false;
    if (!isfinite(c->r) || !isfinite(c->g) || !isfinite(c->b) || !isfinite(c->a)) return false;
    if (c->a <= 0.05f) return false;
    *out_col = *c;
    return true;
}

static void resolve_native_theme_and_assets(void) {
    if (g_ui.theme_resolved) return;
    if (!g_cls_iface_mgr || !g_mi_im_get_inst || !g_mi_im_get_theme) return;

    Il2CppObject *mgr = NULL;
    Il2CppObject *theme = NULL;
    bool ok_inst = false;
    mgr = s2cp_il2cpp_invoke_safe(g_mi_im_get_inst, NULL, NULL, &ok_inst);
    if (!ok_inst || !is_managed_obj_alive(mgr)) {
        return;
    }

    bool ok_thm = false;
    theme = s2cp_il2cpp_invoke_safe(g_mi_im_get_theme, mgr, NULL, &ok_thm);
    if (!ok_thm || !is_managed_obj_alive(theme)) {
        return;
    }

    /* PaletteStyle: 0=ListHeadline, 2=ButtonDarker, 3=ButtonBrighter, 5=ListOverlayDark,
     * 8=MenubackgroundWindow, 9=Screendarkening, 10=Whitetoned, 11=Lightgraytoned,
     * 12=Graytoned, 15=Yellow, 16=Orange, 17=Red, 18=Green */
    ui_color_t c;
    int applied_colors = 0;

    if (query_palette_color(mgr, 9, &c)) {
        if (c.a < 0.72f) c.a = 0.72f;
        if (c.a > 0.88f) c.a = 0.88f;
        g_pal.backdrop = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 8, &c) && c.r < 0.25f && c.g < 0.25f && c.b < 0.25f) {
        if (c.a < 0.96f) c.a = 0.96f;
        g_pal.panel_bg = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 0, &c) && c.r < 0.25f && c.g < 0.25f && c.b < 0.25f) {
        c.a = 1.00f;
        g_pal.header_bg = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 5, &c) && c.r < 0.22f && c.g < 0.22f && c.b < 0.22f) {
        if (c.a < 0.95f) c.a = 0.95f;
        g_pal.viewport_bg = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 2, &c) && c.r < 0.35f && c.g < 0.35f && c.b < 0.35f) {
        c.a = 1.00f;
        g_pal.btn_idle = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 3, &c) && (c.r + c.g + c.b) > 0.30f) {
        c.a = 1.00f;
        g_pal.btn_hover = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 16, &c) && c.r > 0.40f) {
        c.a = 1.00f;
        g_pal.accent = c;
        g_pal.btn_save = (ui_color_t){ c.r * 0.82f, c.g * 0.80f, c.b * 0.80f, 1.00f };
        g_pal.btn_save_hov = c;
        g_pal.accent_dim = (ui_color_t){ c.r * 0.70f, c.g * 0.68f, c.b * 0.80f, 1.00f };
        g_pal.fill = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 15, &c) && (c.r + c.g) > 0.70f) {
        c.a = 1.00f;
        g_pal.text_accent = c;
        g_pal.text_warn = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 17, &c) && c.r > 0.40f) {
        c.a = 1.00f;
        g_pal.text_error = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 18, &c) && c.g > 0.35f) {
        c.a = 1.00f;
        g_pal.text_ok = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 10, &c) && (c.r + c.g + c.b) > 1.80f) {
        c.a = 1.00f;
        g_pal.text_main = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 11, &c) && (c.r + c.g + c.b) > 1.00f) {
        c.a = 0.95f;
        g_pal.border_bright = c;
        ++applied_colors;
    }
    if (query_palette_color(mgr, 12, &c) && (c.r + c.g + c.b) > 0.60f) {
        c.a = 1.00f;
        g_pal.text_dim = c;
        ++applied_colors;
    }

    /* Extract Theme sprites & Theme.paragraph_main.tmpFont safely via il2cpp_field_get_value + guarded value_box */
    if (g_cls_theme && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_value) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            FieldInfo *fld_bg = g_il2cpp.class_get_field_from_name(g_cls_theme, "Simple_Spr_Bg");
            FieldInfo *fld_int = g_il2cpp.class_get_field_from_name(g_cls_theme, "Simple_Spr_Interior_Bg");
            if (fld_bg) {
                Il2CppObject *spr = NULL;
                g_il2cpp.field_get_value(theme, fld_bg, &spr);
                if (is_unity_alive(spr)) {
                    if (g_ui.theme_spr_bg_gc != 0u) {
                        safe_gchandle_free(g_ui.theme_spr_bg_gc);
                        g_ui.theme_spr_bg_gc = 0u;
                    }
                    g_ui.theme_spr_bg = spr;
                    g_ui.theme_spr_bg_gc = safe_gchandle_new(spr, false);
                }
            }
            if (fld_int) {
                Il2CppObject *spr = NULL;
                g_il2cpp.field_get_value(theme, fld_int, &spr);
                if (is_unity_alive(spr)) {
                    if (g_ui.theme_spr_int_gc != 0u) {
                        safe_gchandle_free(g_ui.theme_spr_int_gc);
                        g_ui.theme_spr_int_gc = 0u;
                    }
                    g_ui.theme_spr_int = spr;
                    g_ui.theme_spr_int_gc = safe_gchandle_new(spr, false);
                }
            }

            if (g_cls_typography) {
                FieldInfo *fld_para = g_il2cpp.class_get_field_from_name(g_cls_theme, "paragraph_main");
                FieldInfo *fld_tmpf = g_il2cpp.class_get_field_from_name(g_cls_typography, "tmpFont");
                if (fld_para && fld_tmpf) {
                    bool is_vt = (g_il2cpp.class_is_valuetype && g_il2cpp.class_is_valuetype(g_cls_typography));
                    Il2CppObject *typo_obj = NULL;
                    if (is_vt) {
                        if (g_il2cpp.value_box && g_il2cpp.class_instance_size) {
                            uint32_t box_sz = g_il2cpp.class_instance_size(g_cls_typography);
                            uint32_t hdr_sz = g_il2cpp.object_header_size ? g_il2cpp.object_header_size : 16u;
                            uint32_t val_sz = (box_sz > hdr_sz) ? (box_sz - hdr_sz) : 0u;
                            if (val_sz > 0u && val_sz <= 256u) {
                                uint8_t raw_typo[256];
                                memset(raw_typo, 0, sizeof(raw_typo));
                                g_il2cpp.field_get_value(theme, fld_para, raw_typo);
                                Il2CppObject *boxed_typo = g_il2cpp.value_box(g_cls_typography, raw_typo);
                                if (boxed_typo && s2cp_is_readable_ptr(boxed_typo, box_sz)) {
                                    typo_obj = boxed_typo;
                                }
                            }
                        }
                    } else {
                        g_il2cpp.field_get_value(theme, fld_para, &typo_obj);
                    }
                    if (is_managed_obj_alive(typo_obj)) {
                        Il2CppObject *tfont = NULL;
                        g_il2cpp.field_get_value(typo_obj, fld_tmpf, &tfont);
                        if (is_unity_alive(tfont)) {
                            if (g_ui.theme_font_gc != 0u) {
                                safe_gchandle_free(g_ui.theme_font_gc);
                                g_ui.theme_font_gc = 0u;
                            }
                            g_ui.theme_font = tfont;
                            g_ui.theme_font_gc = safe_gchandle_new(tfont, false);
                        }
                    }
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "ERR: VEH caught fault 0x%08lX reading InterfaceManager Theme",
                     (unsigned long)guard.caught_code);
        }
    }

    g_ui.theme_resolved = true;
    char tfont_name[128] = "";
    Il2CppObject *tfont_live = resolve_pinned_unity_obj(&g_ui.theme_font_gc, &g_ui.theme_font);
    Il2CppObject *spr_bg_live = resolve_pinned_unity_obj(&g_ui.theme_spr_bg_gc, &g_ui.theme_spr_bg);
    Il2CppObject *spr_int_live = resolve_pinned_unity_obj(&g_ui.theme_spr_int_gc, &g_ui.theme_spr_int);
    if (is_unity_alive(tfont_live)) {
        (void)get_uobj_name(tfont_live, tfont_name, sizeof(tfont_name));
    }
    s2cp_log(1, "ConfigUI: InterfaceManager theme resolved (colors=%d, spr_bg=%d, spr_int=%d, theme_font='%s')",
             applied_colors,
             is_unity_alive(spr_bg_live) ? 1 : 0,
             is_unity_alive(spr_int_live) ? 1 : 0,
             tfont_name[0] ? tfont_name : "(none)");
}

static void apply_theme_to_built_ui(void) {
    if (!g_ui.built || !g_ui.theme_resolved || g_ui.theme_applied_to_tree) return;
    g_ui.theme_applied_to_tree = true;

    invoke_set_color1(g_mi_img_set_color, g_ui.backdrop_img, g_pal.backdrop);
    invoke_set_color1(g_mi_img_set_color, g_ui.panel_img, g_pal.panel_bg);
    invoke_set_color1(g_mi_img_set_color, g_ui.hdr_img, g_pal.header_bg);
    invoke_set_color1(g_mi_img_set_color, g_ui.hdr_div_img, g_pal.border);
    invoke_set_color1(g_mi_img_set_color, g_ui.viewport_img, g_pal.viewport_bg);
    invoke_set_color1(g_mi_img_set_color, g_ui.sb_track_img, g_pal.track);
    invoke_set_color1(g_mi_img_set_color, g_ui.sb_thumb_img, g_pal.fill);
    invoke_set_color1(g_mi_img_set_color, g_ui.insp_div_img, g_pal.border);
    invoke_set_color1(g_mi_img_set_color, g_ui.insp_img, g_pal.insp_bg);
    invoke_set_color1(g_mi_img_set_color, g_ui.panel_top_accent_img, g_pal.accent);
    invoke_set_color1(g_mi_img_set_color, g_ui.pill_img, g_pal.border);
    invoke_set_color1(g_mi_img_set_color, g_ui.pill_stripe_img, g_pal.accent);
    invoke_set_color1(g_mi_tmp_set_color, g_ui.pill_lbl, g_pal.text_main);
    invoke_set_color1(g_mi_tmp_set_color, g_ui.lbl_version, g_pal.text_accent);
    invoke_set_color1(g_mi_tmp_set_color, g_ui.lbl_ftr_hint, g_pal.text_dim);

    for (size_t i = 0u; i < 4u; ++i) {
        invoke_set_color1(g_mi_img_set_color, g_ui.panel_border_imgs[i], g_pal.border_bright);
    }

    Il2CppObject *spr_bg = resolve_pinned_unity_obj(&g_ui.theme_spr_bg_gc, &g_ui.theme_spr_bg);
    if (is_unity_alive(g_ui.panel_frame_img) && is_unity_alive(spr_bg) &&
        g_mi_img_set_sprite && g_mi_img_set_type) {
        void *sa[1] = { spr_bg };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_img_set_sprite, g_ui.panel_frame_img, sa, &ok);
        invoke_set_i32_1(g_mi_img_set_type, g_ui.panel_frame_img, 1); /* Image.Type.Sliced */
        if (g_mi_img_set_ppu) {
            invoke_set_f32_1(g_mi_img_set_ppu, g_ui.panel_frame_img, 1.0f);
        }
        invoke_set_color1(g_mi_img_set_color, g_ui.panel_frame_img,
                          (ui_color_t){ 0.80f, 0.82f, 0.84f, 0.12f });
    }
}

/* ---------------- Cyrillic Font Discovery (Multi-Frame Retry) ---------------- */

static bool font_has_cyrillic(Il2CppObject *font, bool allow_fallbacks) {
    if (!is_unity_alive(font)) return false;

    static const uint16_t kCyrProbe[] = {
        0x0414u, /* Д */
        0x0416u, /* Ж */
        0x0419u, /* Й */
        0x0426u, /* Ц */
        0x0429u, /* Щ */
        0x0424u, /* Ф */
        0x042Bu, /* Ы */
        0x042Fu  /* Я */
    };
    const size_t n_chars = sizeof(kCyrProbe) / sizeof(kCyrProbe[0]);

    for (size_t i = 0u; i < n_chars; ++i) {
        uint16_t ch = kCyrProbe[i];
        bool found = false;

        if (g_mi_font_has_char3) {
            uint8_t fb = allow_fallbacks ? 1u : 0u;
            uint8_t try_add = 1u;
            void *a[3] = { &ch, &fb, &try_add };
            bool ok = false;
            Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_font_has_char3, font, a, &ok);
            if (ok && res && g_il2cpp.object_unbox) {
                const uint8_t *p = (const uint8_t *)g_il2cpp.object_unbox(res);
                if (p && *p != 0u) found = true;
            }
        }
        if (!found && !allow_fallbacks && g_mi_font_has_char1) {
            uint32_t ch32 = (uint32_t)ch;
            uint16_t ch16 = ch;
            void *a[1] = { g_font_has_char1_is_char ? (void *)&ch16 : (void *)&ch32 };
            bool ok = false;
            Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_font_has_char1, font, a, &ok);
            if (ok && res && g_il2cpp.object_unbox) {
                const uint8_t *p = (const uint8_t *)g_il2cpp.object_unbox(res);
                if (p && *p != 0u) found = true;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

static int font_priority_score(const char *name, bool is_theme_font) {
    if (name && strstr(name, "S2_Machine_Police") != NULL) {
        return -1;
    }
    if (is_theme_font) {
        return 100;
    }
    if (name) {
        if (strstr(name, "NEW_2_NormalText - PCTL Regular") != NULL) return 95;
        if (strstr(name, "NEW_2_NormalText - PCTL Bold") != NULL) return 90;
        if (strstr(name, "PCTL") != NULL) return 85;
        if (strstr(name, "Roboto-Bold") != NULL) return 70;
        if (strstr(name, "LiberationSans") != NULL) return 65;
    }
    return 10;
}

static void apply_font_to_all_labels(Il2CppObject *font) {
    if (!is_unity_alive(font) || !g_mi_tmp_set_font) return;
    void *fa[1] = { font };
    for (size_t i = 0u; i < g_ui.all_label_count; ++i) {
        Il2CppObject *lbl = g_ui.all_labels[i];
        if (!is_unity_alive(lbl)) continue;
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_tmp_set_font, lbl, fa, &ok);
        if (g_mi_tmp_force_update) {
            uint8_t ig = 0u;
            uint8_t rep = 1u;
            void *ua[2] = { &ig, &rep };
            (void)s2cp_il2cpp_invoke_safe(g_mi_tmp_force_update, lbl, ua, &ok);
        }
    }
}

static void probe_cyrillic_font_if_needed(uint64_t now_ms, bool force) {
    Il2CppObject *existing_font = resolve_pinned_unity_obj(&g_ui.cyrillic_font_gc, &g_ui.cyrillic_font);
    if (is_unity_alive(existing_font)) {
        return;
    }
    if (!force && now_ms - g_ui.last_font_probe_ms < S2CP_UI_FONT_RETRY_MS) {
        return;
    }
    g_ui.last_font_probe_ms = now_ms;

    Il2CppObject *best_direct = NULL;
    int best_direct_score = -100;
    char best_direct_name[128] = "";

    Il2CppObject *best_fallback = NULL;
    int best_fallback_score = -100;
    char best_fallback_name[128] = "";

    /* Priority 1: Theme.paragraph_main.tmpFont */
    Il2CppObject *theme_font = resolve_pinned_unity_obj(&g_ui.theme_font_gc, &g_ui.theme_font);
    if (is_unity_alive(theme_font)) {
        char nm[128] = "";
        (void)get_uobj_name(theme_font, nm, sizeof(nm));
        int sc = font_priority_score(nm, true);
        if (sc >= 0) {
            if (font_has_cyrillic(theme_font, false)) {
                best_direct = theme_font;
                best_direct_score = sc;
                snprintf(best_direct_name, sizeof(best_direct_name), "%s", nm);
            } else if (font_has_cyrillic(theme_font, true)) {
                best_fallback = theme_font;
                best_fallback_score = sc;
                snprintf(best_fallback_name, sizeof(best_fallback_name), "%s", nm);
            }
        }
    }

    /* Priority 2..4: Resources.FindObjectsOfTypeAll(typeof(TMP_FontAsset)) */
    if (g_cls_tmp_font && g_mi_res_find_all) {
        Il2CppObject *font_type = get_sys_type(g_cls_tmp_font);
        if (font_type) {
            void *a[1] = { font_type };
            bool ok = false;
            Il2CppArray *arr = (Il2CppArray *)s2cp_il2cpp_invoke_safe(g_mi_res_find_all, NULL, a, &ok);
            if (ok && arr) {
                uint32_t len = 0u;
                Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &len);
                if (elems) {
                    for (uint32_t i = 0u; i < len; ++i) {
                        Il2CppObject *cand = elems[i];
                        if (!is_unity_alive(cand)) continue;
                        char nm[128] = "";
                        (void)get_uobj_name(cand, nm, sizeof(nm));
                        int sc = font_priority_score(nm, false);
                        if (sc < 0) continue; /* Exclude S2_Machine_Police SDF */

                        if (sc > best_direct_score && font_has_cyrillic(cand, false)) {
                            best_direct = cand;
                            best_direct_score = sc;
                            snprintf(best_direct_name, sizeof(best_direct_name), "%s", nm);
                        } else if (!best_direct && sc > best_fallback_score && font_has_cyrillic(cand, true)) {
                            best_fallback = cand;
                            best_fallback_score = sc;
                            snprintf(best_fallback_name, sizeof(best_fallback_name), "%s", nm);
                        }
                    }
                }
            }
        }
    }

    /* Priority 5: TMP_Settings.defaultFontAsset */
    if (!best_direct && g_mi_tmps_get_default) {
        bool ok = false;
        Il2CppObject *def_font = s2cp_il2cpp_invoke_safe(g_mi_tmps_get_default, NULL, NULL, &ok);
        if (ok && is_unity_alive(def_font)) {
            char nm[128] = "";
            (void)get_uobj_name(def_font, nm, sizeof(nm));
            int sc = font_priority_score(nm, false);
            if (sc >= 0) {
                if (sc > best_direct_score && font_has_cyrillic(def_font, false)) {
                    best_direct = def_font;
                    best_direct_score = sc;
                    snprintf(best_direct_name, sizeof(best_direct_name), "%s", nm);
                } else if (sc > best_fallback_score && font_has_cyrillic(def_font, true)) {
                    best_fallback = def_font;
                    best_fallback_score = sc;
                    snprintf(best_fallback_name, sizeof(best_fallback_name), "%s", nm);
                }
            }
        }
    }

    Il2CppObject *chosen = best_direct ? best_direct : best_fallback;
    if (is_unity_alive(chosen)) {
        if (g_ui.cyrillic_font_gc != 0u) {
            safe_gchandle_free(g_ui.cyrillic_font_gc);
            g_ui.cyrillic_font_gc = 0u;
        }
        g_ui.cyrillic_font = chosen;
        g_ui.cyrillic_font_gc = safe_gchandle_new(chosen, false);
        if (!g_ui.font_logged) {
            g_ui.font_logged = true;
            const char *chosen_nm = best_direct ? best_direct_name : best_fallback_name;
            s2cp_log(1, "ConfigUI: discovered Cyrillic TMP_FontAsset '%s' (%s, prio=%d)",
                     chosen_nm[0] ? chosen_nm : "(unnamed)",
                     best_direct ? "direct Cyrillic" : "fallback chain",
                     best_direct ? best_direct_score : best_fallback_score);
        }
        apply_font_to_all_labels(chosen);
    }
}

/* ---------------- Hit-Testing & Coordinate Mapping ---------------- */

static bool get_mouse_screen_pos(ui_vec2_t *out_pos, float *out_scroll_y, bool *out_down, bool *out_held) {
    if (out_pos) { out_pos->x = -9999.0f; out_pos->y = -9999.0f; }
    if (out_scroll_y) *out_scroll_y = 0.0f;
    if (out_down) *out_down = false;
    if (out_held) *out_held = false;

    if (!g_il2cpp.object_unbox) {
        g_ui.prev_mouse_held = false;
        return false;
    }

    Il2CppObject *mouse = NULL;
    Il2CppObject *dev = NULL;
    bool is_mouse = false;

    if (g_mi_mouse_get_cur) {
        bool ok_m = false;
        mouse = s2cp_il2cpp_invoke_safe(g_mi_mouse_get_cur, NULL, NULL, &ok_m);
        if (ok_m && mouse && s2cp_is_readable_ptr(mouse, 16u)) {
            dev = mouse;
            is_mouse = true;
        }
    }
    if (!dev && g_mi_ptr_get_cur) {
        bool ok_p = false;
        Il2CppObject *ptr = s2cp_il2cpp_invoke_safe(g_mi_ptr_get_cur, NULL, NULL, &ok_p);
        if (ok_p && ptr && s2cp_is_readable_ptr(ptr, 16u)) {
            dev = ptr;
        }
    }
    if (!dev) {
        g_ui.prev_mouse_held = false;
        return false;
    }

    bool have_pos = false;
    if (g_mi_ptr_get_pos && g_mi_ctrl_read_val_obj) {
        bool ok_pos = false;
        Il2CppObject *pos_ctrl = s2cp_il2cpp_invoke_safe(g_mi_ptr_get_pos, dev, NULL, &ok_pos);
        if (ok_pos && pos_ctrl && s2cp_is_readable_ptr(pos_ctrl, 16u)) {
            void *a[1] = { pos_ctrl };
            bool ok_rv = false;
            Il2CppObject *boxed_v2 = s2cp_il2cpp_invoke_safe(g_mi_ctrl_read_val_obj, NULL, a, &ok_rv);
            if (ok_rv && boxed_v2) {
                const ui_vec2_t *v2 = (const ui_vec2_t *)g_il2cpp.object_unbox(boxed_v2);
                if (v2 && s2cp_is_readable_ptr(v2, sizeof(ui_vec2_t)) &&
                    isfinite(v2->x) && isfinite(v2->y) &&
                    v2->x >= 0.0f && v2->y >= 0.0f) {
                    if (out_pos) {
                        out_pos->x = v2->x;
                        out_pos->y = v2->y;
                    }
                    have_pos = true;
                }
            }
        }
    }

    Il2CppObject *btn_ctrl = NULL;
    const MethodInfo *btn_getter = is_mouse ? g_mi_mouse_get_left : g_mi_ptr_get_press;
    if (btn_getter) {
        bool ok_b = false;
        Il2CppObject *b = s2cp_il2cpp_invoke_safe(btn_getter, dev, NULL, &ok_b);
        if (ok_b && b && s2cp_is_readable_ptr(b, 16u)) {
            btn_ctrl = b;
        }
    }

    bool was_pressed = false;
    bool is_held = false;
    bool was_released = false;
    if (btn_ctrl) {
        if (g_mi_btn_was_pressed) {
            (void)invoke_bool0(g_mi_btn_was_pressed, btn_ctrl, &was_pressed);
        }
        if (g_mi_btn_is_pressed) {
            (void)invoke_bool0(g_mi_btn_is_pressed, btn_ctrl, &is_held);
        }
        if (g_mi_btn_was_released) {
            (void)invoke_bool0(g_mi_btn_was_released, btn_ctrl, &was_released);
        }
    }
    (void)was_released;

    bool mouse_down = was_pressed || (is_held && !g_ui.prev_mouse_held);
    g_ui.prev_mouse_held = is_held;
    if (out_down) *out_down = mouse_down;
    if (out_held) *out_held = is_held;

    if (out_scroll_y && is_mouse && g_mi_mouse_get_scroll && g_mi_ctrl_read_val_obj) {
        bool ok_sc = false;
        Il2CppObject *sc_ctrl = s2cp_il2cpp_invoke_safe(g_mi_mouse_get_scroll, dev, NULL, &ok_sc);
        if (ok_sc && sc_ctrl && s2cp_is_readable_ptr(sc_ctrl, 16u)) {
            void *a[1] = { sc_ctrl };
            bool ok_rv = false;
            Il2CppObject *boxed_sc = s2cp_il2cpp_invoke_safe(g_mi_ctrl_read_val_obj, NULL, a, &ok_rv);
            if (ok_rv && boxed_sc) {
                const ui_vec2_t *sc = (const ui_vec2_t *)g_il2cpp.object_unbox(boxed_sc);
                if (sc && s2cp_is_readable_ptr(sc, sizeof(ui_vec2_t)) && isfinite(sc->y)) {
                    float sy = sc->y;
                    if (fabsf(sy) >= 20.0f) {
                        sy /= 120.0f;
                    }
                    if (sy < -8.0f) sy = -8.0f;
                    if (sy > 8.0f) sy = 8.0f;
                    *out_scroll_y = sy;
                }
            }
        }
    }

    return have_pos;
}

static bool hit_test_rt(Il2CppObject *rt, ui_vec2_t screen_pt) {
    if (!is_unity_alive(rt) || !g_il2cpp.object_unbox) return false;
    if (g_mi_rtu_contains) {
        void *a[3] = { rt, &screen_pt, NULL };
        bool ok = false;
        Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_rtu_contains, NULL, a, &ok);
        if (!ok || !res) return false;
        const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(res);
        return (b && *b != 0u);
    }
    if (g_mi_rtu_contains_2arg) {
        void *a[2] = { rt, &screen_pt };
        bool ok = false;
        Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_rtu_contains_2arg, NULL, a, &ok);
        if (!ok || !res) return false;
        const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(res);
        return (b && *b != 0u);
    }
    return false;
}

static bool rt_get_rect(Il2CppObject *rt, ui_rect_t *out_rect) {
    if (!is_unity_alive(rt) || !out_rect || !g_mi_rt_get_rect || !g_il2cpp.object_unbox) return false;
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_rt_get_rect, rt, NULL, &ok);
    if (!ok || !res) return false;
    const ui_rect_t *r = (const ui_rect_t *)g_il2cpp.object_unbox(res);
    if (!r || !s2cp_is_readable_ptr(r, sizeof(ui_rect_t))) return false;
    if (!isfinite(r->width) || !isfinite(r->height)) return false;
    *out_rect = *r;
    return true;
}

static bool rt_screen_to_normalized(Il2CppObject *rt, ui_vec2_t screen_pt, float *out_nx, float *out_ny) {
    if (!is_unity_alive(rt) || !g_mi_rtu_screen_to_local || !g_il2cpp.object_unbox) return false;
    ui_rect_t r;
    if (!rt_get_rect(rt, &r) || r.width <= 1.0f || r.height <= 1.0f) return false;

    ui_vec2_t local_pt = { 0.0f, 0.0f };
    void *a[4] = { rt, &screen_pt, NULL, &local_pt };
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_rtu_screen_to_local, NULL, a, &ok);
    if (!ok || !res) return false;
    const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(res);
    if (!b || *b == 0u) return false;

    if (out_nx) {
        float nx = (local_pt.x - r.x) / r.width;
        if (nx < 0.0f) nx = 0.0f;
        if (nx > 1.0f) nx = 1.0f;
        *out_nx = nx;
    }
    if (out_ny) {
        float ny = 1.0f - (local_pt.y - r.y) / r.height;
        if (ny < 0.0f) ny = 0.0f;
        if (ny > 1.0f) ny = 1.0f;
        *out_ny = ny;
    }
    return true;
}

/* ---------------- Keyboard Polling & Key Repeat ---------------- */

static Il2CppObject *kb_get_btn(Il2CppObject *kb, const MethodInfo *getter) {
    if (!kb || !getter) return NULL;
    bool ok = false;
    Il2CppObject *btn = s2cp_il2cpp_invoke_safe(getter, kb, NULL, &ok);
    return (ok && btn && s2cp_is_readable_ptr(btn, 16u)) ? btn : NULL;
}

static bool kb_btn_was_pressed(Il2CppObject *kb, const MethodInfo *getter) {
    Il2CppObject *btn = kb_get_btn(kb, getter);
    bool val = false;
    return btn && invoke_bool0(g_mi_btn_was_pressed, btn, &val) && val;
}

static bool kb_btn_is_pressed(Il2CppObject *kb, const MethodInfo *getter) {
    Il2CppObject *btn = kb_get_btn(kb, getter);
    bool val = false;
    return btn && invoke_bool0(g_mi_btn_is_pressed, btn, &val) && val;
}

static bool kb_is_shift_held(Il2CppObject *kb) {
    if (kb_btn_is_pressed(kb, g_mi_kb_shift)) return true;
    if (kb_btn_is_pressed(kb, g_mi_kb_lshift)) return true;
    if (kb_btn_is_pressed(kb, g_mi_kb_rshift)) return true;
    return false;
}

/* ---------------- Cursor, Chat-Source Input & Pause Isolation ---------------- */

static bool is_pause_menu_open(void) {
    if (!g_mi_pause_get_inst) return false;
    bool ok = false;
    Il2CppObject *inst = s2cp_il2cpp_invoke_safe(g_mi_pause_get_inst, NULL, NULL, &ok);
    if (!ok || !is_unity_alive(inst)) return false;

    bool val = false;
    if (g_mi_pause_is_open && invoke_bool0(g_mi_pause_is_open, inst, &val) && val) {
        return true;
    }
    if (g_mi_pause_is_any_menu && invoke_bool0(g_mi_pause_is_any_menu, inst, &val) && val) {
        return true;
    }
    return false;
}

static bool is_main_menu_or_lobby(void) {
    if (g_mi_fw_get_campaign && g_mi_camp_is_mainmenu) {
        bool ok = false;
        Il2CppObject *camp = s2cp_il2cpp_invoke_safe(g_mi_fw_get_campaign, NULL, NULL, &ok);
        if (ok) {
            if (!is_managed_obj_alive(camp)) {
                return true;
            }
            bool is_mm = false;
            if (invoke_bool0(g_mi_camp_is_mainmenu, camp, &is_mm) && is_mm) {
                return true;
            }
        }
    }
    return !s2cp_gameplay_is_in_active_run();
}

static bool is_any_game_menu_active(void) {
    if (!g_mi_pause_get_inst || !g_mi_pause_is_any_menu) return false;
    bool ok = false;
    Il2CppObject *inst = s2cp_il2cpp_invoke_safe(g_mi_pause_get_inst, NULL, NULL, &ok);
    if (!ok || !is_unity_alive(inst)) return false;

    bool val = false;
    return invoke_bool0(g_mi_pause_is_any_menu, inst, &val) && val;
}

static void clear_ui_selection(void) {
    if (!g_mi_evtsys_get_cur || !g_mi_evtsys_set_sel) return;
    bool ok = false;
    Il2CppObject *es = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_cur, NULL, NULL, &ok);
    if (!ok || !is_unity_alive(es)) return;
    void *a[1] = { NULL };
    (void)s2cp_il2cpp_invoke_safe(g_mi_evtsys_set_sel, es, a, &ok);
}

static void enforce_send_nav_disabled(void) {
    if (!g_mi_evtsys_get_cur || !g_mi_evtsys_set_nav) return;
    bool ok = false;
    Il2CppObject *es = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_cur, NULL, NULL, &ok);
    if (!ok || !is_unity_alive(es)) return;
    if (g_mi_evtsys_get_nav) {
        bool nav = false;
        if (invoke_bool0(g_mi_evtsys_get_nav, es, &nav) && !nav) {
            return;
        }
    }
    invoke_set_bool1(g_mi_evtsys_set_nav, es, false);
}

static void snapshot_and_disable_nav_events(void) {
    g_ui.has_saved_send_nav_events = false;
    if (g_ui.evtsys_handle != 0u) {
        safe_gchandle_free(g_ui.evtsys_handle);
        g_ui.evtsys_handle = 0u;
    }
    if (!g_mi_evtsys_get_cur || !g_mi_evtsys_set_nav) return;
    bool ok = false;
    Il2CppObject *es = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_cur, NULL, NULL, &ok);
    if (!ok || !is_unity_alive(es)) return;

    bool nav = true;
    if (g_mi_evtsys_get_nav) {
        (void)invoke_bool0(g_mi_evtsys_get_nav, es, &nav);
    }
    g_ui.saved_send_nav_events = nav;
    g_ui.has_saved_send_nav_events = true;
    g_ui.evtsys_handle = safe_gchandle_new(es, false);
    invoke_set_bool1(g_mi_evtsys_set_nav, es, false);
}

static void restore_nav_events(void) {
    Il2CppObject *es = NULL;
    if (g_ui.evtsys_handle != 0u) {
        es = safe_gchandle_get_target(g_ui.evtsys_handle);
        safe_gchandle_free(g_ui.evtsys_handle);
        g_ui.evtsys_handle = 0u;
    }
    if (!is_unity_alive(es) && g_mi_evtsys_get_cur) {
        bool ok = false;
        Il2CppObject *cur = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_cur, NULL, NULL, &ok);
        if (ok && is_unity_alive(cur)) es = cur;
    }
    if (g_ui.has_saved_send_nav_events && is_unity_alive(es) && g_mi_evtsys_set_nav) {
        invoke_set_bool1(g_mi_evtsys_set_nav, es, g_ui.saved_send_nav_events);
    }
    g_ui.has_saved_send_nav_events = false;
}

static Il2CppObject *find_active_ui_input_module(void) {
    if (!g_cls_input_ui_mod) return NULL;
    if (g_mi_evtsys_get_cur && g_mi_comp_get_comp) {
        bool ok = false;
        Il2CppObject *es = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_cur, NULL, NULL, &ok);
        if (ok && is_unity_alive(es)) {
            Il2CppObject *mod_type = get_sys_type(g_cls_input_ui_mod);
            if (mod_type) {
                void *a[1] = { mod_type };
                bool gok = false;
                Il2CppObject *mod = s2cp_il2cpp_invoke_safe(g_mi_comp_get_comp, es, a, &gok);
                if (gok && is_unity_alive(mod)) {
                    return mod;
                }
            }
        }
    }
    if (g_mi_uobj_find_all && is_class_subclass_of(g_cls_input_ui_mod, g_cls_uobj)) {
        Il2CppObject *mod_type = get_sys_type(g_cls_input_ui_mod);
        if (mod_type) {
            void *a[1] = { mod_type };
            bool ok = false;
            Il2CppArray *arr = (Il2CppArray *)s2cp_il2cpp_invoke_safe(g_mi_uobj_find_all, NULL, a, &ok);
            if (ok && arr) {
                uint32_t len = 0u;
                Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &len);
                if (elems) {
                    for (uint32_t i = 0u; i < len; ++i) {
                        if (is_unity_alive(elems[i])) return elems[i];
                    }
                }
            }
        }
    }
    return NULL;
}

static void snapshot_and_unlock_cursor_lock_behavior(void) {
    g_ui.has_saved_cursor_lock_behavior = false;
    if (g_ui.ui_mod_handle != 0u) {
        safe_gchandle_free(g_ui.ui_mod_handle);
        g_ui.ui_mod_handle = 0u;
    }
    if (!g_mi_uimod_get_lock_beh || !g_mi_uimod_set_lock_beh) return;
    Il2CppObject *mod = find_active_ui_input_module();
    if (!is_unity_alive(mod)) return;

    int32_t beh = 0;
    if (!invoke_i32_0(g_mi_uimod_get_lock_beh, mod, &beh)) return;

    g_ui.saved_cursor_lock_behavior = beh;
    g_ui.has_saved_cursor_lock_behavior = true;
    g_ui.ui_mod_handle = safe_gchandle_new(mod, false);
    if (beh == 1) { /* CursorLockBehavior.ScreenCenter -> OutsideScreen (0) */
        invoke_set_i32_1(g_mi_uimod_set_lock_beh, mod, 0);
    }
}

static void restore_cursor_lock_behavior(void) {
    Il2CppObject *mod = NULL;
    if (g_ui.ui_mod_handle != 0u) {
        mod = safe_gchandle_get_target(g_ui.ui_mod_handle);
        safe_gchandle_free(g_ui.ui_mod_handle);
        g_ui.ui_mod_handle = 0u;
    }
    if (!is_unity_alive(mod)) {
        mod = find_active_ui_input_module();
    }
    if (g_ui.has_saved_cursor_lock_behavior && is_unity_alive(mod) &&
        g_mi_uimod_set_lock_beh && g_ui.saved_cursor_lock_behavior != 0) {
        invoke_set_i32_1(g_mi_uimod_set_lock_beh, mod, g_ui.saved_cursor_lock_behavior);
    }
    g_ui.has_saved_cursor_lock_behavior = false;
}

static size_t collect_local_player_controllers(Il2CppObject **out_ctrls, size_t max_ctrls) {
    size_t count = 0u;
    if (!out_ctrls || max_ctrls == 0u) return 0u;

    /* Path 1: GameEntityManager.GetLocalPlayer() -> GameEntity.get_EntityController() */
    if (g_cls_entity_mgr && g_mi_em_get_local_player && g_mi_ent_get_ctrl) {
        Il2CppObject *ems[4] = { NULL, NULL, NULL, NULL };
        size_t em_count = 0u;
        if (g_mi_em_get_inst) {
            bool ok = false;
            Il2CppObject *em = s2cp_il2cpp_invoke_safe(g_mi_em_get_inst, NULL, NULL, &ok);
            if (ok && is_managed_obj_alive(em)) {
                ems[em_count++] = em;
            }
        }
        if (em_count == 0u && g_mi_uobj_find_all && is_class_subclass_of(g_cls_entity_mgr, g_cls_uobj)) {
            Il2CppObject *em_type = get_sys_type(g_cls_entity_mgr);
            if (em_type) {
                void *a[1] = { em_type };
                bool ok = false;
                Il2CppArray *arr = (Il2CppArray *)s2cp_il2cpp_invoke_safe(g_mi_uobj_find_all, NULL, a, &ok);
                if (ok && arr) {
                    uint32_t len = 0u;
                    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &len);
                    if (elems) {
                        for (uint32_t i = 0u; i < len && em_count < 4u; ++i) {
                            if (is_managed_obj_alive(elems[i])) {
                                ems[em_count++] = elems[i];
                            }
                        }
                    }
                }
            }
        }
        for (size_t i = 0u; i < em_count && count < max_ctrls; ++i) {
            bool ok_lp = false;
            Il2CppObject *lp = s2cp_il2cpp_invoke_safe(g_mi_em_get_local_player, ems[i], NULL, &ok_lp);
            if (!ok_lp || !is_managed_obj_alive(lp)) continue;
            bool ok_ctrl = false;
            Il2CppObject *ctrl = s2cp_il2cpp_invoke_safe(g_mi_ent_get_ctrl, lp, NULL, &ok_ctrl);
            if (!ok_ctrl || !is_managed_obj_alive(ctrl)) continue;
            if (g_cls_base_player_ctrl && g_il2cpp.object_get_class) {
                Il2CppClass *cc = g_il2cpp.object_get_class(ctrl);
                if (!is_class_subclass_of(cc, g_cls_base_player_ctrl)) continue;
            }
            bool dup = false;
            for (size_t j = 0u; j < count; ++j) {
                if (out_ctrls[j] == ctrl) { dup = true; break; }
            }
            if (!dup) out_ctrls[count++] = ctrl;
        }
    }

    /* Path 2: Direct FindObjectsOfType(typeof(BasePlayerController)) only if UnityEngine.Object */
    if (g_cls_base_player_ctrl && g_mi_uobj_find_all &&
        is_class_subclass_of(g_cls_base_player_ctrl, g_cls_uobj)) {
        Il2CppObject *bpc_type = get_sys_type(g_cls_base_player_ctrl);
        if (bpc_type) {
            void *a[1] = { bpc_type };
            bool ok = false;
            Il2CppArray *arr = (Il2CppArray *)s2cp_il2cpp_invoke_safe(g_mi_uobj_find_all, NULL, a, &ok);
            if (ok && arr) {
                uint32_t len = 0u;
                Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &len);
                if (elems) {
                    for (uint32_t i = 0u; i < len && count < max_ctrls; ++i) {
                        Il2CppObject *ctrl = elems[i];
                        if (!is_managed_obj_alive(ctrl)) continue;
                        bool dup = false;
                        for (size_t j = 0u; j < count; ++j) {
                            if (out_ctrls[j] == ctrl) { dup = true; break; }
                        }
                        if (!dup) out_ctrls[count++] = ctrl;
                    }
                }
            }
        }
    }

    return count;
}

static size_t sync_chat_source_registration(void) {
    if (!g_ui.open || !g_mi_bpc_reg_chat) {
        return 0u;
    }

    Il2CppObject *source = NULL;
    if (g_ui.chat_source_handle != 0u) {
        source = safe_gchandle_get_target(g_ui.chat_source_handle);
    }
    if (!is_unity_alive(source)) {
        if (g_ui.chat_source_handle != 0u) {
            safe_gchandle_free(g_ui.chat_source_handle);
            g_ui.chat_source_handle = 0u;
        }
        if (is_unity_alive(g_ui.root_go)) {
            source = g_ui.root_go;
            g_ui.chat_source_handle = safe_gchandle_new(source, false);
        } else {
            return 0u;
        }
    }

    /* Prune stale handles whose controller died/despawned */
    size_t active_tracked = 0u;
    for (size_t i = 0u; i < S2CP_UI_CHAT_CTRL_CAP; ++i) {
        if (!g_ui.registered_chat_valid[i]) continue;
        Il2CppObject *t = safe_gchandle_get_target(g_ui.registered_chat_handles[i]);
        if (!is_managed_obj_alive(t)) {
            if (g_ui.registered_chat_handles[i] != 0u) {
                safe_gchandle_free(g_ui.registered_chat_handles[i]);
            }
            g_ui.registered_chat_handles[i] = 0u;
            g_ui.registered_chat_valid[i] = false;
        } else {
            ++active_tracked;
        }
    }

    Il2CppObject *ctrls[S2CP_UI_CHAT_CTRL_CAP];
    size_t n = collect_local_player_controllers(ctrls, S2CP_UI_CHAT_CTRL_CAP);
    for (size_t c = 0u; c < n; ++c) {
        Il2CppObject *ctrl = ctrls[c];
        bool already = false;
        for (size_t i = 0u; i < S2CP_UI_CHAT_CTRL_CAP; ++i) {
            if (!g_ui.registered_chat_valid[i] || g_ui.registered_chat_handles[i] == 0u) continue;
            Il2CppObject *t = safe_gchandle_get_target(g_ui.registered_chat_handles[i]);
            if (t == ctrl) {
                already = true;
                break;
            }
        }
        if (already) continue;

        size_t free_slot = S2CP_UI_CHAT_CTRL_CAP;
        for (size_t i = 0u; i < S2CP_UI_CHAT_CTRL_CAP; ++i) {
            if (!g_ui.registered_chat_valid[i]) {
                free_slot = i;
                break;
            }
        }
        if (free_slot >= S2CP_UI_CHAT_CTRL_CAP) break;

        if (g_mi_bpc_reset_input) {
            bool ok_r = false;
            (void)s2cp_il2cpp_invoke_safe(g_mi_bpc_reset_input, ctrl, NULL, &ok_r);
        }
        void *a[1] = { source };
        bool ok_reg = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_bpc_reg_chat, ctrl, a, &ok_reg);
        if (ok_reg) {
            s2cp_gchandle_t h = safe_gchandle_new(ctrl, false);
            if (h != 0u) {
                g_ui.registered_chat_handles[free_slot] = h;
                g_ui.registered_chat_valid[free_slot] = true;
                ++active_tracked;
                s2cp_log(2, "ConfigUI: registered chat input blocker on BasePlayerController (slot=%zu)", free_slot);
            }
        }
    }
    return active_tracked;
}

static size_t unregister_all_chat_sources(void) {
    Il2CppObject *source = NULL;
    if (g_ui.chat_source_handle != 0u) {
        source = safe_gchandle_get_target(g_ui.chat_source_handle);
    }
    if (!source && is_unity_alive(g_ui.root_go)) {
        source = g_ui.root_go;
    }

    size_t unreg_count = 0u;
    for (size_t i = 0u; i < S2CP_UI_CHAT_CTRL_CAP; ++i) {
        if (!g_ui.registered_chat_valid[i]) continue;
        s2cp_gchandle_t h = g_ui.registered_chat_handles[i];
        if (h != 0u) {
            if (g_mi_bpc_unreg_chat && is_unity_alive(source)) {
                Il2CppObject *ctrl = safe_gchandle_get_target(h);
                if (is_managed_obj_alive(ctrl)) {
                    void *a[1] = { source };
                    bool ok = false;
                    (void)s2cp_il2cpp_invoke_safe(g_mi_bpc_unreg_chat, ctrl, a, &ok);
                    if (ok) ++unreg_count;
                }
            }
            safe_gchandle_free(h);
        }
        g_ui.registered_chat_handles[i] = 0u;
        g_ui.registered_chat_valid[i] = false;
    }

    if (g_ui.chat_source_handle != 0u) {
        safe_gchandle_free(g_ui.chat_source_handle);
    }
    g_ui.chat_source_handle = 0u;
    return unreg_count;
}

static void enforce_open_cursor(bool force) {
    if (g_mi_cursor_set_vis) {
        bool cur_vis = false;
        if (force || !g_mi_cursor_get_vis || !invoke_bool0(g_mi_cursor_get_vis, NULL, &cur_vis) || !cur_vis) {
            invoke_set_bool1(g_mi_cursor_set_vis, NULL, true);
        }
    }
    if (g_mi_cursor_set_lock) {
        int32_t cur_lock = -1;
        if (force || !g_mi_cursor_get_lock || !invoke_i32_0(g_mi_cursor_get_lock, NULL, &cur_lock) || cur_lock != 0) {
            invoke_set_i32_1(g_mi_cursor_set_lock, NULL, 0); /* CursorLockMode.None */
        }
    }
}

/* ---------------- Category / Data Helpers ---------------- */

static void rebuild_tab_list(void) {
    g_ui.tab_param_count = 0u;
    size_t total = s2cp_config_param_count();
    for (size_t i = 0u; i < total && g_ui.tab_param_count < S2CP_UI_ROW_POOL; ++i) {
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        if (d && d->category == g_ui.active_tab) {
            g_ui.tab_param_indices[g_ui.tab_param_count++] = i;
        }
    }
    if (g_ui.tab_param_count == 0u) {
        g_ui.selected_row = -1;
    } else if (g_ui.selected_row < 0 || (size_t)g_ui.selected_row >= g_ui.tab_param_count) {
        g_ui.selected_row = 0;
    }
    g_ui.scroll_px = 0.0f;
}

static float max_scroll_px(void) {
    if (g_ui.tab_param_count == 0u) return 0.0f;
    float gap = S2CP_UI_ROW_STRIDE - S2CP_UI_ROW_H;
    float content_h = (float)g_ui.tab_param_count * S2CP_UI_ROW_STRIDE - gap;
    float m = content_h - g_ui.viewport_h;
    return (m > 0.0f) ? m : 0.0f;
}

static void clamp_scroll(void) {
    float m = max_scroll_px();
    if (g_ui.scroll_px < 0.0f) g_ui.scroll_px = 0.0f;
    if (g_ui.scroll_px > m) g_ui.scroll_px = m;
}

static void ensure_row_visible(int32_t row) {
    if (row < 0 || (size_t)row >= g_ui.tab_param_count) return;
    float row_top = (float)row * S2CP_UI_ROW_STRIDE;
    float row_bot = row_top + S2CP_UI_ROW_H;
    if (row_top < g_ui.scroll_px) {
        g_ui.scroll_px = row_top;
    } else if (row_bot > g_ui.scroll_px + g_ui.viewport_h) {
        g_ui.scroll_px = row_bot - g_ui.viewport_h;
    }
    clamp_scroll();
}

static void set_status(const char *msg_en, const char *msg_ru, bool is_error) {
    const char *src = g_ui.lang_ru ? (msg_ru ? msg_ru : "") : (msg_en ? msg_en : "");
    snprintf(g_ui.status_msg, sizeof(g_ui.status_msg), "%s", src);
    g_ui.status_is_error = is_error;
}

static bool is_param_host_locked(size_t pidx, s2cp_session_mode_t mode) {
    const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(pidx);
    if (!d) return false;
    return (mode == S2CP_SESSION_LOBBY_CLIENT || mode == S2CP_SESSION_IN_RUN_CLIENT) &&
           d->host_authoritative;
}

static void set_locked_status_msg(size_t pidx, s2cp_session_mode_t mode) {
    if (is_param_host_locked(pidx, mode)) {
        set_status("Locked: controlled by co-op host (read-only).",
                   "Заблокировано: настройка управляется хостом (только чтение).", true);
    } else {
        set_status("Locked: gameplay settings cannot be changed during an active run.",
                   "Заблокировано: игровые правила нельзя менять во время активного забега.", true);
    }
}

static void cancel_text_edit(void) {
    g_ui.edit_param_idx = -1;
    g_ui.edit_buf[0] = '\0';
    g_ui.edit_replace_first = false;
}

static void sync_locked_fields_from_active(s2cp_config_t *dst,
                                           s2cp_session_mode_t mode,
                                           bool has_remote,
                                           const s2cp_config_t *remote_cfg) {
    if (!dst) return;
    s2cp_config_t active_cfg = g_cfg;
    s2cp_config_sanitize(&active_cfg);

    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (s2cp_config_is_param_editable(i, mode)) {
            continue;
        }
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        if (!d) continue;

        const s2cp_config_t *src = &active_cfg;
        if ((mode == S2CP_SESSION_LOBBY_CLIENT || mode == S2CP_SESSION_IN_RUN_CLIENT) &&
            d->host_authoritative && has_remote && remote_cfg) {
            src = remote_cfg;
        }
        char vbuf[64];
        if (s2cp_config_format_param_value(src, i, vbuf, sizeof(vbuf))) {
            bool clamped = false;
            (void)s2cp_config_set_param_from_string(dst, i, vbuf, &clamped);
        }
    }
}

static void sync_session_and_remote_config(bool on_open) {
    s2cp_session_mode_t mode = s2cp_net_get_session_mode();
    s2cp_config_t remote_cfg;
    uint16_t remote_seq = 0u;
    bool has_remote = s2cp_net_get_remote_host_config(&remote_cfg, &remote_seq);
    if (has_remote) {
        s2cp_config_sanitize(&remote_cfg);
    } else {
        memset(&remote_cfg, 0, sizeof(remote_cfg));
    }

    s2cp_config_t local_saved;
    s2cp_net_get_local_config(&local_saved);
    s2cp_config_sanitize(&local_saved);

    if (on_open) {
        g_ui.saved_cfg = local_saved;
        g_ui.draft_cfg = local_saved;
        sync_locked_fields_from_active(&g_ui.draft_cfg, mode, has_remote, &remote_cfg);
        g_ui.session_mode = mode;
        g_ui.prev_mode = mode;
        g_ui.has_remote_host_cfg = has_remote;
        g_ui.remote_host_cfg = remote_cfg;
        g_ui.remote_host_seq = remote_seq;
        return;
    }

    s2cp_session_mode_t prev = g_ui.prev_mode;
    bool was_client = (prev == S2CP_SESSION_LOBBY_CLIENT || prev == S2CP_SESSION_IN_RUN_CLIENT);
    bool is_client  = (mode == S2CP_SESSION_LOBBY_CLIENT || mode == S2CP_SESSION_IN_RUN_CLIENT);

    if (g_ui.edit_param_idx >= 0 &&
        !s2cp_config_is_param_editable((size_t)g_ui.edit_param_idx, mode)) {
        size_t locked_idx = (size_t)g_ui.edit_param_idx;
        cancel_text_edit();
        set_locked_status_msg(locked_idx, mode);
    }
    if (g_ui.dragging_slider_row >= 0 &&
        (size_t)g_ui.dragging_slider_row < g_ui.tab_param_count) {
        size_t drag_pidx = g_ui.tab_param_indices[g_ui.dragging_slider_row];
        if (!s2cp_config_is_param_editable(drag_pidx, mode)) {
            g_ui.dragging_slider_row = -1;
            set_locked_status_msg(drag_pidx, mode);
        }
    }

    if (was_client && !is_client) {
        g_ui.saved_cfg = local_saved;
        s2cp_config_copy_host_gameplay(&g_ui.draft_cfg, &local_saved);
        if (mode == S2CP_SESSION_IN_RUN_SOLO || mode == S2CP_SESSION_IN_RUN_HOST) {
            sync_locked_fields_from_active(&g_ui.draft_cfg, mode, false, NULL);
        }
    } else if (is_client) {
        if (has_remote) {
            s2cp_config_copy_host_gameplay(&g_ui.draft_cfg, &remote_cfg);
        } else if (prev != mode) {
            s2cp_config_copy_host_gameplay(&g_ui.draft_cfg, &local_saved);
        }
        if (mode == S2CP_SESSION_IN_RUN_CLIENT) {
            sync_locked_fields_from_active(&g_ui.draft_cfg, mode, has_remote, &remote_cfg);
        }
    } else if (mode != prev &&
               (mode == S2CP_SESSION_IN_RUN_SOLO || mode == S2CP_SESSION_IN_RUN_HOST)) {
        sync_locked_fields_from_active(&g_ui.draft_cfg, mode, false, NULL);
    }

    g_ui.session_mode = mode;
    g_ui.prev_mode = mode;
    g_ui.has_remote_host_cfg = has_remote;
    g_ui.remote_host_cfg = remote_cfg;
    g_ui.remote_host_seq = remote_seq;
}

static void commit_text_edit(void) {
    if (g_ui.edit_param_idx < 0 || (size_t)g_ui.edit_param_idx >= s2cp_config_param_count()) {
        cancel_text_edit();
        return;
    }
    size_t idx = (size_t)g_ui.edit_param_idx;
    if (!s2cp_config_is_param_editable(idx, g_ui.session_mode)) {
        cancel_text_edit();
        set_locked_status_msg(idx, g_ui.session_mode);
        return;
    }
    const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(idx);
    bool clamped = false;
    bool ok = s2cp_config_set_param_from_string(&g_ui.draft_cfg, idx, g_ui.edit_buf, &clamped);
    if (!ok) {
        set_status("Invalid numeric input; reverted to previous value.",
                   "Некорректное значение; восстановлено предыдущее.", true);
    } else if (clamped && d) {
        char msg_en[192], msg_ru[192];
        if (d->type == S2CP_CFG_TYPE_U32) {
            snprintf(msg_en, sizeof(msg_en), "Value clamped to valid range [%u .. %u].",
                     (unsigned)d->min_val, (unsigned)d->max_val);
            snprintf(msg_ru, sizeof(msg_ru), "Значение ограничено диапазоном [%u .. %u].",
                     (unsigned)d->min_val, (unsigned)d->max_val);
        } else {
            snprintf(msg_en, sizeof(msg_en), "Value clamped to valid range [%.2f .. %.2f].",
                     d->min_val, d->max_val);
            snprintf(msg_ru, sizeof(msg_ru), "Значение ограничено диапазоном [%.2f .. %.2f].",
                     d->min_val, d->max_val);
        }
        set_status(msg_en, msg_ru, false);
    } else {
        g_ui.status_msg[0] = '\0';
        g_ui.status_is_error = false;
    }
    cancel_text_edit();
}

static void begin_text_edit(size_t param_idx) {
    const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(param_idx);
    if (!d || (d->type != S2CP_CFG_TYPE_U32 && d->type != S2CP_CFG_TYPE_F32)) {
        return;
    }
    if (g_ui.edit_param_idx >= 0 && (size_t)g_ui.edit_param_idx != param_idx) {
        commit_text_edit();
    }
    g_ui.edit_param_idx = (int32_t)param_idx;
    g_ui.edit_replace_first = true;
    if (!s2cp_config_format_param_value(&g_ui.draft_cfg, param_idx,
                                        g_ui.edit_buf, sizeof(g_ui.edit_buf))) {
        g_ui.edit_buf[0] = '\0';
    }
}

static void reset_single_param_default(size_t pidx) {
    s2cp_config_t def_cfg;
    s2cp_config_set_defaults(&def_cfg);
    s2cp_config_sanitize(&def_cfg);
    char val_buf[64];
    if (s2cp_config_format_param_value(&def_cfg, pidx, val_buf, sizeof(val_buf))) {
        if (g_ui.edit_param_idx == (int32_t)pidx) {
            cancel_text_edit();
        }
        bool clamped = false;
        (void)s2cp_config_set_param_from_string(&g_ui.draft_cfg, pidx, val_buf, &clamped);
    }
}

/* ---------------- Open / Close / Actions ---------------- */

static void refresh_ui_layout_and_texts(uint64_t now_ms, ui_vec2_t mouse_pos);

static void open_modal(void) {
    if (g_ui.open) return;

    if (!g_ui.lang_initialized) {
        g_ui.lang_ru = s2cp_ui_use_russian();
        g_ui.lang_initialized = true;
    }

    s2cp_gameplay_get_startup_config(&g_ui.startup_cfg);
    sync_session_and_remote_config(true);
    cancel_text_edit();
    g_ui.dragging_slider_row = -1;
    g_ui.dragging_scrollbar = false;
    g_ui.status_msg[0] = '\0';
    g_ui.status_is_error = false;

    /* Snapshot cursor & UI navigation state before unlocking */
    bool vis = true;
    int32_t lock_mode = 0;
    if (g_mi_cursor_get_vis) (void)invoke_bool0(g_mi_cursor_get_vis, NULL, &vis);
    if (g_mi_cursor_get_lock) (void)invoke_i32_0(g_mi_cursor_get_lock, NULL, &lock_mode);
    g_ui.saved_cursor_visible = vis;
    g_ui.saved_cursor_lock = lock_mode;
    snapshot_and_unlock_cursor_lock_behavior();
    snapshot_and_disable_nav_events();

    g_ui.prev_mouse_held = true;
    g_ui.open = true;
    g_ui.suppress_pause_until_ms = s2cp_now_ms() + 150ULL;

    size_t chat_ctrls = sync_chat_source_registration();
    clear_ui_selection();
    enforce_open_cursor(true);
    if (!g_ui.theme_resolved) {
        resolve_native_theme_and_assets();
    }
    apply_theme_to_built_ui();
    probe_cyrillic_font_if_needed(s2cp_now_ms(), true);

    ui_set_go_active(g_ui.pill_go, false);
    ui_set_go_active(g_ui.backdrop_go, true);
    rebuild_tab_list();
    s2cp_log(1, "ConfigUI opened (ru=%d, saved_vis=%d, saved_lock=%d, lock_beh=%d, nav_saved=%d, chat_ctrls=%zu)",
             g_ui.lang_ru ? 1 : 0, vis ? 1 : 0, (int)lock_mode,
             g_ui.has_saved_cursor_lock_behavior ? (int)g_ui.saved_cursor_lock_behavior : -1,
             g_ui.has_saved_send_nav_events ? (g_ui.saved_send_nav_events ? 1 : 0) : -1,
             chat_ctrls);
}

static void close_modal(void) {
    if (!g_ui.open) return;

    cancel_text_edit();
    g_ui.dragging_slider_row = -1;
    g_ui.dragging_scrollbar = false;
    g_ui.draft_cfg = g_ui.saved_cfg;
    g_ui.open = false;
    g_ui.prev_mouse_held = true;
    g_ui.suppress_pause_until_ms = s2cp_now_ms() + 180ULL;

    ui_set_go_active(g_ui.backdrop_go, false);
    size_t unreg = unregister_all_chat_sources();
    restore_cursor_lock_behavior();
    restore_nav_events();

    bool any_menu = is_any_game_menu_active();
    if (any_menu) {
        if (g_mi_cursor_set_lock) {
            invoke_set_i32_1(g_mi_cursor_set_lock, NULL, 0);
        }
        if (g_mi_cursor_set_vis) {
            invoke_set_bool1(g_mi_cursor_set_vis, NULL, true);
        }
    } else {
        if (g_mi_cursor_set_lock) {
            invoke_set_i32_1(g_mi_cursor_set_lock, NULL, g_ui.saved_cursor_lock);
        }
        if (g_mi_cursor_set_vis) {
            invoke_set_bool1(g_mi_cursor_set_vis, NULL, g_ui.saved_cursor_visible);
        }
    }
    s2cp_log(1, "ConfigUI closed (any_menu=%d, cursor_vis=%d, cursor_lock=%d, unreg_chat=%zu)",
             any_menu ? 1 : 0,
             any_menu ? 1 : (g_ui.saved_cursor_visible ? 1 : 0),
             any_menu ? 0 : (int)g_ui.saved_cursor_lock,
             unreg);
}

static void action_save_and_apply(void) {
    s2cp_session_mode_t mode = s2cp_net_get_session_mode();
    g_ui.session_mode = mode;

    if (g_ui.edit_param_idx >= 0) {
        if (s2cp_config_is_param_editable((size_t)g_ui.edit_param_idx, mode)) {
            commit_text_edit();
        } else {
            cancel_text_edit();
        }
    }

    s2cp_config_t local_base;
    s2cp_net_get_local_config(&local_base);
    s2cp_config_sanitize(&local_base);

    s2cp_config_t to_save;
    s2cp_config_save_local_preserving_host(&to_save, &local_base, &g_ui.draft_cfg, mode);

    if (g_ui.ini_path[0] == '\0') {
        resolve_ini_path(g_ui.ini_path, sizeof(g_ui.ini_path));
    }

    if (!s2cp_config_save_file(&to_save, g_ui.ini_path)) {
        set_status("Failed to save S2CoopPlus.ini!",
                   "Ошибка сохранения S2CoopPlus.ini!", true);
        s2cp_log(0, "ERR: ConfigUI failed to save %s", g_ui.ini_path);
        return;
    }

    s2cp_net_set_local_config(&to_save);
    g_ui.saved_cfg = to_save;

    s2cp_config_t remote_cfg;
    uint16_t remote_seq = 0u;
    bool has_remote = s2cp_net_get_remote_host_config(&remote_cfg, &remote_seq);
    if (has_remote) {
        s2cp_config_sanitize(&remote_cfg);
    } else {
        memset(&remote_cfg, 0, sizeof(remote_cfg));
    }
    g_ui.has_remote_host_cfg = has_remote;
    g_ui.remote_host_cfg = remote_cfg;
    g_ui.remote_host_seq = remote_seq;

    g_ui.draft_cfg = to_save;
    sync_locked_fields_from_active(&g_ui.draft_cfg, mode, has_remote, &remote_cfg);

    if (mode == S2CP_SESSION_LOBBY_HOST) {
        s2cp_net_broadcast_host_config(&to_save);
    }

    bool restart_needed = s2cp_config_needs_restart(&g_ui.startup_cfg, &g_ui.saved_cfg);
    if (mode == S2CP_SESSION_LOBBY_HOST) {
        if (restart_needed) {
            set_status("Saved, synced. Restart game for [Restart] options.",
                       "Сохранено и отправлено. Перезапустите игру для опций [Перезапуск].", false);
        } else {
            set_status("Saved, applied & synced to co-op squad.",
                       "Сохранено, применено и отправлено отряду.", false);
        }
    } else if (mode == S2CP_SESSION_LOBBY_CLIENT || mode == S2CP_SESSION_IN_RUN_CLIENT) {
        if (restart_needed) {
            set_status("Saved local settings. Restart game for [Restart] options.",
                       "Локальные настройки сохранены. Перезапустите игру для опций [Перезапуск].", false);
        } else {
            set_status("Saved local settings to S2CoopPlus.ini (host settings preserved).",
                       "Локальные настройки сохранены в S2CoopPlus.ini (настройки хоста не затронуты).", false);
        }
    } else if (mode == S2CP_SESSION_IN_RUN_SOLO || mode == S2CP_SESSION_IN_RUN_HOST) {
        if (restart_needed) {
            set_status("Saved local settings. Restart game for [Restart] options.",
                       "Локальные настройки сохранены. Перезапустите игру для опций [Перезапуск].", false);
        } else {
            set_status("Saved local settings & applied live (run rules locked).",
                       "Локальные настройки сохранены и применены (правила забега защищены).", false);
        }
    } else if (restart_needed) {
        set_status("Saved & applied. Restart game for [Restart] options.",
                   "Сохранено и применено. Перезапустите игру для опций [Перезапуск].", false);
    } else {
        set_status("Saved S2CoopPlus.ini & applied live.",
                   "Сохранено в S2CoopPlus.ini и применено.", false);
    }
    s2cp_log(1, "ConfigUI: saved and applied %s (mode=%d)", g_ui.ini_path, (int)mode);
}

static void action_reload_from_disk(void) {
    cancel_text_edit();
    s2cp_session_mode_t mode = s2cp_net_get_session_mode();
    g_ui.session_mode = mode;

    if (g_ui.ini_path[0] == '\0') {
        resolve_ini_path(g_ui.ini_path, sizeof(g_ui.ini_path));
    }
    s2cp_config_t loaded;
    if (s2cp_config_load_file(&loaded, g_ui.ini_path)) {
        s2cp_config_save_local_preserving_host(&g_ui.draft_cfg, &g_ui.draft_cfg, &loaded, mode);
        if (mode == S2CP_SESSION_MAIN_MENU || mode == S2CP_SESSION_LOBBY_HOST) {
            set_status("Reloaded from S2CoopPlus.ini (click Save & Apply to apply).",
                       "Загружено из S2CoopPlus.ini (нажмите Сохранить и применить).", false);
        } else {
            set_status("Reloaded editable local settings from S2CoopPlus.ini (click Save & Apply).",
                       "Доступные настройки загружены из S2CoopPlus.ini (нажмите Сохранить).", false);
        }
    } else {
        s2cp_config_set_defaults(&loaded);
        s2cp_config_sanitize(&loaded);
        s2cp_config_save_local_preserving_host(&g_ui.draft_cfg, &g_ui.draft_cfg, &loaded, mode);
        set_status("S2CoopPlus.ini not found; loaded defaults.",
                   "S2CoopPlus.ini не найден; загружены стандартные.", true);
    }
}

static void action_reset_defaults(void) {
    cancel_text_edit();
    s2cp_session_mode_t mode = s2cp_net_get_session_mode();
    g_ui.session_mode = mode;

    s2cp_config_t def_cfg;
    s2cp_config_set_defaults(&def_cfg);
    s2cp_config_sanitize(&def_cfg);
    s2cp_config_save_local_preserving_host(&g_ui.draft_cfg, &g_ui.draft_cfg, &def_cfg, mode);
    if (mode == S2CP_SESSION_MAIN_MENU || mode == S2CP_SESSION_LOBBY_HOST) {
        set_status("Reset to defaults (click Save & Apply to persist).",
                   "Сброшено к стандартным (нажмите Сохранить и применить).", false);
    } else {
        set_status("Reset editable local settings to defaults (locked options unchanged).",
                   "Доступные настройки сброшены к стандартным (заблокированные не изменены).", false);
    }
}

/* ---------------- UI Hierarchy Builder ---------------- */

static bool build_ui_tree(void) {
    release_all_gc();
    g_ui.built = false;
    g_ui.theme_applied_to_tree = false;

    if (!g_cls_go || !g_cls_canvas || !g_cls_scaler || !g_cls_raycaster ||
        !g_cls_image || !g_cls_tmp_ugui) {
        return false;
    }

    resolve_native_theme_and_assets();

    Il2CppObject *root = ui_new_gameobject("S2CoopPlus_ConfigUI", NULL);
    if (!root) return false;

    if (g_mi_uobj_dont_destroy) {
        void *da[1] = { root };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_uobj_dont_destroy, NULL, da, &ok);
    }

    Il2CppObject *canvas = ui_add_component(root, g_cls_canvas);
    Il2CppObject *scaler = ui_add_component(root, g_cls_scaler);
    Il2CppObject *ray    = ui_add_component(root, g_cls_raycaster);
    Il2CppObject *root_rt = ui_get_rt(root);
    if (!canvas || !scaler || !ray || !root_rt) {
        return false;
    }
    track_gc(canvas);
    track_gc(scaler);
    track_gc(ray);

    invoke_set_i32_1(g_mi_canvas_set_rmode, canvas, 0);     /* ScreenSpaceOverlay */
    invoke_set_i32_1(g_mi_canvas_set_order, canvas, 32700); /* Above game menus */
    invoke_set_i32_1(g_mi_scaler_set_mode, scaler, 1);      /* ScaleWithScreenSize */
    invoke_set_vec2_1(g_mi_scaler_set_res, scaler, 1920.0f, 1080.0f);
    invoke_set_f32_1(g_mi_scaler_set_match, scaler, 0.5f);

    g_ui.root_go = root;
    g_ui.root_rt = root_rt;
    g_ui.canvas  = canvas;

    /* Corner Entry Button (156x32px tactical badge, top-right in Main Menu / Lobby / Pause Menu) */
    g_ui.pill_img = ui_create_panel("S2CP_CornerBtn", root_rt, g_pal.border, true,
                                    &g_ui.pill_go, &g_ui.pill_rt);
    ui_set_rect(g_ui.pill_rt, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, -18.0f, -14.0f, 156.0f, 32.0f);

    Il2CppObject *pill_fill_rt = NULL;
    g_ui.pill_fill_img = ui_create_panel("PillFill", g_ui.pill_rt, g_pal.pill_bg, false,
                                         NULL, &pill_fill_rt);
    ui_set_rect(pill_fill_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, -2.0f, -2.0f);

    Il2CppObject *pill_stripe_rt = NULL;
    g_ui.pill_stripe_img = ui_create_panel("PillStripe", g_ui.pill_rt, g_pal.accent, false,
                                           NULL, &pill_stripe_rt);
    ui_set_rect(pill_stripe_rt, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 1.0f, 0.0f, 3.0f, -2.0f);

    Il2CppObject *pill_lbl_rt = NULL;
    g_ui.pill_lbl = ui_create_label("PillLabel", g_ui.pill_rt, 13.0f, g_pal.text_main,
                                    TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_ELLIPSIS, &pill_lbl_rt);
    ui_set_rect(pill_lbl_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 2.0f, 0.0f, -8.0f, 0.0f);
    ui_set_go_active(g_ui.pill_go, false);

    /* Fullscreen Modal Backdrop */
    g_ui.backdrop_img = ui_create_panel("S2CP_Backdrop", root_rt, g_pal.backdrop, true,
                                        &g_ui.backdrop_go, &g_ui.backdrop_rt);
    ui_set_rect(g_ui.backdrop_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f);

    /* Centered Modal Panel */
    g_ui.panel_img = ui_create_panel("S2CP_ModalPanel", g_ui.backdrop_rt, g_pal.panel_bg, true,
                                     &g_ui.panel_go, &g_ui.panel_rt);
    if (g_cls_bug_blocker) {
        Il2CppObject *blk = ui_add_component(g_ui.panel_go, g_cls_bug_blocker);
        if (blk) track_gc(blk);
    }
    g_ui.panel_w = 1080.0f;
    g_ui.panel_h = 800.0f;
    g_ui.viewport_h = g_ui.panel_h - 274.0f;
    ui_set_rect(g_ui.panel_rt, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f,
                g_ui.panel_w, g_ui.panel_h);

    /* Optional subtle native sliced frame overlay (light steel tint, never darkens charcoal fills) */
    Il2CppObject *frame_rt = NULL;
    g_ui.panel_frame_img = ui_create_panel("PanelNativeFrame", g_ui.panel_rt,
                                           (ui_color_t){ 0.0f, 0.0f, 0.0f, 0.0f }, false,
                                           NULL, &frame_rt);
    ui_set_rect(frame_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f);

    /* 2px crisp steel outer frame */
    Il2CppObject *b_top = NULL, *b_bot = NULL, *b_left = NULL, *b_right = NULL;
    g_ui.panel_border_imgs[0] = ui_create_panel("BorderTop", g_ui.panel_rt, g_pal.border_bright, false, NULL, &b_top);
    ui_set_rect(b_top, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 2.0f);
    g_ui.panel_border_imgs[1] = ui_create_panel("BorderBot", g_ui.panel_rt, g_pal.border_bright, false, NULL, &b_bot);
    ui_set_rect(b_bot, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f);
    g_ui.panel_border_imgs[2] = ui_create_panel("BorderLeft", g_ui.panel_rt, g_pal.border_bright, false, NULL, &b_left);
    ui_set_rect(b_left, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 2.0f, 0.0f);
    g_ui.panel_border_imgs[3] = ui_create_panel("BorderRight", g_ui.panel_rt, g_pal.border_bright, false, NULL, &b_right);
    ui_set_rect(b_right, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 2.0f, 0.0f);

    /* 3px tactical amber top accent bar */
    Il2CppObject *top_acc_rt = NULL;
    g_ui.panel_top_accent_img = ui_create_panel("TopAccentBar", g_ui.panel_rt, g_pal.accent, false, NULL, &top_acc_rt);
    ui_set_rect(top_acc_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f);

    /* 54px Header Bar */
    Il2CppObject *hdr_rt = NULL;
    g_ui.hdr_img = ui_create_panel("Header", g_ui.panel_rt, g_pal.header_bg, true, NULL, &hdr_rt);
    ui_set_rect(hdr_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, -3.0f, -4.0f, 54.0f);

    Il2CppObject *hdr_div_rt = NULL;
    g_ui.hdr_div_img = ui_create_panel("HeaderDiv", g_ui.panel_rt, g_pal.border, false, NULL, &hdr_div_rt);
    ui_set_rect(hdr_div_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, -57.0f, -4.0f, 1.0f);

    Il2CppObject *rt_title = NULL;
    g_ui.lbl_title = ui_create_label("Title", hdr_rt, 19.0f, g_pal.text_main,
                                     TMP_ALIGN_LEFT, true, false, TMP_OVERFLOW_ELLIPSIS, &rt_title);
    ui_set_rect(rt_title, 0.0f, 0.0f, 0.38f, 1.0f, 0.0f, 0.5f, 16.0f, 0.0f, -16.0f, 0.0f);

    Il2CppObject *rt_ver = NULL;
    g_ui.lbl_version = ui_create_label("Version", hdr_rt, 13.0f, g_pal.text_accent,
                                       TMP_ALIGN_LEFT, true, false, TMP_OVERFLOW_ELLIPSIS, &rt_ver);
    ui_set_rect(rt_ver, 0.38f, 0.0f, 0.46f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f);
    ui_set_text(g_ui.lbl_version, "v1.6.0");

    Il2CppObject *rt_badge = NULL;
    g_ui.lbl_header_badge = ui_create_label("Badge", hdr_rt, 13.0f, g_pal.text_warn,
                                            TMP_ALIGN_RIGHT, true, false, TMP_OVERFLOW_ELLIPSIS, &rt_badge);
    ui_set_rect(rt_badge, 0.46f, 0.0f, 0.80f, 1.0f, 1.0f, 0.5f, -10.0f, 0.0f, -10.0f, 0.0f);

    g_ui.btn_lang_img = ui_create_panel("BtnLang", hdr_rt, g_pal.btn_idle, true, NULL, &g_ui.btn_lang_rt);
    ui_set_rect(g_ui.btn_lang_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, -54.0f, 0.0f, 92.0f, 32.0f);
    g_ui.lbl_lang = ui_create_label("LblLang", g_ui.btn_lang_rt, 13.0f, g_pal.text_main,
                                    TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_TRUNCATE, NULL);

    g_ui.btn_close_x_img = ui_create_panel("BtnCloseX", hdr_rt, g_pal.btn_danger, true, NULL, &g_ui.btn_close_x_rt);
    ui_set_rect(g_ui.btn_close_x_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, -12.0f, 0.0f, 34.0f, 32.0f);
    g_ui.lbl_close_x = ui_create_label("LblCloseX", g_ui.btn_close_x_rt, 15.0f, g_pal.text_main,
                                       TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_TRUNCATE, NULL);
    ui_set_text(g_ui.lbl_close_x, "X");

    /* 40px 3-Tab Bar with 2px amber active indicator */
    Il2CppObject *tabs_rt = NULL;
    (void)ui_create_panel("TabBar", g_ui.panel_rt, (ui_color_t){0.0f, 0.0f, 0.0f, 0.0f}, false, NULL, &tabs_rt);
    ui_set_rect(tabs_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, -64.0f, -24.0f, 40.0f);
    for (size_t c = 0u; c < S2CP_CFG_CAT_COUNT; ++c) {
        float x0 = (float)c / (float)S2CP_CFG_CAT_COUNT;
        float x1 = (float)(c + 1u) / (float)S2CP_CFG_CAT_COUNT;
        g_ui.tab_img[c] = ui_create_panel("Tab", tabs_rt, g_pal.border, true, NULL, &g_ui.tab_rt[c]);
        ui_set_rect(g_ui.tab_rt[c], x0, 0.0f, x1, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, -6.0f, 0.0f);

        Il2CppObject *tab_fill_rt = NULL;
        g_ui.tab_fill_img[c] = ui_create_panel("TabFill", g_ui.tab_rt[c], g_pal.tab_idle, false, NULL, &tab_fill_rt);
        ui_set_rect(tab_fill_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, -2.0f, -2.0f);

        Il2CppObject *tab_ind_rt = NULL;
        g_ui.tab_ind_img[c] = ui_create_panel("TabIndicator", g_ui.tab_rt[c], g_pal.border, false, NULL, &tab_ind_rt);
        ui_set_rect(tab_ind_rt, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 1.0f, -2.0f, 2.0f);

        g_ui.lbl_tab[c] = ui_create_label("TabLbl", g_ui.tab_rt[c], 14.0f, g_pal.text_main,
                                          TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_ELLIPSIS, NULL);
    }

    /* Scrollable Viewport */
    Il2CppObject *vp_go = NULL;
    g_ui.viewport_img = ui_create_panel("Viewport", g_ui.panel_rt, g_pal.viewport_bg, true, &vp_go, &g_ui.viewport_rt);
    ui_set_rect(g_ui.viewport_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, -8.0f, 25.0f, -40.0f, -274.0f);
    if (g_cls_mask2d) {
        Il2CppObject *mask = ui_add_component(vp_go, g_cls_mask2d);
        if (mask) track_gc(mask);
    }

    Il2CppObject *cnt_go = ui_new_gameobject("Content", g_ui.viewport_rt);
    g_ui.content_rt = ui_get_rt(cnt_go);
    ui_set_rect(g_ui.content_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f);

    /* Scrollbar */
    g_ui.sb_track_img = ui_create_panel("ScrollbarTrack", g_ui.panel_rt, g_pal.track, true, NULL, &g_ui.sb_track_rt);
    ui_set_rect(g_ui.sb_track_rt, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, -12.0f, 25.0f, 10.0f, -274.0f);
    g_ui.sb_thumb_img = ui_create_panel("ScrollbarThumb", g_ui.sb_track_rt, g_pal.fill, true, NULL, &g_ui.sb_thumb_rt);
    ui_set_rect(g_ui.sb_thumb_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 80.0f);

    /* Parameter Card Pool (17 rows, 1px steel outline, 12px spacing, 240px controls + [R] reset) */
    for (size_t r = 0u; r < S2CP_UI_ROW_POOL; ++r) {
        ui_row_widgets_t *rw = &g_ui.rows[r];
        rw->row_bg = ui_create_panel("Row", g_ui.content_rt, g_pal.border,
                                     true, &rw->row_go, &rw->row_rt);
        ui_set_rect(rw->row_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f,
                    0.0f, -(float)r * S2CP_UI_ROW_STRIDE, -8.0f, S2CP_UI_ROW_H);

        Il2CppObject *fill_rt = NULL;
        rw->row_fill_img = ui_create_panel("RowFill", rw->row_rt,
                                           (r % 2u == 0u) ? g_pal.card_bg : g_pal.card_alt,
                                           false, NULL, &fill_rt);
        ui_set_rect(fill_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, 0.0f, -2.0f, -2.0f);

        Il2CppObject *sel_rt = NULL;
        rw->row_sel_bar_img = ui_create_panel("RowSelBar", rw->row_rt,
                                              (ui_color_t){0.0f, 0.0f, 0.0f, 0.0f},
                                              false, NULL, &sel_rt);
        ui_set_rect(sel_rt, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 1.0f, 0.0f, 3.0f, -2.0f);

        /* Left text column */
        Il2CppObject *left_rt = NULL;
        (void)ui_create_panel("LeftCol", rw->row_rt, (ui_color_t){0,0,0,0}, false, NULL, &left_rt);
        ui_set_rect(left_rt, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.5f, 14.0f, 0.0f, -310.0f, 0.0f);

        Il2CppObject *rt_name = NULL;
        rw->lbl_name = ui_create_label("RowName", left_rt, 14.5f, g_pal.text_main,
                                       TMP_ALIGN_LEFT, true, false, TMP_OVERFLOW_ELLIPSIS, &rt_name);
        ui_set_rect(rt_name, 0.0f, 0.44f, 1.0f, 1.0f, 0.5f, 0.5f, 0.0f, -1.0f, 0.0f, -2.0f);

        Il2CppObject *rt_key = NULL;
        rw->lbl_key = ui_create_label("RowKey", left_rt, 11.5f, g_pal.text_dim,
                                      TMP_ALIGN_LEFT, false, false, TMP_OVERFLOW_ELLIPSIS, &rt_key);
        ui_set_rect(rt_key, 0.0f, 0.0f, 1.0f, 0.44f, 0.5f, 0.5f, 0.0f, 1.0f, 0.0f, -2.0f);

        /* Right-aligned control column (240px controls + 28px [R] reset) */
        Il2CppObject *ctrl_rt = NULL;
        (void)ui_create_panel("CtrlCol", rw->row_rt, (ui_color_t){0,0,0,0}, false, NULL, &ctrl_rt);
        ui_set_rect(ctrl_rt, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, -10.0f, 0.0f, 280.0f, 0.0f);

        /* Per-row [R] reset button */
        rw->btn_reset_row_img = ui_create_panel("BtnResetRow", ctrl_rt, g_pal.btn_idle, true,
                                                &rw->btn_reset_row_go, &rw->btn_reset_row_rt);
        ui_set_rect(rw->btn_reset_row_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, 0.0f, 0.0f, 28.0f, 30.0f);
        rw->lbl_reset_row = ui_create_label("LblResetRow", rw->btn_reset_row_rt, 13.0f, g_pal.text_dim,
                                            TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_TRUNCATE, NULL);
        ui_set_text(rw->lbl_reset_row, "R");

        /* Toggle button (for bool & banner enum) */
        rw->btn_toggle_img = ui_create_panel("BtnToggle", ctrl_rt, g_pal.toggle_on, true,
                                             &rw->btn_toggle_go, &rw->btn_toggle_rt);
        ui_set_rect(rw->btn_toggle_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, -38.0f, 0.0f, 148.0f, 32.0f);
        rw->lbl_toggle = ui_create_label("LblToggle", rw->btn_toggle_rt, 13.5f, g_pal.text_main,
                                         TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_TRUNCATE, NULL);

        /* Slider track + fill + knob */
        rw->slider_track_img = ui_create_panel("SliderTrack", ctrl_rt, g_pal.track, true,
                                               &rw->slider_track_go, &rw->slider_track_rt);
        ui_set_rect(rw->slider_track_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 98.0f, 10.0f);
        rw->slider_fill_img = ui_create_panel("SliderFill", rw->slider_track_rt, g_pal.fill, false,
                                              NULL, &rw->slider_fill_rt);
        ui_set_rect(rw->slider_fill_rt, 0.0f, 0.0f, 0.5f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f);
        rw->slider_knob_img = ui_create_panel("SliderKnob", rw->slider_track_rt, g_pal.knob, false,
                                              NULL, &rw->slider_knob_rt);
        ui_set_rect(rw->slider_knob_rt, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 10.0f, 20.0f);

        /* Minus button */
        rw->btn_minus_img = ui_create_panel("BtnMinus", ctrl_rt, g_pal.btn_idle, true,
                                            &rw->btn_minus_go, &rw->btn_minus_rt);
        ui_set_rect(rw->btn_minus_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 104.0f, 0.0f, 26.0f, 30.0f);
        rw->lbl_minus = ui_create_label("LblMinus", rw->btn_minus_rt, 15.0f, g_pal.text_main,
                                        TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_TRUNCATE, NULL);
        ui_set_text(rw->lbl_minus, "-");

        /* Numeric input box / enum display */
        rw->input_box_img = ui_create_panel("InputBox", ctrl_rt, g_pal.input_idle, true,
                                            &rw->input_box_go, &rw->input_box_rt);
        ui_set_rect(rw->input_box_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 134.0f, 0.0f, 74.0f, 30.0f);
        rw->lbl_input = ui_create_label("LblInput", rw->input_box_rt, 13.5f, g_pal.text_main,
                                        TMP_ALIGN_CENTER, false, false, TMP_OVERFLOW_ELLIPSIS, NULL);

        /* Plus button */
        rw->btn_plus_img = ui_create_panel("BtnPlus", ctrl_rt, g_pal.btn_idle, true,
                                           &rw->btn_plus_go, &rw->btn_plus_rt);
        ui_set_rect(rw->btn_plus_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 212.0f, 0.0f, 26.0f, 30.0f);
        rw->lbl_plus = ui_create_label("LblPlus", rw->btn_plus_rt, 15.0f, g_pal.text_main,
                                       TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_TRUNCATE, NULL);
        ui_set_text(rw->lbl_plus, "+");
    }

    /* Inspector Footer */
    Il2CppObject *insp_div_rt = NULL;
    g_ui.insp_div_img = ui_create_panel("InspDiv", g_ui.panel_rt, g_pal.border, false, NULL, &insp_div_rt);
    ui_set_rect(insp_div_rt, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 155.0f, -4.0f, 1.0f);

    Il2CppObject *insp_rt = NULL;
    g_ui.insp_img = ui_create_panel("Inspector", g_ui.panel_rt, g_pal.insp_bg, true, NULL, &insp_rt);
    ui_set_rect(insp_rt, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 58.0f, -24.0f, 92.0f);

    Il2CppObject *rt_ititle = NULL;
    g_ui.lbl_insp_title = ui_create_label("InspTitle", insp_rt, 14.0f, g_pal.text_accent,
                                          TMP_ALIGN_LEFT, true, false, TMP_OVERFLOW_ELLIPSIS, &rt_ititle);
    ui_set_rect(rt_ititle, 0.0f, 0.68f, 0.52f, 1.0f, 0.5f, 0.5f, 6.0f, -2.0f, -12.0f, -2.0f);

    Il2CppObject *rt_imeta = NULL;
    g_ui.lbl_insp_meta = ui_create_label("InspMeta", insp_rt, 12.5f, g_pal.text_dim,
                                         TMP_ALIGN_RIGHT, false, false, TMP_OVERFLOW_ELLIPSIS, &rt_imeta);
    ui_set_rect(rt_imeta, 0.52f, 0.68f, 1.0f, 1.0f, 0.5f, 0.5f, -6.0f, -2.0f, -12.0f, -2.0f);

    Il2CppObject *rt_idesc = NULL;
    g_ui.lbl_insp_desc = ui_create_label("InspDesc", insp_rt, 13.0f, g_pal.text_main,
                                         TMP_ALIGN_TOPLEFT, false, true, TMP_OVERFLOW_ELLIPSIS, &rt_idesc);
    ui_set_rect(rt_idesc, 0.0f, 0.24f, 1.0f, 0.68f, 0.5f, 0.5f, 0.0f, 0.0f, -16.0f, 0.0f);

    Il2CppObject *rt_istat = NULL;
    g_ui.lbl_insp_status = ui_create_label("InspStatus", insp_rt, 12.5f, g_pal.text_ok,
                                           TMP_ALIGN_LEFT, true, false, TMP_OVERFLOW_ELLIPSIS, &rt_istat);
    ui_set_rect(rt_istat, 0.0f, 0.0f, 1.0f, 0.25f, 0.5f, 0.5f, 6.0f, 2.0f, -12.0f, 0.0f);

    /* Action Footer Bar */
    Il2CppObject *ftr_rt = NULL;
    (void)ui_create_panel("Footer", g_ui.panel_rt, (ui_color_t){0.0f, 0.0f, 0.0f, 0.0f}, false, NULL, &ftr_rt);
    ui_set_rect(ftr_rt, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 10.0f, -24.0f, 42.0f);

    Il2CppObject *rt_fhint = NULL;
    g_ui.lbl_ftr_hint = ui_create_label("FooterHint", ftr_rt, 12.0f, g_pal.text_dim,
                                        TMP_ALIGN_LEFT, false, false, TMP_OVERFLOW_ELLIPSIS, &rt_fhint);
    ui_set_rect(rt_fhint, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.5f, 4.0f, 0.0f, -560.0f, 0.0f);

    g_ui.btn_reload_img = ui_create_panel("BtnReload", ftr_rt, g_pal.btn_idle, true, NULL, &g_ui.btn_reload_rt);
    ui_set_rect(g_ui.btn_reload_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, -418.0f, 0.0f, 126.0f, 36.0f);
    g_ui.lbl_reload = ui_create_label("LblReload", g_ui.btn_reload_rt, 13.5f, g_pal.text_main,
                                      TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_ELLIPSIS, NULL);

    g_ui.btn_reset_img = ui_create_panel("BtnReset", ftr_rt, g_pal.btn_idle, true, NULL, &g_ui.btn_reset_rt);
    ui_set_rect(g_ui.btn_reset_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, -292.0f, 0.0f, 118.0f, 36.0f);
    g_ui.lbl_reset = ui_create_label("LblReset", g_ui.btn_reset_rt, 13.5f, g_pal.text_main,
                                     TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_ELLIPSIS, NULL);

    g_ui.btn_save_img = ui_create_panel("BtnSave", ftr_rt, g_pal.btn_save, true, NULL, &g_ui.btn_save_rt);
    ui_set_rect(g_ui.btn_save_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, -118.0f, 0.0f, 166.0f, 36.0f);
    g_ui.lbl_save = ui_create_label("LblSave", g_ui.btn_save_rt, 14.0f, g_pal.text_main,
                                    TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_ELLIPSIS, NULL);

    g_ui.btn_close_img = ui_create_panel("BtnClose", ftr_rt, g_pal.btn_danger, true, NULL, &g_ui.btn_close_rt);
    ui_set_rect(g_ui.btn_close_rt, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, 0.0f, 0.0f, 110.0f, 36.0f);
    g_ui.lbl_close = ui_create_label("LblClose", g_ui.btn_close_rt, 13.5f, g_pal.text_main,
                                     TMP_ALIGN_CENTER, true, false, TMP_OVERFLOW_ELLIPSIS, NULL);

    ui_set_go_active(g_ui.backdrop_go, g_ui.open);
    g_ui.built = true;
    apply_theme_to_built_ui();
    rebuild_tab_list();
    return true;
}

/* ---------------- Refresh Layout & Labels ---------------- */

static void refresh_ui_layout_and_texts(uint64_t now_ms, ui_vec2_t mouse_pos) {
    if (!g_ui.built) return;

    /* Corner tactical badge text & hover */
    if (g_ui.pill_visible && !g_ui.open) {
        bool hov_pill = hit_test_rt(g_ui.pill_rt, mouse_pos);
        invoke_set_color1(g_mi_img_set_color, g_ui.pill_img, hov_pill ? g_pal.accent : g_pal.border);
        invoke_set_color1(g_mi_img_set_color, g_ui.pill_fill_img, hov_pill ? g_pal.pill_hover : g_pal.pill_bg);
        ui_set_text(g_ui.pill_lbl,
                    g_ui.lang_ru ? "\xD0\x9D\xD0\x90\xD0\xA1\xD0\xA2\xD0\xA0\xD0\x9E\xD0\x99\xD0\x9A\xD0\x98 [F8]"
                                 : "S2COOP+ [F8]");
    }

    if (!g_ui.open) {
        return;
    }

    /* Dynamic ultrawide-safe modal sizing from Canvas RectTransform */
    ui_rect_t crect;
    if (rt_get_rect(g_ui.root_rt, &crect) && crect.width > 200.0f && crect.height > 200.0f) {
        float pw = crect.width - 60.0f;
        if (pw > 1120.0f) pw = 1120.0f;
        if (pw < 760.0f) {
            pw = (crect.width > 400.0f) ? (crect.width - 20.0f) : crect.width;
        }
        float ph = crect.height - 60.0f;
        if (ph > 820.0f) ph = 820.0f;
        if (ph < 440.0f) {
            ph = (crect.height > 260.0f) ? (crect.height - 20.0f) : crect.height;
        }
        if (fabsf(pw - g_ui.panel_w) > 1.0f || fabsf(ph - g_ui.panel_h) > 1.0f) {
            g_ui.panel_w = pw;
            g_ui.panel_h = ph;
            g_ui.viewport_h = ph - 274.0f;
            if (g_ui.viewport_h < 120.0f) g_ui.viewport_h = 120.0f;
            ui_set_rect(g_ui.panel_rt, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, pw, ph);
            clamp_scroll();
        }
    }

    s2cp_session_mode_t mode = g_ui.session_mode;
    bool has_remote = g_ui.has_remote_host_cfg;

    s2cp_config_t local_saved;
    s2cp_net_get_local_config(&local_saved);
    s2cp_config_sanitize(&local_saved);

    s2cp_config_t effective_local_draft;
    s2cp_config_save_local_preserving_host(&effective_local_draft, &local_saved, &g_ui.draft_cfg, mode);

    bool dirty = !s2cp_config_editable_equals(&g_ui.draft_cfg, &local_saved, mode);
    bool restart_needed = s2cp_config_needs_restart(&g_ui.startup_cfg, &effective_local_draft) ||
                          s2cp_config_needs_restart(&g_ui.startup_cfg, &local_saved);

    /* Header title & badges */
    char title_buf[160];
    if (g_ui.lang_ru) {
        snprintf(title_buf, sizeof(title_buf),
                 "S2COOP+ // \xD0\x9D\xD0\x90\xD0\xA1\xD0\xA2\xD0\xA0\xD0\x9E\xD0\x99\xD0\x9A\xD0\x98%s",
                 dirty ? " *" : "");
    } else {
        snprintf(title_buf, sizeof(title_buf), "S2COOP+ // CONFIG%s", dirty ? " *" : "");
    }
    ui_set_text(g_ui.lbl_title, title_buf);

    char badge_buf[128];
    ui_color_t badge_col = g_pal.text_dim;
    if (mode == S2CP_SESSION_LOBBY_CLIENT) {
        if (!has_remote) {
            snprintf(badge_buf, sizeof(badge_buf), "%s%s",
                     g_ui.lang_ru ? "[ОЖИДАНИЕ ХОСТА]" : "[AWAITING HOST]",
                     dirty ? " *" : "");
        } else {
            snprintf(badge_buf, sizeof(badge_buf), "%s%s",
                     g_ui.lang_ru ? "[НАСТРОЙКИ ХОСТА: ЧТЕНИЕ]" : "[HOST SYNC: READ-ONLY]",
                     dirty ? " *" : "");
        }
        badge_col = dirty ? g_pal.text_accent : g_pal.text_warn;
    } else if (mode == S2CP_SESSION_IN_RUN_SOLO ||
               mode == S2CP_SESSION_IN_RUN_HOST ||
               mode == S2CP_SESSION_IN_RUN_CLIENT) {
        if (mode == S2CP_SESSION_IN_RUN_CLIENT) {
            snprintf(badge_buf, sizeof(badge_buf), "%s %s%s",
                     g_ui.lang_ru ? "[БЛОКИРОВКА В ЗАБЕГЕ]" : "[LOCKED IN RUN]",
                     has_remote ? (g_ui.lang_ru ? "[СИНХР. ХОСТА]" : "[HOST SYNC]")
                                : (g_ui.lang_ru ? "[ОЖИДАНИЕ ХОСТА]" : "[AWAITING HOST]"),
                     dirty ? " *" : "");
        } else {
            snprintf(badge_buf, sizeof(badge_buf), "%s%s",
                     g_ui.lang_ru ? "[БЛОКИРОВКА В ЗАБЕГЕ]" : "[LOCKED IN RUN]",
                     dirty ? " *" : "");
        }
        badge_col = dirty ? g_pal.text_accent : g_pal.text_warn;
    } else if (restart_needed) {
        snprintf(badge_buf, sizeof(badge_buf), "%s",
                 g_ui.lang_ru ? "[\xD0\x9F\xD0\x95\xD0\xA0\xD0\x95\xD0\x97\xD0\x90\xD0\x9F\xD0\xA3\xD0\xA1\xD0\x9A]" : "[RESTART]");
        badge_col = g_pal.text_warn;
    } else if (dirty) {
        snprintf(badge_buf, sizeof(badge_buf), "%s",
                 g_ui.lang_ru ? "[\xD0\x9D\xD0\x95 \xD0\xA1\xD0\x9E\xD0\xA5\xD0\xA0\xD0\x90\xD0\x9D\xD0\x95\xD0\x9D\xD0\x9E]" : "[UNSAVED]");
        badge_col = g_pal.text_accent;
    } else if (mode == S2CP_SESSION_LOBBY_HOST) {
        snprintf(badge_buf, sizeof(badge_buf), "%s",
                 g_ui.lang_ru ? "[СОХРАНЕНО] [ХОСТ]" : "[SAVED] [HOST]");
        badge_col = g_pal.text_ok;
    } else {
        snprintf(badge_buf, sizeof(badge_buf), "%s",
                 g_ui.lang_ru ? "[\xD0\xA1\xD0\x9E\xD0\xA5\xD0\xA0\xD0\x90\xD0\x9D\xD0\x95\xD0\x9D\xD0\x9E]" : "[SAVED]");
        badge_col = g_pal.text_dim;
    }
    ui_set_text(g_ui.lbl_header_badge, badge_buf);
    invoke_set_color1(g_mi_tmp_set_color, g_ui.lbl_header_badge, badge_col);

    /* Language toggle & close X */
    bool hov_lang = hit_test_rt(g_ui.btn_lang_rt, mouse_pos);
    invoke_set_color1(g_mi_img_set_color, g_ui.btn_lang_img, hov_lang ? g_pal.btn_hover : g_pal.btn_idle);
    ui_set_text(g_ui.lbl_lang, g_ui.lang_ru ? "RU / EN" : "EN / RU");

    bool hov_cx = hit_test_rt(g_ui.btn_close_x_rt, mouse_pos);
    invoke_set_color1(g_mi_img_set_color, g_ui.btn_close_x_img, hov_cx ? g_pal.btn_danger_hov : g_pal.btn_danger);

    /* Category tabs */
    static const unsigned kCatCounts[S2CP_CFG_CAT_COUNT] = { 17u, 14u, 1u };
    for (size_t c = 0u; c < S2CP_CFG_CAT_COUNT; ++c) {
        bool active = ((s2cp_cfg_category_t)c == g_ui.active_tab);
        bool hov = hit_test_rt(g_ui.tab_rt[c], mouse_pos);
        invoke_set_color1(g_mi_img_set_color, g_ui.tab_img[c], active ? g_pal.accent : g_pal.border);
        invoke_set_color1(g_mi_img_set_color, g_ui.tab_fill_img[c],
                          active ? g_pal.tab_active : (hov ? g_pal.tab_hover : g_pal.tab_idle));
        invoke_set_color1(g_mi_img_set_color, g_ui.tab_ind_img[c],
                          active ? g_pal.accent : (ui_color_t){0.0f, 0.0f, 0.0f, 0.0f});
        invoke_set_color1(g_mi_tmp_set_color, g_ui.lbl_tab[c],
                          active ? g_pal.text_accent : g_pal.text_main);

        char tbuf[96];
        snprintf(tbuf, sizeof(tbuf), "%s (%u)",
                 s2cp_config_category_name((s2cp_cfg_category_t)c, g_ui.lang_ru),
                 kCatCounts[c]);
        ui_set_text(g_ui.lbl_tab[c], tbuf);
    }

    /* Scroll container & scrollbar thumb */
    float gap = S2CP_UI_ROW_STRIDE - S2CP_UI_ROW_H;
    float content_h = (g_ui.tab_param_count > 0u)
                          ? ((float)g_ui.tab_param_count * S2CP_UI_ROW_STRIDE - gap)
                          : 0.0f;
    ui_set_rect(g_ui.content_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f,
                0.0f, g_ui.scroll_px, 0.0f, content_h);

    float mscroll = max_scroll_px();
    if (mscroll > 1.0f && content_h > 1.0f) {
        float thumb_h = (g_ui.viewport_h / content_h) * g_ui.viewport_h;
        if (thumb_h < 32.0f) thumb_h = 32.0f;
        if (thumb_h > g_ui.viewport_h) thumb_h = g_ui.viewport_h;
        float frac = g_ui.scroll_px / mscroll;
        float travel = g_ui.viewport_h - thumb_h;
        if (travel < 0.0f) travel = 0.0f;
        ui_set_rect(g_ui.sb_thumb_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f,
                    0.0f, -frac * travel, 0.0f, thumb_h);
    } else {
        ui_set_rect(g_ui.sb_thumb_rt, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f,
                    0.0f, 0.0f, 0.0f, g_ui.viewport_h);
    }

    /* Parameter Cards */
    bool in_vp = hit_test_rt(g_ui.viewport_rt, mouse_pos);
    g_ui.hovered_row = -1;

    for (size_t r = 0u; r < S2CP_UI_ROW_POOL; ++r) {
        ui_row_widgets_t *rw = &g_ui.rows[r];
        if (r >= g_ui.tab_param_count) {
            ui_set_go_active(rw->row_go, false);
            continue;
        }
        ui_set_go_active(rw->row_go, true);

        size_t pidx = g_ui.tab_param_indices[r];
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(pidx);
        if (!d) continue;

        bool editable = s2cp_config_is_param_editable(pidx, mode);
        bool host_locked = is_param_host_locked(pidx, mode);

        bool hov = in_vp && hit_test_rt(rw->row_rt, mouse_pos);
        if (hov) {
            g_ui.hovered_row = (int32_t)r;
        }
        bool sel = ((int32_t)r == g_ui.selected_row);
        ui_color_t border_col = sel ? g_pal.accent_dim : (hov ? g_pal.border_bright : g_pal.border);
        ui_color_t fill_col = sel ? g_pal.card_sel : (hov ? g_pal.card_hover : ((r % 2u == 0u) ? g_pal.card_bg : g_pal.card_alt));
        invoke_set_color1(g_mi_img_set_color, rw->row_bg, border_col);
        invoke_set_color1(g_mi_img_set_color, rw->row_fill_img, fill_col);
        invoke_set_color1(g_mi_img_set_color, rw->row_sel_bar_img,
                          sel ? g_pal.accent : (ui_color_t){0.0f, 0.0f, 0.0f, 0.0f});

        ui_set_go_active(rw->btn_reset_row_go, editable);
        if (editable) {
            bool hr_btn = in_vp && hit_test_rt(rw->btn_reset_row_rt, mouse_pos);
            invoke_set_color1(g_mi_img_set_color, rw->btn_reset_row_img, hr_btn ? g_pal.btn_hover : g_pal.btn_idle);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_reset_row, hr_btn ? g_pal.text_accent : g_pal.text_dim);
        }

        /* Label + [Restart] / [HOST] / [LOCKED] badges */
        char nbuf[192];
        const char *lbl = g_ui.lang_ru ? d->label_ru : d->label_en;
        if (!editable) {
            const char *lock_tag = host_locked
                                       ? (g_ui.lang_ru ? "[\xD0\xA5\xD0\x9E\xD0\xA1\xD0\xA2]" : "[HOST]")
                                       : (g_ui.lang_ru ? "[\xD0\x91\xD0\x9B\xD0\x9E\xD0\x9A]" : "[LOCKED]");
            if (d->requires_restart) {
                snprintf(nbuf, sizeof(nbuf), "%s  %s %s", lbl,
                         g_ui.lang_ru ? "[\xD0\x9F\xD0\xB5\xD1\x80\xD0\xB5\xD0\xB7\xD0\xB0\xD0\xBF\xD1\x83\xD1\x81\xD0\xBA]" : "[Restart]",
                         lock_tag);
            } else {
                snprintf(nbuf, sizeof(nbuf), "%s  %s", lbl, lock_tag);
            }
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_name, g_pal.text_dim);
        } else if (d->requires_restart) {
            snprintf(nbuf, sizeof(nbuf), "%s  %s", lbl,
                     g_ui.lang_ru ? "[\xD0\x9F\xD0\xB5\xD1\x80\xD0\xB5\xD0\xB7\xD0\xB0\xD0\xBF\xD1\x83\xD1\x81\xD0\xBA]" : "[Restart]");
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_name, g_pal.text_warn);
        } else {
            snprintf(nbuf, sizeof(nbuf), "%s", lbl);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_name, g_pal.text_main);
        }
        ui_set_text(rw->lbl_name, nbuf);
        ui_set_text(rw->lbl_key, d->ini_key);

        ui_color_t dim_ctrl  = (ui_color_t){ 0.140f, 0.148f, 0.162f, 0.70f };
        ui_color_t dim_track = (ui_color_t){ 0.120f, 0.130f, 0.145f, 0.70f };
        ui_color_t dim_fill  = (ui_color_t){ 0.340f, 0.360f, 0.400f, 0.75f };
        ui_color_t dim_knob  = (ui_color_t){ 0.480f, 0.500f, 0.540f, 0.80f };
        ui_color_t dim_input = (ui_color_t){ 0.055f, 0.060f, 0.068f, 0.75f };

        if (d->type == S2CP_CFG_TYPE_BOOL || d->type == S2CP_CFG_TYPE_BANNER_ENUM) {
            ui_set_go_active(rw->btn_toggle_go, true);
            ui_set_go_active(rw->slider_track_go, false);
            ui_set_go_active(rw->btn_minus_go, false);
            ui_set_go_active(rw->input_box_go, false);
            ui_set_go_active(rw->btn_plus_go, false);

            float norm = s2cp_config_get_param_normalized(&g_ui.draft_cfg, pidx);
            bool is_on = (norm >= 0.5f);
            ui_color_t bcol;
            if (!editable) {
                if (d->type == S2CP_CFG_TYPE_BANNER_ENUM) {
                    bcol = (ui_color_t){ 0.240f, 0.200f, 0.170f, 0.75f };
                } else {
                    bcol = is_on ? (ui_color_t){ 0.180f, 0.280f, 0.210f, 0.75f }
                                 : (ui_color_t){ 0.220f, 0.160f, 0.170f, 0.75f };
                }
            } else {
                bcol = (d->type == S2CP_CFG_TYPE_BANNER_ENUM)
                           ? g_pal.banner_pill
                           : (is_on ? g_pal.toggle_on : g_pal.toggle_off);
            }
            invoke_set_color1(g_mi_img_set_color, rw->btn_toggle_img, bcol);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_toggle, editable ? g_pal.text_main : g_pal.text_dim);

            char vdisp[64];
            if (!s2cp_config_format_param_display(&g_ui.draft_cfg, pidx, g_ui.lang_ru,
                                                  vdisp, sizeof(vdisp))) {
                vdisp[0] = '\0';
            }
            ui_set_text(rw->lbl_toggle, vdisp);
        } else if (d->type == S2CP_CFG_TYPE_I32_ENUM) {
            ui_set_go_active(rw->btn_toggle_go, false);
            ui_set_go_active(rw->slider_track_go, false);
            ui_set_go_active(rw->btn_minus_go, true);
            ui_set_go_active(rw->input_box_go, true);
            ui_set_go_active(rw->btn_plus_go, true);

            ui_set_rect(rw->btn_minus_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f,  20.0f, 0.0f,  28.0f, 30.0f);
            ui_set_rect(rw->input_box_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f,  52.0f, 0.0f, 152.0f, 30.0f);
            ui_set_rect(rw->btn_plus_rt,  0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 208.0f, 0.0f,  28.0f, 30.0f);

            bool hm = editable && in_vp && hit_test_rt(rw->btn_minus_rt, mouse_pos);
            bool hp = editable && in_vp && hit_test_rt(rw->btn_plus_rt, mouse_pos);
            invoke_set_color1(g_mi_img_set_color, rw->btn_minus_img,
                              editable ? (hm ? g_pal.btn_hover : g_pal.btn_idle) : dim_ctrl);
            invoke_set_color1(g_mi_img_set_color, rw->btn_plus_img,
                              editable ? (hp ? g_pal.btn_hover : g_pal.btn_idle) : dim_ctrl);
            invoke_set_color1(g_mi_img_set_color, rw->input_box_img, editable ? g_pal.input_idle : dim_input);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_minus, editable ? g_pal.text_main : g_pal.text_dim);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_plus,  editable ? g_pal.text_main : g_pal.text_dim);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_input, editable ? g_pal.text_main : g_pal.text_dim);

            char vdisp[64];
            if (!s2cp_config_format_param_display(&g_ui.draft_cfg, pidx, g_ui.lang_ru,
                                                  vdisp, sizeof(vdisp))) {
                vdisp[0] = '\0';
            }
            ui_set_text(rw->lbl_input, vdisp);
        } else {
            /* U32 / F32: Slider + [-] + Click-to-Type Input + [+] inside 240px column */
            ui_set_go_active(rw->btn_toggle_go, false);
            ui_set_go_active(rw->slider_track_go, true);
            ui_set_go_active(rw->btn_minus_go, true);
            ui_set_go_active(rw->input_box_go, true);
            ui_set_go_active(rw->btn_plus_go, true);

            ui_set_rect(rw->btn_minus_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 104.0f, 0.0f, 26.0f, 30.0f);
            ui_set_rect(rw->input_box_rt, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 134.0f, 0.0f, 74.0f, 30.0f);
            ui_set_rect(rw->btn_plus_rt,  0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 212.0f, 0.0f, 26.0f, 30.0f);

            float t = s2cp_config_get_param_normalized(&g_ui.draft_cfg, pidx);
            ui_set_rect(rw->slider_fill_rt, 0.0f, 0.0f, t, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f);
            ui_set_rect(rw->slider_knob_rt, t, 0.5f, t, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 10.0f, 20.0f);

            invoke_set_color1(g_mi_img_set_color, rw->slider_track_img, editable ? g_pal.track : dim_track);
            invoke_set_color1(g_mi_img_set_color, rw->slider_fill_img,  editable ? g_pal.fill  : dim_fill);
            invoke_set_color1(g_mi_img_set_color, rw->slider_knob_img,  editable ? g_pal.knob  : dim_knob);

            bool hm = editable && in_vp && hit_test_rt(rw->btn_minus_rt, mouse_pos);
            bool hp = editable && in_vp && hit_test_rt(rw->btn_plus_rt, mouse_pos);
            invoke_set_color1(g_mi_img_set_color, rw->btn_minus_img,
                              editable ? (hm ? g_pal.btn_hover : g_pal.btn_idle) : dim_ctrl);
            invoke_set_color1(g_mi_img_set_color, rw->btn_plus_img,
                              editable ? (hp ? g_pal.btn_hover : g_pal.btn_idle) : dim_ctrl);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_minus, editable ? g_pal.text_main : g_pal.text_dim);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_plus,  editable ? g_pal.text_main : g_pal.text_dim);
            invoke_set_color1(g_mi_tmp_set_color, rw->lbl_input, editable ? g_pal.text_main : g_pal.text_dim);

            bool editing = editable && (g_ui.edit_param_idx == (int32_t)pidx);
            invoke_set_color1(g_mi_img_set_color, rw->input_box_img,
                              editable ? (editing ? g_pal.input_edit : g_pal.input_idle) : dim_input);
            if (editing) {
                bool blink = ((now_ms / S2CP_UI_BLINK_MS) % 2ULL) == 0ULL;
                char ebuf[40];
                snprintf(ebuf, sizeof(ebuf), "%s%s", g_ui.edit_buf, blink ? "|" : "");
                ui_set_text(rw->lbl_input, ebuf);
            } else {
                char vbuf[64];
                if (!s2cp_config_format_param_value(&g_ui.draft_cfg, pidx, vbuf, sizeof(vbuf))) {
                    vbuf[0] = '\0';
                }
                ui_set_text(rw->lbl_input, vbuf);
            }
        }
    }

    /* Inspector Footer (prefer hovered row, else selected row) */
    int32_t insp_row = (g_ui.hovered_row >= 0) ? g_ui.hovered_row : g_ui.selected_row;
    if (insp_row >= 0 && (size_t)insp_row < g_ui.tab_param_count) {
        size_t pidx = g_ui.tab_param_indices[insp_row];
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(pidx);
        if (d) {
            char ititle[160];
            snprintf(ititle, sizeof(ititle), "%s (%s)",
                     g_ui.lang_ru ? d->label_ru : d->label_en, d->ini_key);
            ui_set_text(g_ui.lbl_insp_title, ititle);
            ui_set_text(g_ui.lbl_insp_desc, g_ui.lang_ru ? d->desc_ru : d->desc_en);

            s2cp_config_t def_cfg;
            s2cp_config_set_defaults(&def_cfg);
            char def_str[64];
            if (!s2cp_config_format_param_display(&def_cfg, pidx, g_ui.lang_ru, def_str, sizeof(def_str))) {
                snprintf(def_str, sizeof(def_str), "-");
            }

            bool editable = s2cp_config_is_param_editable(pidx, mode);
            bool host_locked = is_param_host_locked(pidx, mode);
            const char *lock_meta = "";
            if (!editable) {
                if (host_locked && mode == S2CP_SESSION_IN_RUN_CLIENT) {
                    lock_meta = g_ui.lang_ru ? " | [\xD0\xA5\xD0\x9E\xD0\xA1\xD0\xA2] [\xD0\x91\xD0\x9B\xD0\x9E\xD0\x9A]" : " | [HOST] [LOCKED]";
                } else if (host_locked) {
                    lock_meta = g_ui.lang_ru ? " | [\xD0\xA5\xD0\x9E\xD0\xA1\xD0\xA2]" : " | [HOST]";
                } else {
                    lock_meta = g_ui.lang_ru ? " | [\xD0\x91\xD0\x9B\xD0\x9E\xD0\x9A]" : " | [LOCKED]";
                }
            }

            char meta[224];
            if (d->type == S2CP_CFG_TYPE_U32) {
                snprintf(meta, sizeof(meta), "[%u .. %u] | %s: %s | %s%s",
                         (unsigned)d->min_val, (unsigned)d->max_val,
                         g_ui.lang_ru ? "По умолч." : "Default", def_str,
                         d->requires_restart ? (g_ui.lang_ru ? "Перезапуск" : "Restart")
                                             : (g_ui.lang_ru ? "На лету" : "Live"),
                         lock_meta);
            } else if (d->type == S2CP_CFG_TYPE_F32) {
                snprintf(meta, sizeof(meta), "[%.2f .. %.2f] | %s: %s | %s%s",
                         d->min_val, d->max_val,
                         g_ui.lang_ru ? "По умолч." : "Default", def_str,
                         d->requires_restart ? (g_ui.lang_ru ? "Перезапуск" : "Restart")
                                             : (g_ui.lang_ru ? "На лету" : "Live"),
                         lock_meta);
            } else {
                snprintf(meta, sizeof(meta), "%s: %s | %s%s",
                         g_ui.lang_ru ? "По умолч." : "Default", def_str,
                         d->requires_restart ? (g_ui.lang_ru ? "Перезапуск" : "Restart")
                                             : (g_ui.lang_ru ? "На лету" : "Live"),
                         lock_meta);
            }
            ui_set_text(g_ui.lbl_insp_meta, meta);
        }
    } else {
        ui_set_text(g_ui.lbl_insp_title, "");
        ui_set_text(g_ui.lbl_insp_desc, "");
        ui_set_text(g_ui.lbl_insp_meta, "");
    }

    /* Status line */
    if (g_ui.status_msg[0] != '\0') {
        invoke_set_color1(g_mi_tmp_set_color, g_ui.lbl_insp_status,
                          g_ui.status_is_error ? g_pal.text_error : g_pal.text_ok);
        ui_set_text(g_ui.lbl_insp_status, g_ui.status_msg);
    } else {
        invoke_set_color1(g_mi_tmp_set_color, g_ui.lbl_insp_status, g_pal.text_dim);
        ui_set_text(g_ui.lbl_insp_status,
                    g_ui.lang_ru ? "Клик по числу: ввод | Shift+Стрелки: крупный шаг | [R]: сброс параметра"
                                 : "Click number: type | Shift+Arrows: coarse step | [R]: reset param");
    }

    /* Footer Buttons & Hotkey Hint */
    ui_set_text(g_ui.lbl_ftr_hint,
                g_ui.lang_ru ? "F8 / Esc  Закрыть  |  Стрелки  Выбор  |  Enter  Ввод"
                             : "F8 / Esc  Close  |  Arrows  Navigate  |  Enter  Edit / Toggle");

    bool hs = hit_test_rt(g_ui.btn_save_rt, mouse_pos);
    bool hl = hit_test_rt(g_ui.btn_reload_rt, mouse_pos);
    bool hr = hit_test_rt(g_ui.btn_reset_rt, mouse_pos);
    bool hc = hit_test_rt(g_ui.btn_close_rt, mouse_pos);
    invoke_set_color1(g_mi_img_set_color, g_ui.btn_save_img,   hs ? g_pal.btn_save_hov : g_pal.btn_save);
    invoke_set_color1(g_mi_img_set_color, g_ui.btn_reload_img, hl ? g_pal.btn_hover : g_pal.btn_idle);
    invoke_set_color1(g_mi_img_set_color, g_ui.btn_reset_img,  hr ? g_pal.btn_hover : g_pal.btn_idle);
    invoke_set_color1(g_mi_img_set_color, g_ui.btn_close_img,  hc ? g_pal.btn_danger_hov : g_pal.btn_danger);

    ui_set_text(g_ui.lbl_save,   g_ui.lang_ru ? "\xD0\xA1\xD0\xBE\xD1\x85\xD1\x80\xD0\xB0\xD0\xBD\xD0\xB8\xD1\x82\xD1\x8C" : "Save & Apply");
    ui_set_text(g_ui.lbl_reload, g_ui.lang_ru ? "\xD0\x97\xD0\xB0\xD0\xB3\xD1\x80\xD1\x83\xD0\xB7\xD0\xB8\xD1\x82\xD1\x8C" : "Reload");
    ui_set_text(g_ui.lbl_reset,  g_ui.lang_ru ? "\xD0\xA1\xD0\xB1\xD1\x80\xD0\xBE\xD1\x81\xD0\xB8\xD1\x82\xD1\x8C" : "Reset");
    ui_set_text(g_ui.lbl_close,  g_ui.lang_ru ? "\xD0\x97\xD0\xB0\xD0\xBA\xD1\x80\xD1\x8B\xD1\x82\xD1\x8C" : "Close");
}

/* ---------------- Per-Frame Interaction Tick ---------------- */

static void handle_keyboard_input(Il2CppObject *kb, uint64_t now_ms) {
    if (!kb) return;

    /* F8 always toggles */
    if (kb_btn_was_pressed(kb, g_mi_kb_f8)) {
        if (g_ui.open) {
            close_modal();
        } else {
            open_modal();
        }
        return;
    }

    if (!g_ui.open) return;

    if (kb_btn_was_pressed(kb, g_mi_kb_esc)) {
        if (g_ui.edit_param_idx >= 0) {
            cancel_text_edit();
            set_status("Input edit cancelled.", "Ввод отменён.", false);
            g_ui.suppress_pause_until_ms = now_ms + 180ULL;
        } else {
            close_modal();
        }
        return;
    }

    bool shift = kb_is_shift_held(kb);

    /* Text-edit mode for numeric input */
    if (g_ui.edit_param_idx >= 0) {
        if (kb_btn_was_pressed(kb, g_mi_kb_enter) || kb_btn_was_pressed(kb, g_mi_kb_num_enter)) {
            commit_text_edit();
            return;
        }

        char typed = '\0';
        for (int d = 0; d < 10; ++d) {
            if (kb_btn_was_pressed(kb, g_mi_kb_digits[d]) ||
                kb_btn_was_pressed(kb, g_mi_kb_numpads[d])) {
                typed = (char)('0' + d);
                break;
            }
        }
        if (typed == '\0' && (kb_btn_was_pressed(kb, g_mi_kb_period) ||
                              kb_btn_was_pressed(kb, g_mi_kb_num_period))) {
            typed = '.';
        }
        if (typed == '\0' && (kb_btn_was_pressed(kb, g_mi_kb_minus) ||
                              kb_btn_was_pressed(kb, g_mi_kb_num_minus))) {
            typed = '-';
        }

        if (typed != '\0') {
            if (g_ui.edit_replace_first) {
                g_ui.edit_buf[0] = '\0';
                g_ui.edit_replace_first = false;
            }
            size_t len = strlen(g_ui.edit_buf);
            if (len + 1u < sizeof(g_ui.edit_buf)) {
                g_ui.edit_buf[len] = typed;
                g_ui.edit_buf[len + 1u] = '\0';
            }
            return;
        }

        bool bs_fire = false;
        if (kb_btn_was_pressed(kb, g_mi_kb_backspace)) {
            bs_fire = true;
            g_ui.repeat_key = UI_KEY_BACKSPACE;
            g_ui.repeat_next_ms = now_ms + S2CP_UI_KEY_DELAY_MS;
        } else if (g_ui.repeat_key == UI_KEY_BACKSPACE && kb_btn_is_pressed(kb, g_mi_kb_backspace)) {
            if (now_ms >= g_ui.repeat_next_ms) {
                bs_fire = true;
                g_ui.repeat_next_ms = now_ms + S2CP_UI_KEY_REPEAT_MS;
            }
        } else if (g_ui.repeat_key == UI_KEY_BACKSPACE) {
            g_ui.repeat_key = UI_KEY_NONE;
        }

        if (bs_fire) {
            g_ui.edit_replace_first = false;
            size_t len = strlen(g_ui.edit_buf);
            if (len > 0u) {
                g_ui.edit_buf[len - 1u] = '\0';
            }
        }
        return;
    }

    /* Tab switches category */
    if (kb_btn_was_pressed(kb, g_mi_kb_tab)) {
        int next = (int)g_ui.active_tab + (shift ? -1 : 1);
        if (next < 0) next = (int)S2CP_CFG_CAT_COUNT - 1;
        if (next >= (int)S2CP_CFG_CAT_COUNT) next = 0;
        g_ui.active_tab = (s2cp_cfg_category_t)next;
        rebuild_tab_list();
        return;
    }

    /* Enter toggles selected bool/enum or starts text edit on numeric */
    if (kb_btn_was_pressed(kb, g_mi_kb_enter) || kb_btn_was_pressed(kb, g_mi_kb_num_enter)) {
        if (g_ui.selected_row >= 0 && (size_t)g_ui.selected_row < g_ui.tab_param_count) {
            size_t pidx = g_ui.tab_param_indices[g_ui.selected_row];
            if (!s2cp_config_is_param_editable(pidx, g_ui.session_mode)) {
                set_locked_status_msg(pidx, g_ui.session_mode);
                return;
            }
            const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(pidx);
            if (d) {
                if (d->type == S2CP_CFG_TYPE_BOOL || d->type == S2CP_CFG_TYPE_BANNER_ENUM) {
                    (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, 1, false);
                } else if (d->type == S2CP_CFG_TYPE_I32_ENUM) {
                    (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, 1, false);
                } else {
                    begin_text_edit(pidx);
                }
            }
        }
        return;
    }

    /* Up / Down / Left / Right with smooth repeat (380ms / 45ms) */
    struct {
        ui_key_action_t act;
        const MethodInfo *getter;
    } nav_keys[4] = {
        { UI_KEY_UP,    g_mi_kb_up },
        { UI_KEY_DOWN,  g_mi_kb_down },
        { UI_KEY_LEFT,  g_mi_kb_left },
        { UI_KEY_RIGHT, g_mi_kb_right }
    };

    for (int k = 0; k < 4; ++k) {
        ui_key_action_t act = nav_keys[k].act;
        const MethodInfo *gt = nav_keys[k].getter;
        bool fire = false;
        if (kb_btn_was_pressed(kb, gt)) {
            fire = true;
            g_ui.repeat_key = act;
            g_ui.repeat_next_ms = now_ms + S2CP_UI_KEY_DELAY_MS;
        } else if (g_ui.repeat_key == act && kb_btn_is_pressed(kb, gt)) {
            if (now_ms >= g_ui.repeat_next_ms) {
                fire = true;
                g_ui.repeat_next_ms = now_ms + S2CP_UI_KEY_REPEAT_MS;
            }
        } else if (g_ui.repeat_key == act && !kb_btn_is_pressed(kb, gt)) {
            g_ui.repeat_key = UI_KEY_NONE;
        }

        if (fire && g_ui.tab_param_count > 0u) {
            if (act == UI_KEY_UP) {
                g_ui.selected_row = (g_ui.selected_row > 0) ? (g_ui.selected_row - 1) : 0;
                ensure_row_visible(g_ui.selected_row);
            } else if (act == UI_KEY_DOWN) {
                int32_t max_r = (int32_t)g_ui.tab_param_count - 1;
                g_ui.selected_row = (g_ui.selected_row < max_r) ? (g_ui.selected_row + 1) : max_r;
                ensure_row_visible(g_ui.selected_row);
            } else if (act == UI_KEY_LEFT || act == UI_KEY_RIGHT) {
                if (g_ui.selected_row >= 0 && (size_t)g_ui.selected_row < g_ui.tab_param_count) {
                    size_t pidx = g_ui.tab_param_indices[g_ui.selected_row];
                    if (!s2cp_config_is_param_editable(pidx, g_ui.session_mode)) {
                        set_locked_status_msg(pidx, g_ui.session_mode);
                    } else {
                        (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx,
                                                     (act == UI_KEY_RIGHT) ? 1 : -1, shift);
                    }
                }
            }
        }
    }
}

static void handle_mouse_input(ui_vec2_t mouse_pos, float scroll_y, bool mouse_down, bool mouse_held, bool shift_held) {
    if (!g_ui.open) {
        if (g_ui.pill_visible && mouse_down && hit_test_rt(g_ui.pill_rt, mouse_pos)) {
            open_modal();
        }
        return;
    }

    /* Mouse wheel scrolling inside viewport */
    if (fabsf(scroll_y) > 0.01f && hit_test_rt(g_ui.viewport_rt, mouse_pos)) {
        g_ui.scroll_px -= scroll_y * 44.0f;
        clamp_scroll();
    }

    /* Active slider or scrollbar drag */
    if (!mouse_held) {
        g_ui.dragging_slider_row = -1;
        g_ui.dragging_scrollbar = false;
    } else {
        if (g_ui.dragging_slider_row >= 0 && (size_t)g_ui.dragging_slider_row < g_ui.tab_param_count) {
            ui_row_widgets_t *rw = &g_ui.rows[g_ui.dragging_slider_row];
            size_t pidx = g_ui.tab_param_indices[g_ui.dragging_slider_row];
            if (!s2cp_config_is_param_editable(pidx, g_ui.session_mode)) {
                g_ui.dragging_slider_row = -1;
                set_locked_status_msg(pidx, g_ui.session_mode);
                return;
            }
            float nx = 0.0f;
            if (rt_screen_to_normalized(rw->slider_track_rt, mouse_pos, &nx, NULL)) {
                (void)s2cp_config_set_param_normalized(&g_ui.draft_cfg, pidx, nx);
            }
            return;
        }
        if (g_ui.dragging_scrollbar) {
            float ny = 0.0f;
            if (rt_screen_to_normalized(g_ui.sb_track_rt, mouse_pos, NULL, &ny)) {
                g_ui.scroll_px = ny * max_scroll_px();
                clamp_scroll();
            }
            return;
        }
    }

    if (!mouse_down) {
        return;
    }

    /* Commit edit if clicking anywhere outside the currently edited input box */
    if (g_ui.edit_param_idx >= 0) {
        bool clicked_same_box = false;
        for (size_t r = 0u; r < g_ui.tab_param_count; ++r) {
            if ((int32_t)g_ui.tab_param_indices[r] == g_ui.edit_param_idx &&
                hit_test_rt(g_ui.rows[r].input_box_rt, mouse_pos)) {
                clicked_same_box = true;
                break;
            }
        }
        if (!clicked_same_box) {
            commit_text_edit();
        }
    }

    /* Header buttons */
    if (hit_test_rt(g_ui.btn_lang_rt, mouse_pos)) {
        g_ui.lang_ru = !g_ui.lang_ru;
        g_ui.status_msg[0] = '\0';
        return;
    }
    if (hit_test_rt(g_ui.btn_close_x_rt, mouse_pos)) {
        close_modal();
        return;
    }

    /* Category tabs */
    for (size_t c = 0u; c < S2CP_CFG_CAT_COUNT; ++c) {
        if (hit_test_rt(g_ui.tab_rt[c], mouse_pos)) {
            if (g_ui.active_tab != (s2cp_cfg_category_t)c) {
                g_ui.active_tab = (s2cp_cfg_category_t)c;
                rebuild_tab_list();
            }
            return;
        }
    }

    /* Scrollbar click */
    if (max_scroll_px() > 1.0f && hit_test_rt(g_ui.sb_track_rt, mouse_pos)) {
        g_ui.dragging_scrollbar = true;
        float ny = 0.0f;
        if (rt_screen_to_normalized(g_ui.sb_track_rt, mouse_pos, NULL, &ny)) {
            g_ui.scroll_px = ny * max_scroll_px();
            clamp_scroll();
        }
        return;
    }

    /* Footer buttons */
    if (hit_test_rt(g_ui.btn_save_rt, mouse_pos)) {
        action_save_and_apply();
        return;
    }
    if (hit_test_rt(g_ui.btn_reload_rt, mouse_pos)) {
        action_reload_from_disk();
        return;
    }
    if (hit_test_rt(g_ui.btn_reset_rt, mouse_pos)) {
        action_reset_defaults();
        return;
    }
    if (hit_test_rt(g_ui.btn_close_rt, mouse_pos)) {
        close_modal();
        return;
    }

    /* Viewport rows */
    if (hit_test_rt(g_ui.viewport_rt, mouse_pos)) {
        for (size_t r = 0u; r < g_ui.tab_param_count; ++r) {
            ui_row_widgets_t *rw = &g_ui.rows[r];
            if (!hit_test_rt(rw->row_rt, mouse_pos)) {
                continue;
            }
            g_ui.selected_row = (int32_t)r;
            size_t pidx = g_ui.tab_param_indices[r];
            const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(pidx);
            if (!d) return;

            if (!s2cp_config_is_param_editable(pidx, g_ui.session_mode)) {
                if (hit_test_rt(rw->btn_reset_row_rt, mouse_pos) ||
                    hit_test_rt(rw->btn_toggle_rt, mouse_pos) ||
                    hit_test_rt(rw->btn_minus_rt, mouse_pos) ||
                    hit_test_rt(rw->btn_plus_rt, mouse_pos) ||
                    hit_test_rt(rw->input_box_rt, mouse_pos) ||
                    hit_test_rt(rw->slider_track_rt, mouse_pos)) {
                    set_locked_status_msg(pidx, g_ui.session_mode);
                }
                return;
            }

            if (hit_test_rt(rw->btn_reset_row_rt, mouse_pos)) {
                reset_single_param_default(pidx);
                return;
            }

            if (d->type == S2CP_CFG_TYPE_BOOL || d->type == S2CP_CFG_TYPE_BANNER_ENUM) {
                if (hit_test_rt(rw->btn_toggle_rt, mouse_pos)) {
                    (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, 1, false);
                }
                return;
            }

            if (d->type == S2CP_CFG_TYPE_I32_ENUM) {
                if (hit_test_rt(rw->btn_minus_rt, mouse_pos)) {
                    (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, -1, false);
                } else if (hit_test_rt(rw->btn_plus_rt, mouse_pos)) {
                    (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, 1, false);
                } else if (hit_test_rt(rw->input_box_rt, mouse_pos)) {
                    /* Cycle LogLevel 0..3 */
                    int32_t cur = g_ui.draft_cfg.log_level;
                    g_ui.draft_cfg.log_level = (cur + 1) % 4;
                    s2cp_config_sanitize(&g_ui.draft_cfg);
                }
                return;
            }

            /* U32 / F32 */
            if (hit_test_rt(rw->btn_minus_rt, mouse_pos)) {
                (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, -1, shift_held);
            } else if (hit_test_rt(rw->btn_plus_rt, mouse_pos)) {
                (void)s2cp_config_step_param(&g_ui.draft_cfg, pidx, 1, shift_held);
            } else if (hit_test_rt(rw->input_box_rt, mouse_pos)) {
                begin_text_edit(pidx);
            } else if (hit_test_rt(rw->slider_track_rt, mouse_pos)) {
                g_ui.dragging_slider_row = (int32_t)r;
                float nx = 0.0f;
                if (rt_screen_to_normalized(rw->slider_track_rt, mouse_pos, &nx, NULL)) {
                    (void)s2cp_config_set_param_normalized(&g_ui.draft_cfg, pidx, nx);
                }
            }
            return;
        }
    }
}

static void s2cp_ui_selftest_tick_impl(uint64_t now_ms);

static void ui_frame_tick(void) {
    if (!g_ui.installed || g_ui.in_tick) return;
    g_ui.in_tick = true;

    uint64_t now_ms = s2cp_now_ms();

    if (!g_ui.theme_resolved) {
        resolve_native_theme_and_assets();
    }

    if (!g_ui.built || !is_unity_alive(g_ui.root_go)) {
        if (!build_ui_tree()) {
            g_ui.in_tick = false;
            return;
        }
    } else if (g_ui.theme_resolved && !g_ui.theme_applied_to_tree) {
        apply_theme_to_built_ui();
    }

    if (!g_ui.lang_initialized) {
        g_ui.lang_ru = s2cp_ui_use_russian();
        g_ui.lang_initialized = true;
    }

    /* Multi-frame Cyrillic font discovery retry until valid TMP_FontAsset is found */
    probe_cyrillic_font_if_needed(now_ms, false);

    /* Corner pill visibility: Main Menu / Lobby / Pause Menu only (hidden in active unpaused gameplay) */
    bool show_pill = false;
    if (!g_ui.open) {
        show_pill = is_main_menu_or_lobby() || is_pause_menu_open();
    }
    if (show_pill != g_ui.pill_visible) {
        g_ui.pill_visible = show_pill;
        ui_set_go_active(g_ui.pill_go, show_pill);
    }

    /* Keep input/cursor isolated while open, and poll live host/session updates */
    if (g_ui.open) {
        sync_session_and_remote_config(false);
        enforce_open_cursor(false);
        (void)sync_chat_source_registration();
        enforce_send_nav_disabled();
        if (g_mi_evtsys_get_cur && g_mi_evtsys_get_sel && g_mi_evtsys_set_sel) {
            bool ok = false;
            Il2CppObject *es = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_cur, NULL, NULL, &ok);
            if (ok && is_unity_alive(es)) {
                Il2CppObject *sel = s2cp_il2cpp_invoke_safe(g_mi_evtsys_get_sel, es, NULL, &ok);
                if (ok && sel != NULL) {
                    void *a[1] = { NULL };
                    (void)s2cp_il2cpp_invoke_safe(g_mi_evtsys_set_sel, es, a, &ok);
                }
            }
        }
    }

    Il2CppObject *kb = NULL;
    if (g_mi_kb_get_cur) {
        bool ok_kb = false;
        kb = s2cp_il2cpp_invoke_safe(g_mi_kb_get_cur, NULL, NULL, &ok_kb);
        if (!ok_kb || !s2cp_is_readable_ptr(kb, 16u)) {
            kb = NULL;
        }
    }
    bool shift_held = kb ? kb_is_shift_held(kb) : false;

    handle_keyboard_input(kb, now_ms);

    ui_vec2_t mouse_pos = { -9999.0f, -9999.0f };
    float scroll_y = 0.0f;
    bool mouse_down = false;
    bool mouse_held = false;
    if (g_ui.open || g_ui.pill_visible) {
        (void)get_mouse_screen_pos(&mouse_pos, &scroll_y, &mouse_down, &mouse_held);
        handle_mouse_input(mouse_pos, scroll_y, mouse_down, mouse_held, shift_held);
    }

    refresh_ui_layout_and_texts(now_ms, mouse_pos);

    s2cp_ui_selftest_tick_impl(now_ms);

    g_ui.in_tick = false;
}

/* ---------------- Detours ---------------- */

static void hk_evtsys_update(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_evtsys_update) {
        orig_evtsys_update(self, mi);
    }
    ui_frame_tick();
}

static void hk_pause_toggle_menu(Il2CppObject *self,
                                 int32_t menu_type,
                                 uint64_t override_toggle,
                                 uint64_t state_to_go_to,
                                 const MethodInfo *mi) {
    if (g_ui.open || s2cp_now_ms() < g_ui.suppress_pause_until_ms) {
        return;
    }
    if (orig_pause_toggle) {
        orig_pause_toggle(self, menu_type, override_toggle, state_to_go_to, mi);
    }
}

static void hk_pause_open_input(Il2CppObject *self, const MethodInfo *mi) {
    if (g_ui.open || s2cp_now_ms() < g_ui.suppress_pause_until_ms) {
        return;
    }
    if (orig_pause_open) {
        orig_pause_open(self, mi);
    }
}

static void hk_pause_close_input(Il2CppObject *self, const MethodInfo *mi) {
    if (g_ui.open || s2cp_now_ms() < g_ui.suppress_pause_until_ms) {
        return;
    }
    if (orig_pause_close) {
        orig_pause_close(self, mi);
    }
}

static void hk_ingame_menu_close_input(Il2CppObject *self, const MethodInfo *mi) {
    if (g_ui.open || s2cp_now_ms() < g_ui.suppress_pause_until_ms) {
        return;
    }
    if (orig_ingame_menu_close) {
        orig_ingame_menu_close(self, mi);
    }
}

/* ---------------- In-Game Self-Test State Machine (S2CP_SELFTEST=1) ---------------- */

typedef enum selftest_phase {
    ST_PHASE_INIT = 0,
    ST_PHASE_WAIT_READY,
    ST_PHASE_OPEN_AND_HOLD,
    ST_PHASE_GROUP1_AND_CLOSE,
    ST_PHASE_POST_CLOSE_AND_FINISH,
    ST_PHASE_DONE
} selftest_phase_t;

typedef struct selftest_state {
    bool                enabled;
    selftest_phase_t    phase;
    uint64_t            start_ms;
    uint32_t            open_frames;
    uint32_t            post_close_frames;
    uint32_t            start_veh;
    uint32_t            start_exc;

    bool                orig_ini_exists;
    uint8_t             orig_ini_bytes[65536];
    size_t              orig_ini_len;
    s2cp_config_t       orig_cfg;
    bool                orig_lang_ru;
    s2cp_cfg_category_t orig_tab;

    bool                g1_ok;
} selftest_state_t;

static selftest_state_t g_selftest;

static void s2cp_ui_selftest_tick_impl(uint64_t now_ms) {
    if (g_selftest.phase == ST_PHASE_DONE) {
        return;
    }

    if (g_selftest.phase == ST_PHASE_INIT) {
        WCHAR env_buf[16];
        DWORD n = GetEnvironmentVariableW(L"S2CP_SELFTEST", env_buf,
                                          (DWORD)(sizeof(env_buf) / sizeof(env_buf[0])));
        if (n == 0u || env_buf[0] != L'1' || (n > 1u && env_buf[1] != L'\0')) {
            g_selftest.enabled = false;
            g_selftest.phase = ST_PHASE_DONE;
            return;
        }
        g_selftest.enabled = true;
        g_selftest.start_ms = now_ms;
        g_selftest.phase = ST_PHASE_WAIT_READY;
        s2cp_log(1, "S2CP_SELFTEST: armed on Unity main thread (readiness_timeout=45000ms)");
    }

    if (g_selftest.phase == ST_PHASE_WAIT_READY) {
        Il2CppObject *cfont = resolve_pinned_unity_obj(&g_ui.cyrillic_font_gc, &g_ui.cyrillic_font);
        bool ready = g_ui.built && is_unity_alive(g_ui.root_go) &&
                     g_ui.theme_resolved && is_unity_alive(cfont);
        if (!ready) {
            if (now_ms - g_selftest.start_ms >= 45000ULL) {
                s2cp_log(0, "S2CP_SELFTEST FAIL (readiness timeout after %llu ms: built=%d, root=%d, theme=%d, font=%d, veh=%u, exc=%u)",
                         (unsigned long long)(now_ms - g_selftest.start_ms),
                         g_ui.built ? 1 : 0,
                         is_unity_alive(g_ui.root_go) ? 1 : 0,
                         g_ui.theme_resolved ? 1 : 0,
                         is_unity_alive(cfont) ? 1 : 0,
                         (unsigned)s2cp_veh_get_fault_count(),
                         (unsigned)s2cp_il2cpp_get_managed_exc_count());
                g_selftest.phase = ST_PHASE_DONE;
            }
            return;
        }

        g_selftest.start_veh = s2cp_veh_get_fault_count();
        g_selftest.start_exc = s2cp_il2cpp_get_managed_exc_count();

        if (g_ui.ini_path[0] == '\0') {
            resolve_ini_path(g_ui.ini_path, sizeof(g_ui.ini_path));
        }
        g_selftest.orig_ini_exists = false;
        g_selftest.orig_ini_len = 0u;
        if (g_ui.ini_path[0] != '\0') {
            FILE *fp = fopen(g_ui.ini_path, "rb");
            if (fp) {
                size_t nr = fread(g_selftest.orig_ini_bytes, 1u, sizeof(g_selftest.orig_ini_bytes), fp);
                int extra = fgetc(fp);
                fclose(fp);
                if (extra != EOF) {
                    s2cp_log(0, "S2CP_SELFTEST FAIL (S2CoopPlus.ini exceeds 64KiB snapshot buffer)");
                    g_selftest.phase = ST_PHASE_DONE;
                    return;
                }
                g_selftest.orig_ini_exists = true;
                g_selftest.orig_ini_len = nr;
            }
        }

        s2cp_net_get_local_config(&g_selftest.orig_cfg);
        s2cp_config_sanitize(&g_selftest.orig_cfg);
        if (!g_ui.lang_initialized) {
            g_ui.lang_ru = s2cp_ui_use_russian();
            g_ui.lang_initialized = true;
        }
        g_selftest.orig_lang_ru = g_ui.lang_ru;
        g_selftest.orig_tab = g_ui.active_tab;

        if (!g_ui.open) {
            open_modal();
        }
        bool pause_suppressed = false;
        if (g_ui.open) {
            hk_pause_toggle_menu(NULL, 0, 0, 0, NULL);
            hk_pause_open_input(NULL, NULL);
            hk_pause_close_input(NULL, NULL);
            hk_ingame_menu_close_input(NULL, NULL);
            pause_suppressed = g_ui.open;
        }

        g_selftest.g1_ok = g_ui.open && pause_suppressed && (g_mi_kb_f8 != NULL);
        g_selftest.open_frames = 0u;
        g_selftest.phase = ST_PHASE_OPEN_AND_HOLD;
        return;
    }

    if (g_selftest.phase == ST_PHASE_OPEN_AND_HOLD) {
        if (!g_ui.open) {
            g_selftest.g1_ok = false;
        } else {
            hk_pause_toggle_menu(NULL, 0, 0, 0, NULL);
            hk_pause_open_input(NULL, NULL);
            hk_pause_close_input(NULL, NULL);
            hk_ingame_menu_close_input(NULL, NULL);
        }
        g_selftest.open_frames++;
        if (g_selftest.open_frames >= 3u) {
            g_selftest.phase = ST_PHASE_GROUP1_AND_CLOSE;
        }
        return;
    }

    if (g_selftest.phase == ST_PHASE_GROUP1_AND_CLOSE) {
        ui_vec2_t dummy_mouse = { -9999.0f, -9999.0f };
        bool tabs_ok = true;

        g_ui.active_tab = S2CP_CFG_CAT_NETCODE;
        rebuild_tab_list();
        if (g_ui.tab_param_count != 17u) tabs_ok = false;
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);

        g_ui.active_tab = S2CP_CFG_CAT_GAMEPLAY;
        rebuild_tab_list();
        if (g_ui.tab_param_count != 14u) tabs_ok = false;
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);

        g_ui.active_tab = S2CP_CFG_CAT_DIAGNOSTICS;
        rebuild_tab_list();
        if (g_ui.tab_param_count != 1u) tabs_ok = false;
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);

        g_ui.active_tab = S2CP_CFG_CAT_NETCODE;
        rebuild_tab_list();
        if (g_ui.tab_param_count != 17u) tabs_ok = false;
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);

        /* RU/EN toggle & restore */
        g_ui.lang_ru = !g_selftest.orig_lang_ru;
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);
        bool lang_flipped = (g_ui.lang_ru != g_selftest.orig_lang_ru);
        g_ui.lang_ru = g_selftest.orig_lang_ru;
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);
        bool lang_ok = lang_flipped && (g_ui.lang_ru == g_selftest.orig_lang_ru);

        /* Scroll test on Netcode (17 rows) */
        g_ui.scroll_px = 120.0f;
        clamp_scroll();
        bool scroll_ok = (g_ui.scroll_px > 0.0f);
        refresh_ui_layout_and_texts(now_ms, dummy_mouse);
        g_ui.scroll_px = 0.0f;

        /* Real save/reload round-trip on reversible non-restart field */
        int32_t test_log_lvl = (g_selftest.orig_cfg.log_level == 2) ? 3 : 2;
        int32_t distinct_lvl = (test_log_lvl == 1) ? 0 : 1;
        g_ui.draft_cfg.log_level = test_log_lvl;
        action_save_and_apply();
        bool saved_ok = (g_ui.saved_cfg.log_level == test_log_lvl);

        g_ui.draft_cfg.log_level = distinct_lvl;
        action_reload_from_disk();
        bool reloaded_ok = (g_ui.draft_cfg.log_level == test_log_lvl);

        /* Restore exact original S2CoopPlus.ini bytes on disk */
        bool restore_ok = false;
        if (g_selftest.orig_ini_exists) {
            FILE *fp = fopen(g_ui.ini_path, "wb");
            if (fp) {
                size_t nw = 0u;
                if (g_selftest.orig_ini_len > 0u) {
                    nw = fwrite(g_selftest.orig_ini_bytes, 1u, g_selftest.orig_ini_len, fp);
                }
                if (fflush(fp) == 0 && fclose(fp) == 0 && nw == g_selftest.orig_ini_len) {
                    restore_ok = true;
                }
            }
        } else {
            if (remove(g_ui.ini_path) == 0 || DeleteFileA(g_ui.ini_path)) {
                restore_ok = true;
            }
        }

        g_ui.saved_cfg = g_selftest.orig_cfg;
        g_ui.draft_cfg = g_selftest.orig_cfg;
        s2cp_net_set_local_config(&g_selftest.orig_cfg);
        g_ui.lang_ru = g_selftest.orig_lang_ru;
        g_ui.active_tab = g_selftest.orig_tab;
        rebuild_tab_list();
        g_ui.status_msg[0] = '\0';
        g_ui.status_is_error = false;

        close_modal();
        bool closed_ok = (!g_ui.open);

        g_selftest.g1_ok = g_selftest.g1_ok && tabs_ok && lang_ok && scroll_ok &&
                           saved_ok && reloaded_ok && restore_ok && closed_ok;
        s2cp_log(1, "Selftest UI: g1_ok=%d (tabs=%d, lang=%d, scroll=%d, save=%d, reload=%d, restore=%d, close=%d)",
                 g_selftest.g1_ok ? 1 : 0, tabs_ok ? 1 : 0, lang_ok ? 1 : 0,
                 scroll_ok ? 1 : 0, saved_ok ? 1 : 0, reloaded_ok ? 1 : 0,
                 restore_ok ? 1 : 0, closed_ok ? 1 : 0);
        g_selftest.post_close_frames = 0u;
        g_selftest.phase = ST_PHASE_POST_CLOSE_AND_FINISH;
        return;
    }

    if (g_selftest.phase == ST_PHASE_POST_CLOSE_AND_FINISH) {
        g_selftest.post_close_frames++;
        if (g_selftest.post_close_frames < 1u) {
            return;
        }

        bool g2_ok = s2cp_net_run_selftest();

        Il2CppObject *cfont = resolve_pinned_unity_obj(&g_ui.cyrillic_font_gc, &g_ui.cyrillic_font);
        bool theme_ok = g_ui.theme_resolved;
        bool font_ok = is_unity_alive(cfont);
        bool gp_ok = s2cp_gameplay_run_selftest();
        bool g3_ok = theme_ok && font_ok && gp_ok;

        uint32_t end_veh = s2cp_veh_get_fault_count();
        uint32_t end_exc = s2cp_il2cpp_get_managed_exc_count();
        bool faults_ok = (end_veh == g_selftest.start_veh) &&
                         (end_exc == g_selftest.start_exc) &&
                         (end_veh == 0u) && (end_exc == 0u);

        if (g_selftest.g1_ok && g2_ok && g3_ok && faults_ok) {
            s2cp_log(1, "S2CP_SELFTEST PASS (g1_ui=%d, g2_net=%d, g3_theme=%d, g3_font=%d, g3_gp=%d, veh=%u, exc=%u)",
                     1, 1, 1, 1, 1, (unsigned)end_veh, (unsigned)end_exc);
        } else {
            s2cp_log(0, "S2CP_SELFTEST FAIL (g1_ui=%d, g2_net=%d, g3_theme=%d, g3_font=%d, g3_gp=%d, veh=%u->%u, exc=%u->%u)",
                     g_selftest.g1_ok ? 1 : 0, g2_ok ? 1 : 0,
                     theme_ok ? 1 : 0, font_ok ? 1 : 0, gp_ok ? 1 : 0,
                     (unsigned)g_selftest.start_veh, (unsigned)end_veh,
                     (unsigned)g_selftest.start_exc, (unsigned)end_exc);
        }
        g_selftest.phase = ST_PHASE_DONE;
    }
}

/* ---------------- Public Lifecycle ---------------- */

static bool install_ui_hook(s2cp_hook_t *hk,
                            const char *label,
                            const MethodInfo *mi,
                            void *detour,
                            void **out_orig) {
    if (!mi) {
        s2cp_log(1, "WARN: ConfigUI MethodInfo not found for %s", label);
        return false;
    }
    void *ptr = s2cp_il2cpp_get_method_ptr(mi);
    if (!ptr) {
        s2cp_log(1, "WARN: ConfigUI null methodPointer for %s", label);
        return false;
    }
    if (!s2cp_hook_install(hk, label, ptr, detour, out_orig, true)) {
        s2cp_log(0, "ERR: Failed to install ConfigUI hook %s", label);
        return false;
    }
    s2cp_log(1, "Hooked %-44s RVA=0x%llX (patch=%zuB)",
             label, (unsigned long long)s2cp_il2cpp_rva(ptr), hk->patch_size);
    return true;
}

bool s2cp_config_ui_install(void) {
    memset(&g_ui, 0, sizeof(g_ui));
    memset(&g_selftest, 0, sizeof(g_selftest));
    init_default_tactical_palette();
    g_ui.selected_row = 0;
    g_ui.hovered_row = -1;
    g_ui.dragging_slider_row = -1;
    g_ui.edit_param_idx = -1;
    resolve_ini_path(g_ui.ini_path, sizeof(g_ui.ini_path));
    s2cp_gameplay_get_startup_config(&g_ui.startup_cfg);
    s2cp_net_get_local_config(&g_ui.saved_cfg);
    s2cp_config_sanitize(&g_ui.saved_cfg);
    g_ui.draft_cfg = g_ui.saved_cfg;
    g_ui.session_mode = S2CP_SESSION_MAIN_MENU;
    g_ui.prev_mode = S2CP_SESSION_MAIN_MENU;

    if (g_il2cpp.game_assembly) {
        g_fn_cls_get_type = (fn_ui_class_get_type_t)(void *)GetProcAddress(g_il2cpp.game_assembly, "il2cpp_class_get_type");
        g_fn_type_get_obj = (fn_ui_type_get_object_t)(void *)GetProcAddress(g_il2cpp.game_assembly, "il2cpp_type_get_object");
    }

    g_cls_go           = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "GameObject");
    g_cls_uobj         = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "Object");
    g_cls_comp         = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "Component");
    g_cls_tr           = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "Transform");
    g_cls_rt           = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "RectTransform");
    g_cls_rt_util      = find_class_any("UnityEngine.UIModule.dll", "UnityEngine.CoreModule.dll", "UnityEngine.dll", "UnityEngine", "RectTransformUtility");
    g_cls_canvas       = find_class_any("UnityEngine.UIModule.dll", "UnityEngine.CoreModule.dll", "UnityEngine.dll", "UnityEngine", "Canvas");
    g_cls_scaler       = find_class_any("UnityEngine.UI.dll", NULL, NULL, "UnityEngine.UI", "CanvasScaler");
    g_cls_raycaster    = find_class_any("UnityEngine.UI.dll", NULL, NULL, "UnityEngine.UI", "GraphicRaycaster");
    g_cls_image        = find_class_any("UnityEngine.UI.dll", NULL, NULL, "UnityEngine.UI", "Image");
    g_cls_mask2d       = find_class_any("UnityEngine.UI.dll", NULL, NULL, "UnityEngine.UI", "RectMask2D");
    g_cls_evtsys       = find_class_any("UnityEngine.UI.dll", NULL, NULL, "UnityEngine.EventSystems", "EventSystem");
    g_cls_resources        = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "Resources");
    g_cls_cursor           = find_class_any("UnityEngine.CoreModule.dll", "UnityEngine.dll", NULL, "UnityEngine", "Cursor");
    g_cls_mouse            = find_class_any("Unity.InputSystem.dll", NULL, NULL, "UnityEngine.InputSystem", "Mouse");
    g_cls_pointer          = find_class_any("Unity.InputSystem.dll", NULL, NULL, "UnityEngine.InputSystem", "Pointer");
    g_cls_input_ctrl_ext   = find_class_any("Unity.InputSystem.dll", NULL, NULL, "UnityEngine.InputSystem", "InputControlExtensions");
    g_cls_input_ui_mod     = find_class_any("Unity.InputSystem.dll", NULL, NULL, "UnityEngine.InputSystem.UI", "InputSystemUIInputModule");
    g_cls_keyboard         = find_class_any("Unity.InputSystem.dll", NULL, NULL, "UnityEngine.InputSystem", "Keyboard");
    g_cls_btn_ctrl         = find_class_any("Unity.InputSystem.dll", NULL, NULL, "UnityEngine.InputSystem.Controls", "ButtonControl");
    g_cls_tmp_ugui         = find_class_any("Unity.TextMeshPro.dll", NULL, NULL, "TMPro", "TextMeshProUGUI");
    g_cls_tmp_font         = find_class_any("Unity.TextMeshPro.dll", NULL, NULL, "TMPro", "TMP_FontAsset");
    g_cls_tmp_settings     = find_class_any("Unity.TextMeshPro.dll", NULL, NULL, "TMPro", "TMP_Settings");
    g_cls_pause_ctrl       = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.UI", "PauseMenuController");
    g_cls_pause_menu       = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.UI", "PauseMenu");
    g_cls_ingame_menu_base = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.UI", "IngameMenuControllerBase");
    g_cls_bug_blocker      = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.UI.Gameplay.PauseMenu", "BugReporterBlockInputWhileActive");
    g_cls_fw_env           = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.Meta", "FrameworkEnvironment");
    g_cls_campaign         = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.Gameplay.GameplayManagers", "Campaign");
    g_cls_entity_mgr       = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.Gameplay.GameplayManagers", "GameEntityManager");
    g_cls_game_entity      = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.Gameplay.Entities", "GameEntity");
    g_cls_base_player_ctrl = find_class_any("Framework.dll", NULL, NULL, "FlowFire.Framework.Gameplay.Entities", "BasePlayerController");
    g_cls_iface_mgr        = find_class_any("Framework.dll", NULL, NULL, "InterfaceThemeManager", "InterfaceManager");
    g_cls_theme            = find_class_any("Framework.dll", NULL, NULL, "", "Theme");
    g_cls_typography       = find_class_any("Framework.dll", NULL, NULL, "", "Typography");

    if (g_cls_uobj) {
        g_off_uobj_cached_ptr = s2cp_il2cpp_get_field_offset(g_cls_uobj, "m_CachedPtr");
    }

    /* Core GameObject / Transform / RectTransform methods */
    g_mi_go_ctor1          = s2cp_il2cpp_find_method_by_param_type(g_cls_go, ".ctor", 1, 0, "String");
    g_mi_go_add_comp       = s2cp_il2cpp_find_method_by_param_type(g_cls_go, "AddComponent", 1, 0, "Type");
    g_mi_go_set_active     = s2cp_il2cpp_find_method(g_cls_go, "SetActive", 1);
    g_mi_go_get_tr         = s2cp_il2cpp_find_method(g_cls_go, "get_transform", 0);
    g_mi_comp_get_comp     = s2cp_il2cpp_find_method_by_param_type(g_cls_comp, "GetComponent", 1, 0, "Type");
    g_mi_uobj_dont_destroy = s2cp_il2cpp_find_method(g_cls_uobj, "DontDestroyOnLoad", 1);
    g_mi_uobj_find_all     = s2cp_il2cpp_find_method_by_param_type(g_cls_uobj, "FindObjectsOfType", 1, 0, "Type");
    g_mi_uobj_get_name     = find_method_hier(g_cls_uobj, "get_name", 0);
    g_mi_res_find_all      = s2cp_il2cpp_find_method_by_param_type(g_cls_resources, "FindObjectsOfTypeAll", 1, 0, "Type");
    g_mi_tr_set_parent     = find_method_hier(g_cls_tr, "SetParent", 2);

    g_mi_rt_set_amin         = find_method_hier(g_cls_rt, "set_anchorMin", 1);
    g_mi_rt_set_amax         = find_method_hier(g_cls_rt, "set_anchorMax", 1);
    g_mi_rt_set_pivot        = find_method_hier(g_cls_rt, "set_pivot", 1);
    g_mi_rt_set_apos         = find_method_hier(g_cls_rt, "set_anchoredPosition", 1);
    g_mi_rt_set_size         = find_method_hier(g_cls_rt, "set_sizeDelta", 1);
    g_mi_rt_get_rect         = find_method_hier(g_cls_rt, "get_rect", 0);
    g_mi_rtu_contains        = s2cp_il2cpp_find_method(g_cls_rt_util, "RectangleContainsScreenPoint", 3);
    g_mi_rtu_contains_2arg   = s2cp_il2cpp_find_method(g_cls_rt_util, "RectangleContainsScreenPoint", 2);
    g_mi_rtu_screen_to_local = s2cp_il2cpp_find_method(g_cls_rt_util, "ScreenPointToLocalPointInRectangle", 4);

    g_mi_canvas_set_rmode = s2cp_il2cpp_find_method(g_cls_canvas, "set_renderMode", 1);
    g_mi_canvas_set_order = s2cp_il2cpp_find_method(g_cls_canvas, "set_sortingOrder", 1);
    g_mi_scaler_set_mode  = s2cp_il2cpp_find_method(g_cls_scaler, "set_uiScaleMode", 1);
    g_mi_scaler_set_res   = s2cp_il2cpp_find_method(g_cls_scaler, "set_referenceResolution", 1);
    g_mi_scaler_set_match = s2cp_il2cpp_find_method(g_cls_scaler, "set_matchWidthOrHeight", 1);

    g_mi_img_set_color   = find_method_hier(g_cls_image, "set_color", 1);
    g_mi_img_set_raycast = find_method_hier(g_cls_image, "set_raycastTarget", 1);
    g_mi_img_set_sprite  = find_method_hier(g_cls_image, "set_sprite", 1);
    g_mi_img_set_type    = find_method_hier(g_cls_image, "set_type", 1);
    g_mi_img_set_ppu     = find_method_hier(g_cls_image, "set_pixelsPerUnitMultiplier", 1);

    g_mi_evtsys_get_cur = s2cp_il2cpp_find_method(g_cls_evtsys, "get_current", 0);
    g_mi_evtsys_get_sel = s2cp_il2cpp_find_method(g_cls_evtsys, "get_currentSelectedGameObject", 0);
    g_mi_evtsys_set_sel = s2cp_il2cpp_find_method(g_cls_evtsys, "SetSelectedGameObject", 1);
    g_mi_evtsys_get_nav = s2cp_il2cpp_find_method(g_cls_evtsys, "get_sendNavigationEvents", 0);
    g_mi_evtsys_set_nav = s2cp_il2cpp_find_method(g_cls_evtsys, "set_sendNavigationEvents", 1);

    g_mi_cursor_get_vis  = s2cp_il2cpp_find_method(g_cls_cursor, "get_visible", 0);
    g_mi_cursor_set_vis  = s2cp_il2cpp_find_method(g_cls_cursor, "set_visible", 1);
    g_mi_cursor_get_lock = s2cp_il2cpp_find_method(g_cls_cursor, "get_lockState", 0);
    g_mi_cursor_set_lock = s2cp_il2cpp_find_method(g_cls_cursor, "set_lockState", 1);

    g_mi_mouse_get_cur     = s2cp_il2cpp_find_method(g_cls_mouse, "get_current", 0);
    g_mi_mouse_get_scroll  = find_method_hier(g_cls_mouse, "get_scroll", 0);
    g_mi_mouse_get_left    = find_method_hier(g_cls_mouse, "get_leftButton", 0);
    g_mi_ptr_get_cur       = s2cp_il2cpp_find_method(g_cls_pointer, "get_current", 0);
    g_mi_ptr_get_pos       = find_method_hier(g_cls_pointer, "get_position", 0);
    g_mi_ptr_get_press     = find_method_hier(g_cls_pointer, "get_press", 0);
    g_mi_ctrl_read_val_obj = s2cp_il2cpp_find_method(g_cls_input_ctrl_ext, "ReadValueAsObject", 1);

    g_mi_uimod_get_lock_beh = find_method_hier(g_cls_input_ui_mod, "get_cursorLockBehavior", 0);
    g_mi_uimod_set_lock_beh = find_method_hier(g_cls_input_ui_mod, "set_cursorLockBehavior", 1);

    g_mi_kb_get_cur       = s2cp_il2cpp_find_method(g_cls_keyboard, "get_current", 0);
    g_mi_btn_was_pressed  = find_method_hier(g_cls_btn_ctrl, "get_wasPressedThisFrame", 0);
    g_mi_btn_is_pressed   = find_method_hier(g_cls_btn_ctrl, "get_isPressed", 0);
    g_mi_btn_was_released = find_method_hier(g_cls_btn_ctrl, "get_wasReleasedThisFrame", 0);

    g_mi_kb_f8         = s2cp_il2cpp_find_method(g_cls_keyboard, "get_f8Key", 0);
    g_mi_kb_esc        = s2cp_il2cpp_find_method(g_cls_keyboard, "get_escapeKey", 0);
    g_mi_kb_up         = s2cp_il2cpp_find_method(g_cls_keyboard, "get_upArrowKey", 0);
    g_mi_kb_down       = s2cp_il2cpp_find_method(g_cls_keyboard, "get_downArrowKey", 0);
    g_mi_kb_left       = s2cp_il2cpp_find_method(g_cls_keyboard, "get_leftArrowKey", 0);
    g_mi_kb_right      = s2cp_il2cpp_find_method(g_cls_keyboard, "get_rightArrowKey", 0);
    g_mi_kb_enter      = s2cp_il2cpp_find_method(g_cls_keyboard, "get_enterKey", 0);
    g_mi_kb_num_enter  = s2cp_il2cpp_find_method(g_cls_keyboard, "get_numpadEnterKey", 0);
    g_mi_kb_tab        = s2cp_il2cpp_find_method(g_cls_keyboard, "get_tabKey", 0);
    g_mi_kb_backspace  = s2cp_il2cpp_find_method(g_cls_keyboard, "get_backspaceKey", 0);
    g_mi_kb_shift      = s2cp_il2cpp_find_method(g_cls_keyboard, "get_shiftKey", 0);
    g_mi_kb_lshift     = s2cp_il2cpp_find_method(g_cls_keyboard, "get_leftShiftKey", 0);
    g_mi_kb_rshift     = s2cp_il2cpp_find_method(g_cls_keyboard, "get_rightShiftKey", 0);
    g_mi_kb_period     = s2cp_il2cpp_find_method(g_cls_keyboard, "get_periodKey", 0);
    g_mi_kb_num_period = s2cp_il2cpp_find_method(g_cls_keyboard, "get_numpadPeriodKey", 0);
    g_mi_kb_minus      = s2cp_il2cpp_find_method(g_cls_keyboard, "get_minusKey", 0);
    g_mi_kb_num_minus  = s2cp_il2cpp_find_method(g_cls_keyboard, "get_numpadMinusKey", 0);

    for (int d = 0; d < 10; ++d) {
        char nm1[24], nm2[24];
        snprintf(nm1, sizeof(nm1), "get_digit%dKey", d);
        snprintf(nm2, sizeof(nm2), "get_numpad%dKey", d);
        g_mi_kb_digits[d]  = s2cp_il2cpp_find_method(g_cls_keyboard, nm1, 0);
        g_mi_kb_numpads[d] = s2cp_il2cpp_find_method(g_cls_keyboard, nm2, 0);
    }

    g_mi_tmp_set_text      = find_method_hier(g_cls_tmp_ugui, "set_text", 1);
    g_mi_tmp_set_font      = find_method_hier(g_cls_tmp_ugui, "set_font", 1);
    g_mi_tmp_set_size      = find_method_hier(g_cls_tmp_ugui, "set_fontSize", 1);
    g_mi_tmp_set_color     = find_method_hier(g_cls_tmp_ugui, "set_color", 1);
    g_mi_tmp_set_align     = find_method_hier(g_cls_tmp_ugui, "set_alignment", 1);
    g_mi_tmp_set_wrap      = find_method_hier(g_cls_tmp_ugui, "set_enableWordWrapping", 1);
    g_mi_tmp_set_wrap_mode = find_method_hier(g_cls_tmp_ugui, "set_textWrappingMode", 1);
    g_mi_tmp_set_overflow  = find_method_hier(g_cls_tmp_ugui, "set_overflowMode", 1);
    g_mi_tmp_set_style     = find_method_hier(g_cls_tmp_ugui, "set_fontStyle", 1);
    g_mi_tmp_set_raycast   = find_method_hier(g_cls_tmp_ugui, "set_raycastTarget", 1);
    g_mi_tmp_set_rich      = find_method_hier(g_cls_tmp_ugui, "set_richText", 1);
    g_mi_tmp_force_update  = find_method_hier(g_cls_tmp_ugui, "ForceMeshUpdate", 2);
    g_mi_tmps_get_default  = s2cp_il2cpp_find_method(g_cls_tmp_settings, "get_defaultFontAsset", 0);

    g_mi_font_has_char1 = s2cp_il2cpp_find_method_by_param_type(g_cls_tmp_font, "HasCharacter", 1, 0, "Char");
    if (g_mi_font_has_char1) {
        g_font_has_char1_is_char = true;
    } else {
        g_mi_font_has_char1 = s2cp_il2cpp_find_method_by_param_type(g_cls_tmp_font, "HasCharacter", 1, 0, "Int32");
        if (!g_mi_font_has_char1) {
            g_mi_font_has_char1 = s2cp_il2cpp_find_method_by_param_type(g_cls_tmp_font, "HasCharacter", 1, 0, "UInt32");
        }
        g_font_has_char1_is_char = false;
    }
    g_mi_font_has_char3 = s2cp_il2cpp_find_method_by_param_type(g_cls_tmp_font, "HasCharacter", 3, 0, "Char");

    g_mi_pause_get_inst      = s2cp_il2cpp_find_method(g_cls_pause_ctrl, "get_Instance", 0);
    g_mi_pause_is_open       = s2cp_il2cpp_find_method(g_cls_pause_ctrl, "IsPauseMenuOpen", 0);
    g_mi_pause_is_any_menu   = s2cp_il2cpp_find_method(g_cls_pause_ctrl, "get_IsAnyMenuActive", 0);
    g_mi_fw_get_campaign     = s2cp_il2cpp_find_method(g_cls_fw_env, "get_Campaign", 0);
    g_mi_camp_is_mainmenu    = s2cp_il2cpp_find_method(g_cls_campaign, "get_IsMainMenuCampaign", 0);
    g_mi_em_get_inst         = s2cp_il2cpp_find_method(g_cls_entity_mgr, "get_Instance", 0);
    g_mi_em_get_local_player = s2cp_il2cpp_find_method(g_cls_entity_mgr, "GetLocalPlayer", 0);
    g_mi_ent_get_ctrl        = s2cp_il2cpp_find_method(g_cls_game_entity, "get_EntityController", 0);
    g_mi_bpc_reg_chat        = find_method_hier(g_cls_base_player_ctrl, "RegisterChatSource", 1);
    g_mi_bpc_unreg_chat      = find_method_hier(g_cls_base_player_ctrl, "UnregisterChatSource", 1);
    g_mi_bpc_reset_input     = find_method_hier(g_cls_base_player_ctrl, "ResetInput", 0);
    g_mi_bpc_is_enabled      = find_method_hier(g_cls_base_player_ctrl, "get_IsEnabled", 0);
    g_mi_im_get_inst         = s2cp_il2cpp_find_method(g_cls_iface_mgr, "get_Instance", 0);
    g_mi_im_get_theme        = s2cp_il2cpp_find_method(g_cls_iface_mgr, "get_currentTheme", 0);
    g_mi_im_get_color        = s2cp_il2cpp_find_method(g_cls_iface_mgr, "GetColorForPaletteStyle", 1);

    int hooks_ok = 0;
    if (g_cls_evtsys) {
        hooks_ok += install_ui_hook(&g_hk_evtsys_update, "EventSystem.Update",
                                    s2cp_il2cpp_find_method(g_cls_evtsys, "Update", 0),
                                    hk_evtsys_update, (void **)&orig_evtsys_update) ? 1 : 0;
    }
    if (g_cls_pause_ctrl) {
        hooks_ok += install_ui_hook(&g_hk_pause_toggle, "PauseMenuController.ToggleMenuFromInput",
                                    s2cp_il2cpp_find_method(g_cls_pause_ctrl, "ToggleMenuFromInput", 3),
                                    hk_pause_toggle_menu, (void **)&orig_pause_toggle) ? 1 : 0;
    }
    if (g_cls_pause_menu) {
        hooks_ok += install_ui_hook(&g_hk_pause_open, "PauseMenu.OpenFromInput",
                                    s2cp_il2cpp_find_method(g_cls_pause_menu, "OpenFromInput", 0),
                                    hk_pause_open_input, (void **)&orig_pause_open) ? 1 : 0;
        hooks_ok += install_ui_hook(&g_hk_pause_close, "PauseMenu.CloseFromInput",
                                    s2cp_il2cpp_find_method(g_cls_pause_menu, "CloseFromInput", 0),
                                    hk_pause_close_input, (void **)&orig_pause_close) ? 1 : 0;
    }
    if (g_cls_ingame_menu_base) {
        hooks_ok += install_ui_hook(&g_hk_ingame_menu_close, "IngameMenuControllerBase.CloseFromInput",
                                    s2cp_il2cpp_find_method(g_cls_ingame_menu_base, "CloseFromInput", 0),
                                    hk_ingame_menu_close_input, (void **)&orig_ingame_menu_close) ? 1 : 0;
    }

    g_ui.installed = (hooks_ok > 0);
    s2cp_log(1,
             "ConfigUI initialized (hooks=%d, mouse=%d, ptr=%d, read_val=%d, uimod_lock=%d, nav=%d, bpc=%d/%d, theme_cls=%d, ini=%s)",
             hooks_ok,
             (g_mi_mouse_get_cur && g_mi_mouse_get_left && g_mi_mouse_get_scroll) ? 1 : 0,
             (g_mi_ptr_get_cur && g_mi_ptr_get_pos && g_mi_ptr_get_press) ? 1 : 0,
             g_mi_ctrl_read_val_obj ? 1 : 0,
             (g_mi_uimod_get_lock_beh && g_mi_uimod_set_lock_beh) ? 1 : 0,
             (g_mi_evtsys_get_nav && g_mi_evtsys_set_nav) ? 1 : 0,
             g_mi_bpc_reg_chat ? 1 : 0,
             g_mi_bpc_unreg_chat ? 1 : 0,
             (g_cls_iface_mgr && g_mi_im_get_inst && g_mi_im_get_theme && g_mi_im_get_color) ? 1 : 0,
             g_ui.ini_path);
    return g_ui.installed;
}

void s2cp_config_ui_shutdown(void) {
    g_ui.installed = false;
    g_ui.built = false;

    s2cp_hook_remove(&g_hk_evtsys_update);
    s2cp_hook_remove(&g_hk_pause_toggle);
    s2cp_hook_remove(&g_hk_pause_open);
    s2cp_hook_remove(&g_hk_pause_close);
    s2cp_hook_remove(&g_hk_ingame_menu_close);

    bool il2cpp_alive = g_il2cpp.ready && (GetModuleHandleW(L"GameAssembly.dll") != NULL);
    if (il2cpp_alive) {
        if (g_ui.open) {
            close_modal();
        }
        if (g_ui.cyrillic_font_gc != 0u) {
            safe_gchandle_free(g_ui.cyrillic_font_gc);
        }
        if (g_ui.theme_spr_bg_gc != 0u) {
            safe_gchandle_free(g_ui.theme_spr_bg_gc);
        }
        if (g_ui.theme_spr_int_gc != 0u) {
            safe_gchandle_free(g_ui.theme_spr_int_gc);
        }
        if (g_ui.theme_font_gc != 0u) {
            safe_gchandle_free(g_ui.theme_font_gc);
        }
        (void)unregister_all_chat_sources();
        restore_cursor_lock_behavior();
        restore_nav_events();
        release_all_gc();
    }

    g_ui.open = false;
    g_ui.cyrillic_font_gc = 0u;
    g_ui.cyrillic_font = NULL;
    g_ui.theme_spr_bg_gc = 0u;
    g_ui.theme_spr_bg = NULL;
    g_ui.theme_spr_int_gc = 0u;
    g_ui.theme_spr_int = NULL;
    g_ui.theme_font_gc = 0u;
    g_ui.theme_font = NULL;
    g_ui.evtsys_handle = 0u;
    g_ui.ui_mod_handle = 0u;
    g_ui.chat_source_handle = 0u;
    memset(g_ui.registered_chat_handles, 0, sizeof(g_ui.registered_chat_handles));
    memset(g_ui.registered_chat_valid, 0, sizeof(g_ui.registered_chat_valid));
    g_ui.gc_count = 0u;
    g_ui.all_label_count = 0u;
}

bool s2cp_config_ui_is_open(void) {
    return g_ui.open;
}
