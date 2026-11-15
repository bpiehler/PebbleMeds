#include "dose_list_window.h"
#include "dose_action.h"
#include "confirm_dialog.h"
#include "detail_window.h"
#include "dose_log.h"
#include "time_fmt.h"
#include "med_list.h"
#include "appmessage.h"
#include <pebble.h>

// ---------------------------------------------------------------------------
// Dose row: one entry in the sorted list
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t med_index;
    time_t  dose_time;
} DoseRow;

static DoseRow  s_rows[MED_MAX];
static uint8_t  s_row_count = 0;

// ---------------------------------------------------------------------------
// Build and sort the dose row list
// ---------------------------------------------------------------------------

// skip_med_index / skip_after: when non-zero, the search base for that med is
// advanced to MAX(now, skip_after + 1) so a just-taken/skipped future dose
// rolls forward to the next occurrence rather than re-appearing in the list.
static void build_rows(uint8_t skip_med_index, time_t skip_after) {
    s_row_count = 0;
    time_t now = time(NULL);
    uint8_t count = med_list_count();

    for (uint8_t i = 0; i < count; i++) {
        MedEntry *med = med_list_get(i);
        if (!med) continue;
        time_t base = now;
        if (skip_after > 0 && i == skip_med_index && skip_after >= now) {
            base = skip_after + 1;
        }
        s_rows[s_row_count].med_index = i;
        s_rows[s_row_count].dose_time = med_list_next_dose_time(med, base);
        s_row_count++;
    }

    // Insertion sort by dose_time (at most 16 elements)
    for (uint8_t i = 1; i < s_row_count; i++) {
        DoseRow key = s_rows[i];
        int j = (int)i - 1;
        while (j >= 0 && s_rows[j].dose_time > key.dose_time) {
            s_rows[j + 1] = s_rows[j];
            j--;
        }
        s_rows[j + 1] = key;
    }
}

// ---------------------------------------------------------------------------
// Time formatting
// ---------------------------------------------------------------------------

static void format_dose_time(time_t ts, char *buf, size_t buflen) {
    time_t now = time(NULL);
    struct tm t_now = *localtime(&now);
    struct tm t     = *localtime(&ts);

    bool is_today = (t.tm_yday == t_now.tm_yday && t.tm_year == t_now.tm_year);

    if (clock_is_24h_style()) {
        if (is_today) {
            snprintf(buf, buflen, "%02d:%02d", t.tm_hour, t.tm_min);
        } else {
            snprintf(buf, buflen, "Tmrw %02d:%02d", t.tm_hour, t.tm_min);
        }
    } else {
        int h = t.tm_hour % 12;
        if (h == 0) h = 12;
        const char *ampm = (t.tm_hour >= 12) ? "p" : "a";
        if (is_today) {
            snprintf(buf, buflen, "%d:%02d%s", h, t.tm_min, ampm);
        } else {
            snprintf(buf, buflen, "Tmrw %d:%02d%s", h, t.tm_min, ampm);
        }
    }
}

// ---------------------------------------------------------------------------
// MenuLayer window state
// ---------------------------------------------------------------------------

static Window    *s_window;
static MenuLayer *s_menu_layer;
static TextLayer *s_empty_layer;

// ---------------------------------------------------------------------------
// MenuLayer callbacks
// ---------------------------------------------------------------------------

static uint16_t get_num_sections(MenuLayer *layer, void *ctx) {
    return 1;
}

static int16_t get_header_height(MenuLayer *layer, uint16_t section, void *ctx) {
#ifdef PBL_ROUND
    return 34;
#else
    return MENU_CELL_BASIC_HEADER_HEIGHT;
#endif
}

static void draw_header(GContext *ctx, const Layer *cell_layer, uint16_t section, void *ctx_data) {
#ifdef PBL_ROUND
    GRect bounds = layer_get_bounds(cell_layer);
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, "Upcoming Doses", fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                       GRect(0, 0, bounds.size.w, 34), GTextOverflowModeFill, GTextAlignmentCenter, NULL);
#else
    menu_cell_basic_header_draw(ctx, cell_layer, "Upcoming Doses");
#endif
}

static uint16_t get_num_rows(MenuLayer *layer, uint16_t section, void *ctx) {
    return (s_row_count > 0) ? s_row_count : 1;
}

static int16_t get_cell_height(MenuLayer *layer, MenuIndex *index, void *ctx) {
    return 44;
}

static void draw_pill_mini(GContext *ctx, GRect bounds, PillShape shape, GColor color, bool highlighted) {
    GPoint center = grect_center_point(&bounds);
    int r = 8; // Small radius for menu icon

#ifdef PBL_COLOR
    graphics_context_set_fill_color(ctx, color);
    graphics_context_set_stroke_color(ctx, GColorBlack);
#else
    GColor c = highlighted ? GColorWhite : GColorBlack;
    graphics_context_set_fill_color(ctx, c);
    graphics_context_set_stroke_color(ctx, c);
#endif
    graphics_context_set_stroke_width(ctx, 1);

    switch (shape) {
        case SHAPE_ROUND:
            graphics_fill_circle(ctx, center, r);
            graphics_draw_circle(ctx, center, r);
            break;
        case SHAPE_OVAL: {
            GRect rect = GRect(center.x - 6, center.y - 8, 12, 16);
            graphics_fill_rect(ctx, rect, 6, GCornersAll);
            graphics_draw_round_rect(ctx, rect, 6);
            break;
        }
        case SHAPE_OBLONG: {
            GRect rect = GRect(center.x - 8, center.y - 5, 16, 10);
            graphics_fill_rect(ctx, rect, 5, GCornersAll);
            graphics_draw_round_rect(ctx, rect, 5);
            break;
        }
        case SHAPE_SHIELD: {
            // Simple diamond/shield for mini view
            GPathInfo path_info = {
                .num_points = 4,
                .points = (GPoint[]){{0, -r}, {r-2, 0}, {0, r}, {-(r-2), 0}}
            };
            GPath *path = gpath_create(&path_info);
            gpath_move_to(path, center);
            gpath_draw_filled(ctx, path);
            gpath_draw_outline(ctx, path);
            gpath_destroy(path);
            break;
        }
        case SHAPE_DROP: {
            // Simple triangle/drop for mini view
            GPathInfo path_info = {
                .num_points = 3,
                .points = (GPoint[]){{0, -r}, {r-2, r}, {-(r-2), r}}
            };
            GPath *path = gpath_create(&path_info);
            gpath_move_to(path, center);
            gpath_draw_filled(ctx, path);
            gpath_draw_outline(ctx, path);
            gpath_destroy(path);
            break;
        }
    }
}

static void draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *index, void *ctx_data) {
    GRect bounds = layer_get_bounds(cell_layer);

    if (s_row_count == 0) {
        menu_cell_basic_draw(ctx, cell_layer, "No Medications", "Set up on phone", NULL);
        return;
    }

    DoseRow  *row = &s_rows[index->row];
    MedEntry *med = med_list_get(row->med_index);
    if (!med) return;

    AppSettings *settings = med_list_get_settings();
    bool highlighted = menu_cell_layer_is_highlighted(cell_layer);

    // Padding optimization for Round screen
    int pill_x = PBL_IF_ROUND_ELSE(18, 6);
    int text_x = pill_x + 26;
    int text_w = bounds.size.w - text_x - PBL_IF_ROUND_ELSE(18, 4);

    // Pill icon area
    GRect pill_bounds = GRect(pill_x, (bounds.size.h - 20) / 2, 20, 20);
    draw_pill_mini(ctx, pill_bounds, med->shape, med->color, highlighted);

    char time_str[16];
    format_dose_time(row->dose_time, time_str, sizeof(time_str));

    char title[64];
    if (settings->privacyMode) {
        snprintf(title, sizeof(title), "%s  Due", time_str);
    } else {
        snprintf(title, sizeof(title), "%s  %s", time_str, med->name);
    }

    char subtitle[64];
    if (!settings->privacyMode && med->dose[0] != '\0') {
        snprintf(subtitle, sizeof(subtitle), "%s \xc2\xb7 %s", med->taker, med->dose);
    } else {
        snprintf(subtitle, sizeof(subtitle), "%s", med->taker);
    }

    graphics_context_set_text_color(ctx, highlighted ? GColorWhite : GColorBlack);
    graphics_draw_text(ctx, title, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(text_x, 2, text_w, 20), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    graphics_draw_text(ctx, subtitle, fonts_get_system_font(FONT_KEY_GOTHIC_14),
                       GRect(text_x, 22, text_w, 16), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

// ---------------------------------------------------------------------------
// Row actions: Select opens an action menu, as on a system alarm
// ---------------------------------------------------------------------------

static DoseRow s_menu_row;

// Aplite is short on memory, so it has no undo.
#if !defined(PBL_PLATFORM_APLITE)
#define HAS_UNDO 1
#define ROW_UNDO 3  // action data for the undo item, after the DoseAction values
#define UNDO_WINDOW_SECS (24 * 3600)
static DoseLogEntry s_undo_mark;
static char         s_undo_label[40];
#endif

#ifdef HAS_UNDO
static bool s_reask;
#endif

static void row_action_performed(ActionMenu *menu, const ActionMenuItem *item, void *ctx) {
    uintptr_t choice = (uintptr_t)action_menu_item_get_action_data(item);
#ifdef HAS_UNDO
    if (choice == ROW_UNDO) {
        dose_action_clear(s_undo_mark.med_index, (time_t)s_undo_mark.ts, s_undo_mark.action);
        dose_list_window_refresh();
        // A dose already due is asked again once the menu has closed.
        s_reask = (time_t)s_undo_mark.ts <= time(NULL);
        if (!s_reask) action_menu_set_result_window(menu, confirm_dialog_create("Undone"));
        return;
    }
#endif
    DoseAction action = (DoseAction)choice;
    dose_action_mark(s_menu_row.med_index, s_menu_row.dose_time, action);
    dose_list_window_refresh_after(s_menu_row.med_index, s_menu_row.dose_time);
    // The menu closes straight into the dialog, as the Alarms app does.
    action_menu_set_result_window(menu, confirm_dialog_create(action == DOSE_TAKEN ? "Taken" : "Skipped"));
}

static void row_menu_did_close(ActionMenu *menu, const ActionMenuItem *performed, void *ctx) {
    action_menu_hierarchy_destroy(action_menu_get_root_level(menu), NULL, NULL);
#ifdef HAS_UNDO
    if (s_reask) {
        s_reask = false;
        detail_window_push(s_undo_mark.med_index, (time_t)s_undo_mark.ts);
    }
#endif
}

static void select_click(MenuLayer *layer, MenuIndex *index, void *ctx) {
    if (s_row_count == 0) return;
    s_menu_row = s_rows[index->row];

#ifdef HAS_UNDO
    ActionMenuLevel *root = action_menu_level_create(3);
#else
    ActionMenuLevel *root = action_menu_level_create(2);
#endif
    action_menu_level_add_action(root, "Taken", row_action_performed, (void *)(uintptr_t)DOSE_TAKEN);
    action_menu_level_add_action(root, "Skip", row_action_performed, (void *)(uintptr_t)DOSE_SKIPPED);

#ifdef HAS_UNDO
    // Offer to undo this med's latest mark from the last day, e.g. "Undo Taken 8:00 AM".
    uint32_t since = (uint32_t)(time(NULL) - UNDO_WINDOW_SECS);
    if (dose_log_last_mark(s_menu_row.med_index, since, &s_undo_mark)) {
        char when[24];
        time_fmt_day_clock((time_t)s_undo_mark.ts, when, sizeof(when));
        snprintf(s_undo_label, sizeof(s_undo_label), "Undo %s %s",
                 s_undo_mark.action == DOSE_TAKEN ? "Taken" : "Skipped", when);
        action_menu_level_add_action(root, s_undo_label, row_action_performed, (void *)(uintptr_t)ROW_UNDO);
    }
#endif
    ActionMenuConfig config = {
        .root_level = root,
        .colors = {
            .background = PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorBlack),
            .foreground = GColorWhite,
        },
        .align     = ActionMenuAlignCenter,
        .did_close = row_menu_did_close,
    };
    action_menu_open(&config);
}

// ---------------------------------------------------------------------------
// Window lifecycle
// ---------------------------------------------------------------------------

static void window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(root);

    s_menu_layer = menu_layer_create(bounds);
    menu_layer_set_callbacks(s_menu_layer, NULL, (MenuLayerCallbacks){
        .get_num_sections = get_num_sections,
        .get_header_height = get_header_height,
        .draw_header      = draw_header,
        .get_num_rows     = get_num_rows,
        .get_cell_height  = get_cell_height,
        .draw_row         = draw_row,
        .select_click     = select_click,
    });
    menu_layer_set_click_config_onto_window(s_menu_layer, window);

#ifdef PBL_COLOR
    menu_layer_set_normal_colors(s_menu_layer,    GColorWhite,      GColorBlack);
    menu_layer_set_highlight_colors(s_menu_layer, GColorCobaltBlue, GColorWhite);
#endif

    build_rows(0xFF, 0);
    layer_add_child(root, menu_layer_get_layer(s_menu_layer));

    // Empty state
    s_empty_layer = text_layer_create(GRect(0, bounds.size.h / 2 - 30, bounds.size.w, 60));
    text_layer_set_text(s_empty_layer, "No meds scheduled.\nUse the phone app!");
    text_layer_set_font(s_empty_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
    text_layer_set_text_alignment(s_empty_layer, GTextAlignmentCenter);
    layer_add_child(root, text_layer_get_layer(s_empty_layer));

    if (s_row_count > 0) {
        layer_set_hidden(text_layer_get_layer(s_empty_layer), true);
    } else {
        layer_set_hidden(menu_layer_get_layer(s_menu_layer), true);
    }
}

static void window_unload(Window *window) {
    menu_layer_destroy(s_menu_layer);
    s_menu_layer = NULL;
    text_layer_destroy(s_empty_layer);
    s_empty_layer = NULL;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void dose_list_window_push(void) {
    if (!s_window) {
        s_window = window_create();
        window_set_window_handlers(s_window, (WindowHandlers){
            .load   = window_load,
            .unload = window_unload,
        });
    }
    window_stack_push(s_window, true);
}

static void apply_refresh(uint8_t skip_med_index, time_t skip_after) {
    build_rows(skip_med_index, skip_after);
    if (s_menu_layer) {
        menu_layer_reload_data(s_menu_layer);
        if (s_empty_layer) {
            bool empty = (s_row_count == 0);
            layer_set_hidden(menu_layer_get_layer(s_menu_layer), empty);
            layer_set_hidden(text_layer_get_layer(s_empty_layer), !empty);
        }
    }
}

void dose_list_window_refresh(void) {
    apply_refresh(0xFF, 0);
}

void dose_list_window_refresh_after(uint8_t med_index, time_t dose_time) {
    apply_refresh(med_index, dose_time);
}
