#include "dose_action.h"
#include "med_list.h"
#include "appmessage.h"
#include "notifications.h"

void dose_action_mark(uint8_t med_index, time_t dose_time, DoseAction action) {
    bool taken = (action == DOSE_TAKEN);
    dose_log_record(med_index, action, (uint32_t)dose_time);
    appmessage_send_action(med_index, taken ? "taken" : "skipped", (uint32_t)dose_time);

    // Interval doses count from now until the phone's next config sets the dose time.
    MedEntry *med = med_list_get(med_index);
    if (taken && med && med->scheduleType == SCHEDULE_INTERVAL) {
        med->lastTakenTs = (uint32_t)time(NULL);
    }
    notifications_drop_snooze(med_index, dose_time);
    notifications_schedule_wakeups();
}

void dose_action_clear(uint8_t med_index, time_t dose_time, DoseAction action) {
    dose_log_clear_mark(med_index, (uint32_t)dose_time);
    appmessage_send_action(med_index, "undo", (uint32_t)dose_time);

    // Interval doses count from the latest Taken left; the phone's value wins when it replies.
    MedEntry *med = med_list_get(med_index);
    if (action == DOSE_TAKEN && med && med->scheduleType == SCHEDULE_INTERVAL) {
        med->lastTakenTs = 0;
        for (uint8_t i = 0; i < dose_log_count(); i++) {
            DoseLogEntry e = dose_log_get(i);
            if (e.med_index == med_index && e.action == DOSE_TAKEN && e.ts > med->lastTakenTs) {
                med->lastTakenTs = e.ts;
            }
        }
    }
    notifications_schedule_wakeups();
}
