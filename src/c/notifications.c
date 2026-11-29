#include "notifications.h"
#include "med_list.h"
#include "detail_window.h"
#include "dose_list_window.h"
#include <pebble.h>

#define WAKEUP_COOKIE_DOSE      0
#define WAKEUP_COOKIE_SNOOZE    1
#define WAKEUP_COOKIE_HEARTBEAT 2
#define DUE_WINDOW_SECS         300   // 5-minute grouping window for regular dose wakeups
#define HEARTBEAT_INTERVAL_SECS (6 * 3600)  // safety-net recovery window
// Keys 18, 20 and 21 held the single snooze of older versions.
#define PERSIST_KEY_OLD_SNOOZE      18
#define PERSIST_KEY_OLD_SNOOZE_MED  20
#define PERSIST_KEY_OLD_SNOOZE_DOSE 21
#define PERSIST_KEY_SNOOZES         22
// A snooze this far past, such as one missed while the watch was off for days, is dropped.
#define SNOOZE_STALE_SECS           (12 * 3600)

// ---------------------------------------------------------------------------
// Vibration helper
// ---------------------------------------------------------------------------

static void fire_vibe(uint8_t vibe_pattern) {
    switch (vibe_pattern) {
        case MED_VIBE_LONG:   vibes_long_pulse();   break;
        case MED_VIBE_DOUBLE: vibes_double_pulse(); break;
        default:          vibes_short_pulse();  break;
    }
}

void notifications_alert(uint8_t med_index) {
    MedEntry *med = med_list_get(med_index);
    light_enable_interaction();
    fire_vibe(med ? med->vibePattern : MED_VIBE_SHORT);
}

// ---------------------------------------------------------------------------
// Snoozed doses: one entry per dose, each with the time it comes back
// ---------------------------------------------------------------------------

typedef struct __attribute__((packed)) {
    uint32_t until;
    uint32_t dose_ts;
    uint8_t  med_index;
} Snooze;

static uint8_t snoozes_read(Snooze *out) {
    uint8_t count = 0;
    int size = persist_get_size(PERSIST_KEY_SNOOZES);
    if (size > 0) {
        persist_read_data(PERSIST_KEY_SNOOZES, out, MED_MAX * sizeof(Snooze));
        count = (uint8_t)(size / (int)sizeof(Snooze));
    } else if (persist_read_int(PERSIST_KEY_OLD_SNOOZE) > 0) {
        // Snooze saved by an older version
        out[0] = (Snooze){
            .until     = (uint32_t)persist_read_int(PERSIST_KEY_OLD_SNOOZE),
            .dose_ts   = (uint32_t)persist_read_int(PERSIST_KEY_OLD_SNOOZE_DOSE),
            .med_index = (uint8_t)persist_read_int(PERSIST_KEY_OLD_SNOOZE_MED),
        };
        count = 1;
    }
    uint32_t oldest = (uint32_t)(time(NULL) - SNOOZE_STALE_SECS);
    uint8_t kept = 0;
    for (uint8_t i = 0; i < count; i++) {
        if (out[i].until >= oldest) out[kept++] = out[i];
    }
    return kept;
}

static void snoozes_write(const Snooze *list, uint8_t count) {
    if (count > 0) {
        persist_write_data(PERSIST_KEY_SNOOZES, list, count * sizeof(Snooze));
    } else {
        persist_delete(PERSIST_KEY_SNOOZES);
    }
    if (persist_exists(PERSIST_KEY_OLD_SNOOZE)) {
        persist_delete(PERSIST_KEY_OLD_SNOOZE);
        persist_delete(PERSIST_KEY_OLD_SNOOZE_MED);
        persist_delete(PERSIST_KEY_OLD_SNOOZE_DOSE);
    }
}

// Earliest snooze time, or 0 if no dose is snoozed.
static time_t snoozes_earliest(void) {
    Snooze list[MED_MAX];
    uint8_t count = snoozes_read(list);
    time_t earliest = 0;
    for (uint8_t i = 0; i < count; i++) {
        if (earliest == 0 || (time_t)list[i].until < earliest) earliest = (time_t)list[i].until;
    }
    return earliest;
}

// ---------------------------------------------------------------------------
// Dose event collection for wakeup scheduling
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t med_index;
    time_t  dose_ts;
} DoseEvent;

// NOTE: collect_dose_events() and notifications_schedule_wakeups() have a
// pure-JS counterpart in src/pkjs/wakeups.js (collectDoseEvents / planWakeups).
// Keep the two in sync — any change to slot-filling or snooze-reservation
// logic here must be reflected there, and tests/wakeups.test.js updated.
static uint8_t collect_dose_events(time_t now, DoseEvent *out, uint8_t max_out) {
    uint8_t count     = 0;
    uint8_t med_count = med_list_count();
    time_t  horizon   = now + 7 * 24 * 3600;

    for (uint8_t i = 0; i < med_count && count < max_out; i++) {
        MedEntry *med = med_list_get(i);
        if (!med) continue;

        time_t t = med_list_next_dose_time(med, now);
        for (int occ = 0; occ < 4 && t > 0 && t <= horizon && count < max_out; occ++) {
            out[count].med_index = i;
            out[count].dose_ts   = t;
            count++;
            // Advance to next occurrence of this med
            if (med->scheduleType == SCHEDULE_INTERVAL) {
                t += (time_t)med->intervalHours * 3600;
            } else {
                // FIXED and WEEKLY both advance by re-calling next_dose_time
                t = med_list_next_dose_time(med, t);
            }
        }
    }

    // Insertion sort by dose_ts
    for (uint8_t i = 1; i < count; i++) {
        DoseEvent key = out[i];
        int j = (int)i - 1;
        while (j >= 0 && out[j].dose_ts > key.dose_ts) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }

    return count;
}

// ---------------------------------------------------------------------------
// Public: schedule next <=8 wakeups
// ---------------------------------------------------------------------------

void notifications_schedule_wakeups(void) {
    wakeup_cancel_all();

    if (med_list_count() == 0) return;

    time_t now = time(NULL);

    // Check for a pending snooze before filling dose slots so we can reserve
    // a wakeup slot for it.  Without this, a full dose schedule would silently
    // drop the snooze when another med fires mid-snooze.
    // One additional slot is always reserved for the heartbeat safety net.
    // Wake for the earliest snooze; one already past wakes in a minute.
    time_t snooze_t   = snoozes_earliest();
    bool   has_snooze = (snooze_t > 0);
    if (has_snooze && snooze_t < now + 60) snooze_t = now + 60;
    uint8_t max_dose  = has_snooze ? 6 : 7;  // 8 total - 1 heartbeat - (1 snooze?)

    DoseEvent events[32];
    uint8_t   count = collect_dose_events(now, events, 32);

    uint8_t scheduled = 0;
    time_t  last_t    = 0;

    for (uint8_t i = 0; i < count && scheduled < max_dose; i++) {
        if (events[i].dose_ts == last_t) continue;  // deduplicate same-second slots
        WakeupId id = wakeup_schedule(events[i].dose_ts, WAKEUP_COOKIE_DOSE, false);
        if (id >= 0) {
            last_t = events[i].dose_ts;
            scheduled++;
        }
        // id < 0: E_RANGE (< 60s away) or E_OUT_OF_RESOURCES — skip this slot
    }

    if (has_snooze) {
        wakeup_schedule(snooze_t, WAKEUP_COOKIE_SNOOZE, false);
    }

    wakeup_schedule(now + HEARTBEAT_INTERVAL_SECS, WAKEUP_COOKIE_HEARTBEAT, true);
}

// ---------------------------------------------------------------------------
// Public: snooze. Save the dose and when it comes back, then reschedule.
// ---------------------------------------------------------------------------

void notifications_schedule_snoozes(const uint8_t *meds, const time_t *doses, uint8_t n) {
    AppSettings *settings  = med_list_get_settings();
    uint16_t snooze_mins   = (settings->snoozeMins > 0) ? settings->snoozeMins : 15;
    uint32_t until         = (uint32_t)(time(NULL) + (time_t)snooze_mins * 60);
    Snooze list[MED_MAX];
    uint8_t count = snoozes_read(list);
    for (uint8_t k = 0; k < n; k++) {
        // A dose snoozed again, or a later dose of the same med, takes the med's entry.
        uint8_t slot = count;
        for (uint8_t i = 0; i < count; i++) {
            if (list[i].med_index == meds[k]) { slot = i; break; }
        }
        if (slot == MED_MAX) slot = 0;
        list[slot] = (Snooze){ .until = until, .dose_ts = (uint32_t)doses[k], .med_index = meds[k] };
        if (slot == count) count++;
    }
    snoozes_write(list, count);
    notifications_schedule_wakeups();  // includes the snooze slot
}

void notifications_schedule_snooze(uint8_t med_index, time_t dose_time) {
    notifications_schedule_snoozes(&med_index, &dose_time, 1);
}

// Takes every snoozed dose due by `by` out of the saved list, sorted by dose time.
static uint8_t take_due_snoozes(time_t by, uint8_t *meds, time_t *doses, uint8_t max) {
    Snooze list[MED_MAX];
    uint8_t count = snoozes_read(list);
    uint8_t keep = 0, n = 0;
    for (uint8_t i = 0; i < count; i++) {
        if (list[i].until > (uint32_t)by) {
            list[keep++] = list[i];
            continue;
        }
        if (!med_list_get(list[i].med_index) || n >= max) continue;  // med removed
        int j = n++;
        while (j > 0 && doses[j - 1] > (time_t)list[i].dose_ts) {
            meds[j] = meds[j - 1];
            doses[j] = doses[j - 1];
            j--;
        }
        meds[j] = list[i].med_index;
        doses[j] = (time_t)list[i].dose_ts;
    }
    if (keep != count) snoozes_write(list, keep);
    return n;
}

// Shows the first due dose and queues the rest behind it, or adds them all
// to the reminder already on screen.
static void show_due(const uint8_t *meds, const time_t *doses, uint8_t n) {
    notifications_alert(meds[0]);
    if (!detail_window_take_due(meds[0], doses[0])) {
        detail_window_push(meds[0], doses[0], DETAIL_MODE_ALERT);
    }
    for (uint8_t i = 1; i < n; i++) detail_window_take_due(meds[i], doses[i]);
}

// ---------------------------------------------------------------------------
// Public: wakeup launch handler
// ---------------------------------------------------------------------------

void notifications_handle_wakeup(WakeupId id, int32_t cookie) {
    time_t now = time(NULL);

    if (cookie == WAKEUP_COOKIE_HEARTBEAT) {
        notifications_schedule_wakeups();
        return;
    }

    // Due doses and due snoozes, each list sorted by dose time.
    uint8_t due_meds[2 * MED_MAX];
    time_t  due_times[2 * MED_MAX];
    uint8_t due_count = 0;

    if (cookie != WAKEUP_COOKIE_SNOOZE) {
        // Regular dose wakeup: find all doses due within DUE_WINDOW_SECS of now
        uint8_t med_count = med_list_count();
        for (uint8_t i = 0; i < med_count; i++) {
            MedEntry *med = med_list_get(i);
            if (!med) continue;
            // next_dose_time after (now - DUE_WINDOW - 1) gives the dose in the window
            time_t next = med_list_next_dose_time(med, now - DUE_WINDOW_SECS - 1);
            if (next >= now - DUE_WINDOW_SECS && next <= now + 60) {
                int j = due_count++;
                while (j > 0 && due_times[j - 1] > next) {
                    due_meds[j] = due_meds[j - 1];
                    due_times[j] = due_times[j - 1];
                    j--;
                }
                due_meds[j]  = i;
                due_times[j] = next;
            }
        }
    }
    // A snooze due now cannot have its own wakeup within a minute of this one, so show it too.
    uint8_t doses = due_count;
    due_count += take_due_snoozes(now + 60, due_meds + doses, due_times + doses, MED_MAX);
    notifications_schedule_wakeups();

    if (due_count > 0) {
        show_due(due_meds, due_times, due_count);
    } else if (cookie != WAKEUP_COOKIE_SNOOZE && !window_stack_get_top_window()) {
        APP_LOG(APP_LOG_LEVEL_WARNING, "Wakeup fired but no doses found in window");
        dose_list_window_push();
    }
}

// ---------------------------------------------------------------------------
// Public: Timeline pin action launch handler
// ---------------------------------------------------------------------------

void notifications_handle_timeline_action(uint32_t launch_code) {
    // launch_code 1 = Taken, 2 = Snooze (from Timeline pin actions, Phase 4)
    APP_LOG(APP_LOG_LEVEL_INFO, "Timeline action: %lu", (unsigned long)launch_code);
    dose_list_window_push();
}
