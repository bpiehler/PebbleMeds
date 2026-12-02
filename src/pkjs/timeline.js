// PebbleMeds — Timeline pin management
//
// Builds and inserts Timeline pins for the last day and the next 48 hours,
// using the Rebble app's local Pebble.insertTimelinePin() API (added v1.0.6.8).
// Remote timeline pins are not yet supported on this platform; getAccountToken
// and getWatchToken are not implemented.
//
// Old pins are deleted via Pebble.deleteTimelinePin() before inserting
// new ones, preventing stale pins from persisting when meds are removed.

'use strict';

var schedule = require('./schedule');

function uuidv4() {
  return 'xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx'.replace(/[xy]/g, function(c) {
    var r = Math.random() * 16 | 0, v = c === 'x' ? r : (r & 0x3 | 0x8);
    return v.toString(16);
  });
}

var TIMELINE_PIN_IDS_KEY = 'pebble_meds_timeline_pin_ids';

function pushTimelinePins(cfg) {
  if (!cfg || !cfg.meds || !cfg.meds.length) {
    console.log('Timeline: no meds in config, deleting any existing pins');
    deleteOldTimelinePins();
    return;
  }

  var now         = Math.floor(Date.now() / 1000);
  var since       = now - 24 * 3600;
  var horizon     = now + 48 * 3600;
  var privacyMode = cfg.settings && cfg.settings.privacyMode;

  var needsMigration = false;
  for (var mi = 0; mi < cfg.meds.length; mi++) {
    if (!cfg.meds[mi].medId) {
      cfg.meds[mi].medId = uuidv4();
      needsMigration = true;
    }
  }
  if (needsMigration) {
    console.log('Timeline: assigned medId to ' + cfg.meds.length + ' med(s)');
    try {
      localStorage.setItem('pebble_meds_config', JSON.stringify(cfg));
    } catch (e) {
      console.log('Timeline: failed to persist medId migration: ' + e.message);
    }
  }

  var pins        = [];
  var newPinIdMap = {};
  var marks       = getMarks();

  cfg.meds.forEach(function (med, index) {
    // Doses of the last day keep their pin, answered or not, and an answered one shows it.
    var seen = {};
    var doseTimes = Object.keys(marks).map(function (key) {
      var parts = key.split(':');
      return Number(parts[0]) === index ? Number(parts[1]) : 0;
    }).filter(function (ts) {
      return ts >= since;
    }).concat(schedule.getNextDoseTimes(med, since, horizon)).filter(function (ts) {
      if (seen[ts]) return false;
      seen[ts] = true;
      return true;
    });
    console.log('Timeline: med ' + index + ' (' + med.name + ') [' + med.medId + '] has ' + doseTimes.length + ' pin(s)');
    var medId = med.medId;
    doseTimes.forEach(function (ts) {
      var pin = buildPin(med, ts, privacyMode, index, marks[index + ':' + ts]);
      pins.push(pin);
      if (!newPinIdMap[medId]) newPinIdMap[medId] = [];
      newPinIdMap[medId].push(pin.id);
    });
  });

  console.log('Timeline: deleting old pins');
  deleteOldTimelinePins();

  console.log('Timeline: inserting ' + pins.length + ' pin(s)');
  pins.forEach(function (pin) { insertTimelinePin(pin); });

  storePinIdMap(newPinIdMap);
}

// Launch codes carry the action, med index and dose minute so the watch can act
// on that exact dose. Must match notifications_handle_timeline_action().
var LAUNCH_EPOCH  = 1672531200;  // 2023-01-01 UTC; minutes from here fit in 26 bits
var LAUNCH_OPEN   = 1;

function launchCode(action, medIndex, ts) {
  if (medIndex > 15) return action;  // the watch keeps 16 meds, so it just opens the list
  var minutes = Math.floor((ts - LAUNCH_EPOCH) / 60);
  return minutes * 64 + medIndex * 4 + action;
}

// Taken or Skipped for each dose answered on the watch, keyed "medIndex:ts".
function getMarks() {
  var marks = {};
  try {
    var log = JSON.parse(localStorage.getItem('pebble_meds_log') || '[]');
    log.forEach(function (entry) {
      if (entry.status === 'taken' || entry.status === 'skipped') {
        marks[entry.medIndex + ':' + entry.ts] = entry.status;
      }
    });
  } catch (e) {}
  return marks;
}

// A dose already answered shows its answer.
function buildPin(med, ts, privacyMode, medIndex, mark) {
  medIndex = medIndex || 0;
  var medId = med.medId || uuidv4();
  var title = privacyMode ? 'Medication Due' : med.name;
  var body  = privacyMode
    ? med.taker
    : (med.taker + (med.dose ? ' \u2014 ' + med.dose : ''));
  var pin = {
    id: 'pebble-meds-' + medId + '-' + ts,
    time: new Date(ts * 1000).toISOString(),
    layout: {
      type: 'genericPin',
      title: title,
      body: body,
      tinyIcon: 'system://images/NOTIFICATION_REMINDER',
    },
    actions: [
      { title: 'Open in Pebble Meds', type: 'openWatchApp', launchCode: launchCode(LAUNCH_OPEN, medIndex, ts) },
    ],
  };
  if (mark) pin.layout.subtitle = mark === 'taken' ? 'Taken' : 'Skipped';
  return pin;
}

function insertTimelinePin(pin) {
  try {
    Pebble.insertTimelinePin(
      JSON.stringify(pin),
      function ()  { console.log('Timeline: pin inserted OK — ' + pin.id); },
      function (e) { console.log('Timeline: pin insert FAILED — ' + pin.id + ': ' + e); }
    );
  } catch (e) {
    console.log('Timeline: Pebble.insertTimelinePin unavailable: ' + e.message);
  }
}

function deleteOldTimelinePins() {
  var oldPinIdMap = getStoredPinIdMap();
  var oldKeys = Object.keys(oldPinIdMap);
  if (oldKeys.length === 0) {
    return;
  }
  var totalPins = 0;
  for (var i = 0; i < oldKeys.length; i++) {
    totalPins += oldPinIdMap[oldKeys[i]].length;
  }
  console.log('Timeline: deleting ' + totalPins + ' old pin(s)');
  if (typeof Pebble.deleteTimelinePin === 'function') {
    for (var j = 0; j < oldKeys.length; j++) {
      var ids = oldPinIdMap[oldKeys[j]];
      ids.forEach(function (id) {
        try {
          Pebble.deleteTimelinePin(id);
          console.log('Timeline: deleted pin ' + id);
        } catch (e) {
          console.log('Timeline: failed to delete pin ' + id + ': ' + e);
        }
      });
    }
  } else {
    console.log('Timeline: Pebble.deleteTimelinePin not available, skipping deletion');
  }
  storePinIdMap({});
}

function getStoredPinIdMap() {
  try {
    var raw = localStorage.getItem(TIMELINE_PIN_IDS_KEY);
    if (!raw) return {};
    return JSON.parse(raw);
  } catch (e) {
    return {};
  }
}

function storePinIdMap(pinIdMap) {
  try {
    localStorage.setItem(TIMELINE_PIN_IDS_KEY, JSON.stringify(pinIdMap));
  } catch (e) {
    console.log('Timeline: failed to store pin id map: ' + e.message);
  }
}

module.exports = {
  pushTimelinePins: pushTimelinePins,
  buildPin:         buildPin,
  launchCode:       launchCode,
};
