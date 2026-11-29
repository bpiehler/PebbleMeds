#include "dose_log.h"
#include "med_list.h"

// Persist key 19: ring-buffer dose log
// Layout: { uint8_t count; uint8_t head; DoseLogEntry entries[30]; uint32_t since; }
// Size: 248 bytes, under the 256-byte limit of one persist slot.
// Persist key 24: uint32_t since[MED_MAX], when each med was added or last changed.

#define DOSE_LOG_MAX      30
#define PERSIST_KEY_DOSE_LOG 19
#define PERSIST_KEY_MED_SINCE 24

typedef struct {
    uint8_t      count;
    uint8_t      head;
    DoseLogEntry entries[DOSE_LOG_MAX];
    uint32_t     since;  // log start, or just after the newest dose dropped from a full log
} DoseLogStore;

static DoseLogStore s_store;
static uint32_t     s_med_since[MED_MAX];

void dose_log_init(void) {
    s_store.count = 0;
    s_store.head  = 0;
    if (persist_exists(PERSIST_KEY_DOSE_LOG)) {
        persist_read_data(PERSIST_KEY_DOSE_LOG, &s_store, sizeof(DoseLogStore));
        if (s_store.count > DOSE_LOG_MAX) s_store.count = DOSE_LOG_MAX;
        if (s_store.head  >= DOSE_LOG_MAX) s_store.head  = 0;
    }
    if (s_store.since == 0) s_store.since = (uint32_t)time(NULL);
    if (persist_exists(PERSIST_KEY_MED_SINCE)) {
        persist_read_data(PERSIST_KEY_MED_SINCE, s_med_since, sizeof(s_med_since));
    }
}

void dose_log_deinit(void) {
    persist_write_data(PERSIST_KEY_DOSE_LOG, &s_store, sizeof(DoseLogStore));
}

static bool has_entry(uint8_t med_index, DoseAction action, uint32_t ts) {
    for (uint8_t i = 0; i < s_store.count; i++) {
        DoseLogEntry e = dose_log_get(i);
        if (e.med_index == med_index && e.ts == ts && e.action == action) return true;
    }
    return false;
}

void dose_log_record(uint8_t med_index, DoseAction action, uint32_t ts) {
    // A dose can be snoozed many times; one entry keeps room for the rest.
    if (action == DOSE_SNOOZED && has_entry(med_index, DOSE_SNOOZED, ts)) return;

    if (s_store.count == DOSE_LOG_MAX) {
        // The overwritten mark is lost, so doses up to its time are no longer known.
        uint32_t lost = s_store.entries[s_store.head].ts + 1;
        if (lost > s_store.since) s_store.since = lost;
    }
    s_store.entries[s_store.head] = (DoseLogEntry){
        .ts        = ts,
        .med_index = med_index,
        .action    = action,
        ._pad      = 0,
    };
    s_store.head = (s_store.head + 1) % DOSE_LOG_MAX;
    if (s_store.count < DOSE_LOG_MAX) s_store.count++;

    // Flush immediately so nothing is lost on crash
    persist_write_data(PERSIST_KEY_DOSE_LOG, &s_store, sizeof(DoseLogStore));
}

uint8_t dose_log_count(void) {
    return s_store.count;
}

DoseLogEntry dose_log_get(uint8_t index) {
    // index 0 = oldest, count-1 = newest
    uint8_t ring_index = (s_store.head - s_store.count + index + DOSE_LOG_MAX) % DOSE_LOG_MAX;
    return s_store.entries[ring_index];
}

bool dose_log_is_marked(uint8_t med_index, uint32_t ts) {
    return has_entry(med_index, DOSE_TAKEN, ts) || has_entry(med_index, DOSE_SKIPPED, ts);
}

time_t dose_log_next_open(uint8_t med_index, const MedEntry *med, time_t after) {
    time_t t = med_list_next_dose_time(med, after);
    // A few early answers at most, as the reminder only offers the next dose.
    for (uint8_t k = 0; k < 4 && t > 0 && dose_log_is_marked(med_index, (uint32_t)t); k++) {
        t = med_list_next_dose_time(med, t);
    }
    return t;
}

bool dose_log_covers(uint8_t med_index, uint32_t ts) {
    if (ts < s_store.since) return false;
    return med_index >= MED_MAX || ts >= s_med_since[med_index];
}

void dose_log_restart_med(uint8_t med_index) {
    if (med_index >= MED_MAX) return;
    s_med_since[med_index] = (uint32_t)time(NULL);
    persist_write_data(PERSIST_KEY_MED_SINCE, s_med_since, sizeof(s_med_since));
}
