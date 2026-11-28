#include "glance.h"
#include "med_list.h"
#include <pebble.h>

// Aplite has no app glances.
#if !defined(PBL_PLATFORM_APLITE)

#define GLANCE_SLICES 8

// Earliest dose after `after` across all meds; 0 if none. Counts the meds due then.
static time_t next_dose(time_t after, uint8_t *med_out, uint8_t *count_out) {
    time_t best = 0;
    *count_out = 0;
    for (uint8_t i = 0; i < med_list_count(); i++) {
        MedEntry *med = med_list_get(i);
        if (!med) continue;
        time_t t = med_list_next_dose_time(med, after);
        if (t <= after) continue;
        if (best == 0 || t < best) {
            best = t;
            *med_out = i;
            *count_out = 1;
        } else if (t == best) {
            (*count_out)++;
        }
    }
    return best;
}

// "8:00 AM Multivitamin", "8:00 AM Aspirin +1", or with the day: "Sat, 8:00 AM Multivitamin".
static void format_slice(time_t ts, uint8_t med_index, uint8_t count, bool with_day,
                         char *buf, size_t len) {
    struct tm t = *localtime(&ts);
    char clock[12];
    strftime(clock, sizeof(clock), clock_is_24h_style() ? "%H:%M" : "%l:%M %p", &t);
    const char *c = (clock[0] == ' ') ? clock + 1 : clock;

    char day[8] = "";
    if (with_day) strftime(day, sizeof(day), "%a, ", &t);

    MedEntry *med = med_list_get(med_index);
    if (med_list_get_settings()->privacyMode || !med) {
        if (count > 1) snprintf(buf, len, "%s%s %d doses", day, c, count);
        else           snprintf(buf, len, "%s%s", day, c);
        return;
    }
    snprintf(buf, len, "%s%s ", day, c);
    // The text is a template string, so escape opening braces and backslashes in the name.
    char more[6] = "";
    if (count > 1) snprintf(more, sizeof(more), " +%d", count - 1);
    size_t n = strlen(buf);
    size_t room = len - strlen(more);
    for (const char *s = med->name; *s && n + 2 < room; s++) {
        if (*s == '{' || *s == '\\') buf[n++] = '\\';
        buf[n++] = *s;
    }
    snprintf(buf + n, len - n, "%s", more);
}

static bool add_slice(AppGlanceReloadSession *session, const char *text, time_t expires) {
    AppGlanceSlice slice = {
        .layout = {
            .icon = APP_GLANCE_SLICE_DEFAULT_ICON,
            .subtitle_template_string = text,
        },
        .expiration_time = expires,
    };
    return app_glance_add_slice(session, slice) == APP_GLANCE_RESULT_SUCCESS;
}

static void reload_cb(AppGlanceReloadSession *session, size_t limit, void *ctx) {
    // Each slice expires at its dose time, so the glance moves on while the app is closed.
    time_t after = time(NULL);
    size_t count = (limit < GLANCE_SLICES) ? limit : GLANCE_SLICES;
    char text[64];
    for (size_t i = 0; i < count; i++) {
        uint8_t med_index = 0, due = 0;
        time_t ts = next_dose(after, &med_index, &due);
        if (ts == 0) break;
        // A dose on a later day shows its day until that day starts.
        struct tm t = *localtime(&ts);
        t.tm_hour = t.tm_min = t.tm_sec = 0;
        time_t day_start = mktime(&t);
        if (day_start > after) {
            format_slice(ts, med_index, due, true, text, sizeof(text));
            if (!add_slice(session, text, day_start) || ++i >= count) break;
        }
        format_slice(ts, med_index, due, false, text, sizeof(text));
        if (!add_slice(session, text, ts)) break;
        after = ts;
    }
}

void glance_update(void) {
    app_glance_reload(reload_cb, NULL);
}

#else

void glance_update(void) {}

#endif
