#include "dose_list_window.h"
#include "detail_window.h"
#include "med_list.h"
#include "appmessage.h"
#include "ui_fonts.h"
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
#ifdef PBL_PLATFORM_APLITE
#define s_scale UI_SCALE_NORMAL
#else
static UiScale    s_scale;
#endif

// Row layout: title line, then subtitle line overlapping 2px of its padding.
#define ROW_TOP 2
static int16_t row_title_h(void) { return ui_font_line_h(UI_FONT_ROW_TITLE, s_scale); }
static int16_t row_sub_y(void)   { return ROW_TOP + row_title_h() - 2; }
static int16_t row_sub_h(void)   { return ui_font_line_h(UI_FONT_ROW_SUBTITLE, s_scale); }

// ---------------------------------------------------------------------------
// MenuLayer callbacks
// ---------------------------------------------------------------------------

static uint16_t get_num_sections(MenuLayer *layer, void *ctx) {
    return 1;
}

static int16_t get_header_height(MenuLayer *layer, uint16_t section, void *ctx) {
#ifdef PBL_ROUND
    return ui_font_line_h(UI_FONT_ROUND_HEADER, s_scale) + 4;
#else
    if (s_scale == UI_SCALE_NORMAL) return MENU_CELL_BASIC_HEADER_HEIGHT;
    return ui_font_line_h(UI_FONT_LIST_HEADER, s_scale);
#endif
}

static void draw_header(GContext *ctx, const Layer *cell_layer, uint16_t section, void *ctx_data) {
    GRect bounds = layer_get_bounds(cell_layer);
#ifdef PBL_ROUND
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, "Upcoming Doses", ui_font(UI_FONT_ROUND_HEADER, s_scale),
                       GRect(0, 0, bounds.size.w, bounds.size.h), GTextOverflowModeFill, GTextAlignmentCenter, NULL);
#else
    if (s_scale == UI_SCALE_NORMAL) {
        menu_cell_basic_header_draw(ctx, cell_layer, "Upcoming Doses");
        return;
    }
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, "Upcoming Doses", ui_font(UI_FONT_LIST_HEADER, s_scale),
                       GRect(4, -2, bounds.size.w - 8, bounds.size.h + 2), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
#endif
}

static uint16_t get_num_rows(MenuLayer *layer, uint16_t section, void *ctx) {
    return (s_row_count > 0) ? s_row_count : 1;
}

static int16_t get_cell_height(MenuLayer *layer, MenuIndex *index, void *ctx) {
    return row_sub_y() + row_sub_h() + 4;  // 44 at normal scale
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

    // At larger sizes the name gets the whole title line and the time moves down.
    bool time_below = s_scale != UI_SCALE_NORMAL && !settings->privacyMode;
    char title[64];
    if (settings->privacyMode) {
        snprintf(title, sizeof(title), "%s  Due", time_str);
    } else if (time_below) {
        snprintf(title, sizeof(title), "%s", med->name);
    } else {
        snprintf(title, sizeof(title), "%s  %s", time_str, med->name);
    }

    char who[56];
    if (!settings->privacyMode && med->dose[0] != '\0') {
        snprintf(who, sizeof(who), "%s \xc2\xb7 %s", med->taker, med->dose);
    } else {
        snprintf(who, sizeof(who), "%s", med->taker);
    }
    char subtitle[80];
    if (time_below) {
        snprintf(subtitle, sizeof(subtitle), "%s \xc2\xb7 %s", time_str, who);
    } else {
        snprintf(subtitle, sizeof(subtitle), "%s", who);
    }

    graphics_context_set_text_color(ctx, highlighted ? GColorWhite : GColorBlack);
    graphics_draw_text(ctx, title, ui_font(UI_FONT_ROW_TITLE, s_scale),
                       GRect(text_x, ROW_TOP, text_w, row_title_h() - 2), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    graphics_draw_text(ctx, subtitle, ui_font(UI_FONT_ROW_SUBTITLE, s_scale),
                       GRect(text_x, row_sub_y(), text_w, row_sub_h() - 2), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

static void select_click(MenuLayer *layer, MenuIndex *index, void *ctx) {
    if (s_row_count == 0) return;
    detail_window_push(s_rows[index->row].med_index, s_rows[index->row].dose_time, DETAIL_MODE_BROWSE);
}

// ---------------------------------------------------------------------------
// Window lifecycle
// ---------------------------------------------------------------------------

static void window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(root);
#ifndef PBL_PLATFORM_APLITE
    s_scale = ui_scale_get();
#endif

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
    // Room for 3 lines: the message can wrap at larger sizes.
    int16_t empty_h = ui_font_line_h(UI_FONT_BODY_BOLD, s_scale) * 3 + 4;
    s_empty_layer = text_layer_create(GRect(0, bounds.size.h / 2 - empty_h / 2, bounds.size.w, empty_h));
    text_layer_set_text(s_empty_layer, "No meds scheduled.\nUse the phone app!");
    text_layer_set_font(s_empty_layer, ui_font(UI_FONT_BODY_BOLD, s_scale));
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
