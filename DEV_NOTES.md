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
| 24 | uint32[16] | dose_log.c | When each med was added or its dose times last changed |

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

### Missed Doses

The dose list shows each med's latest dose from the last 24 hours as
"Missed" until the dose log has it as taken or skipped, or the med's next
dose comes due. The missed row takes the place of that med's next dose,
so each med has one row. Missed doses sort first, since they are the
oldest. A reminder or snooze for a dose that is already marked is dropped.
For the first hour after its time, such a dose reads "Due", in black, since
its reminder may still be on screen or snoozed.

- The log saves the time it reaches back to (`since`). It starts as the
  time the log was made, so a new install shows no missed doses. A log
  from an older version has no `since`, so it starts at the dose time of
  its oldest entry, or just after it if the log is full, since earlier
  entries may be lost. When a full log drops an entry, `since` moves to
  just after that entry's dose time, since its mark is lost.
- Each med also has its own start time (key 24). It is set when the med
  is added, or when its name, taker or dose times change in the config,
  so a new or moved dose time does not show as missed at once.
- Repeat snoozes of one dose share one log entry, so snoozes do not push
  out the marks.

### Timeline Pin Management

Pin IDs use the format `pebble-meds-{medId}-{timestamp}`. The `medId` is a stable UUID v4 assigned at medication creation (`config.html:saveMed()`) and persisted through edits. The `pushTimelinePins()` function in `timeline.js` stores a `medId → [pin IDs]` map in localStorage (`pebble_meds_timeline_pin_ids`). Before inserting new pins, it deletes all previously-tracked pins via `Pebble.deleteTimelinePin()` (available in Rebble app v1.0.6.8+). Backward-compat migration assigns `medId` to existing meds that lack one on first push.

First-time upgrade: old index-based pins (`pebble-meds-{index}-{ts}`) from before medId exist as permanent orphans until they age past the 48h horizon — unavoidable without knowing historical timestamps.

### AppMessage Chunking

JSON config is ~3KB; max AppMessage inbox size is 768 bytes. Config is split into chunks of ~200 bytes each, reassembled on watch. Buffer is 3300 bytes.

### Timeline Pin Cleanup API

The Rebble app (v1.0.6.8+) exposes `Pebble.deleteTimelinePin(id)` in addition to `insertTimelinePin`. This is a local API — remote timeline pins (`getAccountToken`/`getWatchToken`) are not supported. The `deleteTimelinePin` call is synchronous/fire-and-forget (no success/failure callbacks).

### Monochrome Drawing

On `!PBL_COLOR` platforms (aplite, diorite, flint), pill shapes must NOT fill with a background color (the background is transparent). Drawing is outline-only (black stroke on device background).

### LSP Errors on pebble.h

The LSP can't resolve `pebble.h` or Pebble SDK types. These are NOT real errors — `pebble build` resolves them correctly. Ignore all `pebble.h` file-not-found and unknown-type diagnostics in C files.

### Animation Lifecycle

`PropertyAnimation` objects must be destroyed via `property_animation_destroy()`, NOT `animation_destroy()`. The stopped handler must clear `s_prop_anim` BEFORE calling `animation_unschedule()` to prevent double-free in re-entrant stopped handler calls.

### CloudPebble Compatibility

The app uses `sdkVersion: "3"` in `appinfo.json` and flat `appKeys` format for compatibility with both CloudPebble and modern Rebble SDK. Manual `#define KEY_*` constants in `appmessage.c` prevent drift.

### DeepSeek/OpenRouter API Quirk

When using DeepSeek models via OpenRouter, you may see: `"[DeepSeek] Function call should not be used with prefix"`. This is a DeepSeek API constraint — a content-free assistant message must separate reasoning output from tool calls. This is handled at the API client level and is not fixable from our side. The agent runtime automatically retries when this occurs.
