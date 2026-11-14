#include "time_fmt.h"

void time_fmt_clock(time_t ts, char *buf, size_t len) {
    struct tm *t = localtime(&ts);
    if (clock_is_24h_style()) {
        snprintf(buf, len, "%02d:%02d", t->tm_hour, t->tm_min);
    } else {
        int h = t->tm_hour % 12;
        if (h == 0) h = 12;
        snprintf(buf, len, "%d:%02d %s", h, t->tm_min, t->tm_hour >= 12 ? "PM" : "AM");
    }
}

// Calendar days from today to ts (0 = today, 1 = tomorrow).
static int days_from_today(time_t ts) {
    struct tm t = *localtime(&ts);
    time_t ts_midnight = ts - (t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
    int32_t d = ts_midnight - time_start_of_today();
    // Round to the nearest day to absorb DST shifts.
    return (int)((d + (d >= 0 ? SECONDS_PER_DAY / 2 : -SECONDS_PER_DAY / 2)) / SECONDS_PER_DAY);
}

void time_fmt_day(time_t ts, char *buf, size_t len) {
    int days = days_from_today(ts);
    struct tm *t = localtime(&ts);
    if (days == 0) {
        buf[0] = '\0';
    } else if (days == 1) {
        snprintf(buf, len, "Tomorrow");
    } else if (days == -1) {
        snprintf(buf, len, "Yesterday");
    } else if (days > 1 && days < 7) {
        strftime(buf, len, "%a", t);
    } else {
        // "Nov 3", with no padded day number.
        char mon[8];
        strftime(mon, sizeof(mon), "%b", t);
        snprintf(buf, len, "%s %d", mon, t->tm_mday);
    }
}

void time_fmt_day_clock(time_t ts, char *buf, size_t len) {
    char clock[12], day[12];
    time_fmt_clock(ts, clock, sizeof(clock));
    time_fmt_day(ts, day, sizeof(day));
    if (day[0]) snprintf(buf, len, "%s %s", day, clock);
    else        snprintf(buf, len, "%s", clock);
}

// "25 min", "2 h 5 min", or "14 h" with the minutes left out from 10 h.
static void fmt_span(int mins, char *buf, size_t len) {
    int h = mins / 60, m = mins % 60;
    if (h == 0)            snprintf(buf, len, "%d min", m);
    else if (m == 0 || h >= 10) snprintf(buf, len, "%d h", h);
    else                   snprintf(buf, len, "%d h %d min", h, m);
}

void time_fmt_relative(time_t ts, char *buf, size_t len) {
    int diff = (int)(ts - time(NULL));
    if (diff >= SECONDS_PER_DAY || diff <= -SECONDS_PER_DAY) {
        time_fmt_day_clock(ts, buf, len);
        return;
    }
    char span[16];
    if (diff > 0) {
        fmt_span((diff + 59) / 60, span, sizeof(span));  // round up, as the system does
        snprintf(buf, len, "In %s", span);
    } else if (diff > -60) {
        snprintf(buf, len, "Now");
    } else {
        fmt_span(-diff / 60, span, sizeof(span));        // round down
        snprintf(buf, len, "%s ago", span);
    }
}
