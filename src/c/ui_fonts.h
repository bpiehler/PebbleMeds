#pragma once
#include <pebble.h>

// Text scale from the system Text Size setting.
typedef enum {
    UI_SCALE_NORMAL = 0,  // Small / Medium
    UI_SCALE_LARGE,       // Large
    UI_SCALE_XL,          // Extra Large
    UI_SCALE_COUNT
} UiScale;

typedef enum {
    UI_FONT_LIST_HEADER,   // Gothic 14B / 18B / 24B ("Upcoming Doses")
    UI_FONT_ROW_TITLE,     // Gothic 18B / 24B / 36B (list row name)
    UI_FONT_ROW_SUBTITLE,  // Gothic 14 / 18 / 24 (list row details)
    UI_FONT_TITLE,         // Gothic 24B / 28B / 36B (detail name)
    UI_FONT_BODY_BOLD,     // Gothic 18B / 24B / 28B
    UI_FONT_BODY,          // Gothic 18 / 24 / 28
    UI_FONT_ROUND_HEADER,  // Gothic 24B / 24B / 28B (list header on round screens)
    UI_FONT_COUNT
} UiFont;

#ifdef PBL_PLATFORM_APLITE
// Aplite has no Text Size setting, so the Normal fonts are fixed and cost no RAM.
static inline UiScale ui_scale_get(void) { return UI_SCALE_NORMAL; }

static inline GFont ui_font(UiFont font, UiScale scale) {
    switch (font) {
        case UI_FONT_LIST_HEADER:  return fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
        case UI_FONT_ROW_TITLE:    return fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
        case UI_FONT_ROW_SUBTITLE: return fonts_get_system_font(FONT_KEY_GOTHIC_14);
        case UI_FONT_BODY_BOLD:    return fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
        case UI_FONT_BODY:         return fonts_get_system_font(FONT_KEY_GOTHIC_18);
        default:                   return fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
    }
}

static inline int16_t ui_font_line_h(UiFont font, UiScale scale) {
    switch (font) {
        case UI_FONT_LIST_HEADER:
        case UI_FONT_ROW_SUBTITLE: return 18;
        case UI_FONT_ROW_TITLE:
        case UI_FONT_BODY_BOLD:
        case UI_FONT_BODY:         return 22;
        default:                   return 30;
    }
}
#else
UiScale ui_scale_get(void);
GFont   ui_font(UiFont font, UiScale scale);
int16_t ui_font_line_h(UiFont font, UiScale scale);  // box height for one line
#endif
