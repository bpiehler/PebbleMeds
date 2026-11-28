#pragma once
#include <pebble.h>

typedef enum {
    DETAIL_MODE_ALERT,   // wakeup context: Taken / Snooze / Skip + implicit snooze on dismiss
    DETAIL_MODE_BROWSE,  // list context:   Taken / Skip only; dismiss with no action is harmless
} DetailWindowMode;

void detail_window_push(uint8_t med_index, time_t dose_time, DetailWindowMode mode);
// Adds a dose to show after the current reminder. Call after detail_window_push().
void detail_window_queue(uint8_t med_index, time_t dose_time);
// Adds a due dose to the reminder on screen, once. False if there is no
// reminder to add it to, after closing a dose opened from the list.
bool detail_window_take_due(uint8_t med_index, time_t dose_time);
