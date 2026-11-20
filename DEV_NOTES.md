# PebbleMeds — Development Notes

## Tools & Environment

- Build: `pebble build` (Waf-based, SDK 4.9.169)
- Test: `npx jest` (Jest, runs JS mirror tests — no emulator needed)
- Format: No auto-formatter configured; maintain consistent C style manually

## Architecture

### Wakeup Slot Allocation (8 max total)

| Slot | Condition | Cookie |
|------|-----------|--------|
| 1-6 | Dose events (always) | `WAKEUP_COOKIE_DOSE` (0) |
| 7 | Dose event (only when NO snooze) | `WAKEUP_COOKIE_DOSE` (0) |
| 7 | Snooze (when snooze pending) | `WAKEUP_COOKIE_SNOOZE` (1) |
| 8 | Heartbeat safety net (always, when meds exist) | `WAKEUP_COOKIE_HEARTBEAT` (2) |

- `max_dose = has_snooze ? 6 : 7`
- Heartbeat at `now + 6 * 3600` seconds; fires silently (no vibrate, just reschedules)

### Persist Key Layout

| Key | Type | Owner | Purpose |
|-----|------|-------|---------|
| 0 | uint8 | med_list.c | Med count |
| 1-16 | MedEntry | med_list.c | One per med (max 16) |
| 17 | AppSettings | med_list.c | snoozeMins, privacyMode |
| 18 | int32 | notifications.c | Pending snooze timestamp (0 = none) |
| 19 | DoseLogStore | dose_log.c | 30-entry ring buffer |
| 20 | uint8 | notifications.c | Snoozed med index |
| 21 | int32 | notifications.c | Snoozed dose timestamp |

No key conflicts exist.

### C/JS Code Mirrors

Three pairs of C and JS functions must be kept in sync:
- `med_list_next_dose_time()` ↔ `schedule.js:getNextDoseTimes()`
- `collect_dose_events()` ↔ `wakeups.js:collectDoseEvents()`
- `notifications_schedule_wakeups()` ↔ `wakeups.js:planWakeups()`

The JS mirrors are testable without a Pebble emulator.

### Build Targets (7 platforms)

`gabbro` (Round 2 260×260), `chalk` (Time Round 180×180), `emery` (Time 2 200×228), `basalt` (Time 144×168), `aplite` (Classic 144×168), `diorite` (Pebble 2 144×168), `flint` (Pebble 2 Duo 144×168).

## Backward Compatibility Rules

### 1. Watch Persistent Storage (Binary Layout)

The `MedEntry` struct is stored as raw binary blobs via `persist_write_data`/`persist_read_data` with `sizeof(MedEntry)`. **New fields must be appended at the END of the struct**, never inserted in the middle. Inserting a field shifts byte offsets of all subsequent fields, corrupting existing users' stored data on upgrade.

- OK: add fields after `vibePattern`
- NOT OK: insert fields between `lastTakenTs` and `shape` (done once, caused shape/color corruption mitigated by JSON sync)

### 2. Config Page Backward Compatibility (GitHub Pages)

The configuration page (`src/pkjs/config.html`) is served from GitHub Pages and is updated immediately on push. Users may not upgrade their watch app for hours or days. **The config page JSON output must remain parseable by the previous watch app version.**

- New JSON keys (`weekMask`, new `scheduleType` values) are safe — the watch C parser silently ignores unknown keys and falls back to defaults for missing values
- Changing/removing existing keys or their value formats would break old watch apps
- Test: the JSON produced by the new config page must parse without error on the prior version's `parse_med_object`

## Gotchas

### Wakeup Fragility (mitigated by heartbeat)

Before the heartbeat fix, wakeup chain breaks (app crash, watch reboot) were permanent until manual app open. The heartbeat runs `notifications_schedule_wakeups()` every 6 hours to recover silently.

### Pebble Wakeup Platform Limits

- Max 8 simultaneous wakeups (hard limit)
- `wakeup_schedule()` returns `E_RANGE` for times < 60 seconds from now
- Wakeups may be cleared on watch reboot or app reinstall
- There is NO "background app" concept in SDK 3/4 — the Wakeup API IS the background mechanism

### Timeline Pin Management

Pin IDs use the format `pebble-meds-{medId}-{timestamp}`. The `medId` is a stable UUID v4 assigned at medication creation (`config.html:saveMed()`) and persisted through edits. The `pushTimelinePins()` function in `timeline.js` stores a `medId → [pin IDs]` map in localStorage (`pebble_meds_timeline_pin_ids`). Before inserting new pins, it deletes all previously-tracked pins via `Pebble.deleteTimelinePin()` (available in Rebble app v1.0.6.8+). Backward-compat migration assigns `medId` to existing meds that lack one on first push.

First-time upgrade: old index-based pins (`pebble-meds-{index}-{ts}`) from before medId exist as permanent orphans until they age past the 48h horizon — unavoidable without knowing historical timestamps.

### AppMessage Chunking

JSON config is ~3KB; max AppMessage inbox size is 768 bytes. Config is split into chunks of ~200 bytes each, reassembled on watch. Buffer is 3300 bytes.

### Timeline Pin Actions

Each pin has one "Open in Pebble Meds" action of type `openWatchApp`. The
launch code packs the action (bits 0-1, always 1), the med index (bits 2-5)
and the dose time in minutes since 2023-01-01 UTC (bits 6-31), so it stays
below 2^31 until about 2086. `launchCode()` in `timeline.js` and
`notifications_handle_timeline_action()` must agree. The watch opens the dose
list with that dose's action menu open, or just the list if the dose is
already answered. The code drops the seconds, so the watch matches it to the
med's dose in that minute. Codes below 64 come from older pins or a med index
above 15, and open the dose list. After Taken or Skipped, the phone pushes the
pins again, and the answered dose's pin shows the answer. Doses answered in
the last 24 hours keep their pin, even after the dose time.

### Timeline Pin Cleanup API

The Rebble app (v1.0.6.8+) exposes `Pebble.deleteTimelinePin(id)` in addition to `insertTimelinePin`. This is a local API — remote timeline pins (`getAccountToken`/`getWatchToken`) are not supported. The `deleteTimelinePin` call is synchronous/fire-and-forget (no success/failure callbacks).

### Monochrome Drawing

On `!PBL_COLOR` platforms (aplite, diorite, flint), pill shapes must NOT fill with a background color (the background is transparent). Drawing is outline-only (black stroke on device background).

### LSP Errors on pebble.h

The LSP can't resolve `pebble.h` or Pebble SDK types. These are NOT real errors — `pebble build` resolves them correctly. Ignore all `pebble.h` file-not-found and unknown-type diagnostics in C files.

### Animation Lifecycle

`PropertyAnimation` objects must be destroyed via `property_animation_destroy()`, NOT `animation_destroy()`. The stopped handler must clear `s_prop_anim` BEFORE calling `animation_unschedule()` to prevent double-free in re-entrant stopped handler calls.

### Reminder and Dose List (modeled on the system alarm)

The detail window follows the PebbleOS alarm popup (`alarm_popup.c`):

- Up = Snooze, Select = Taken, Down = Skip, with the system action bar icons.
  Back also snoozes.
- The dose list follows the Alarms app list: Select on a row opens an
  `ActionMenu` (Taken, Skip). The menu hands over to the result dialog with
  `action_menu_set_result_window()`. The list and the reminder both mark
  doses through `dose_action_mark()`.
- The backlight is left to the system (the wakeup handler already lights it
  briefly), so an unanswered reminder costs no extra battery. The reminder
  stays up until answered; if it closes some other way, `window_unload`
  records an implicit snooze.
- Each action pushes `confirm_dialog` and then removes the detail window, so a
  wakeup-launched app exits when the dialog times out (2 s, as the alarm's do).

Assets copied from PebbleOS (Apache 2.0, listed in `NOTICE`):
`action_bar_icon_check/x/snooze.png` and
`Pebble_80x80_Generic_confirmation.pdc` (a draw command sequence, loaded as a
`raw` resource). The sequence is loaded into the heap and does not fit in
aplite's memory, so the resource is not built for aplite and the dialog shows
text only.

### CloudPebble Compatibility

The app uses `sdkVersion: "3"` in `appinfo.json` and flat `appKeys` format for compatibility with both CloudPebble and modern Rebble SDK. Manual `#define KEY_*` constants in `appmessage.c` prevent drift.

### DeepSeek/OpenRouter API Quirk

When using DeepSeek models via OpenRouter, you may see: `"[DeepSeek] Function call should not be used with prefix"`. This is a DeepSeek API constraint — a content-free assistant message must separate reasoning output from tool calls. This is handled at the API client level and is not fixable from our side. The agent runtime automatically retries when this occurs.
