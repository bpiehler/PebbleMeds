#pragma once
#include <pebble.h>

void notifications_handle_wakeup(WakeupId id, int32_t cookie);
void notifications_handle_timeline_action(uint32_t launch_code);
void notifications_schedule_wakeups(void);
// med_index and dose_time identify which dose was snoozed so the wakeup
// handler can re-show the correct reminder without relying on a timing window.
void notifications_schedule_snooze(uint8_t med_index, time_t dose_time);
// Moves the snooze to its med's new index (see med_list_match_saved), or drops it.
void notifications_remap(const uint8_t *map, uint8_t n);
