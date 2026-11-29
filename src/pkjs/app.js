// PebbleMeds — PebbleKit JS entry point
//
// Responsibilities:
//   - Launch the HTML config page when the user opens settings
//   - Receive config from the page and forward it to the watch via AppMessage
//   - Receive action events from the watch (Taken/Skipped/Snooze) and log them
//   - Periodically push Timeline pins for the next 48 hours
//   - Sync medication list to watch on app launch

'use strict';

console.log('PebbleMeds JS starting');

// ---------------------------------------------------------------------------
// Constants and Globals
// ---------------------------------------------------------------------------
var CONFIG_URL = 'https://bpiehler.github.io/PebbleMeds/src/pkjs/config.html';
var CHUNK_SIZE = 200;

var KEY_CONFIG_JSON  = 10000;
var KEY_CHUNK_INDEX  = 10001;
var KEY_CHUNK_TOTAL  = 10002;
var KEY_ACTION       = 10003;
var KEY_MED_INDEX    = 10004;
var KEY_DOSE_TS      = 10005;
var KEY_REQUEST_SYNC = 10006;
var KEY_TAKEN_TS     = 10007;

try {
  if (typeof Pebble !== 'undefined' && Pebble.MessageKey) {
    KEY_CONFIG_JSON  = Pebble.MessageKey.ConfigJson  || KEY_CONFIG_JSON;
    KEY_CHUNK_INDEX  = Pebble.MessageKey.ChunkIndex  || KEY_CHUNK_INDEX;
    KEY_CHUNK_TOTAL  = Pebble.MessageKey.ChunkTotal  || KEY_CHUNK_TOTAL;
    KEY_ACTION       = Pebble.MessageKey.Action       || KEY_ACTION;
    KEY_MED_INDEX    = Pebble.MessageKey.MedIndex    || KEY_MED_INDEX;
    KEY_DOSE_TS      = Pebble.MessageKey.DoseTs      || KEY_DOSE_TS;
    KEY_REQUEST_SYNC = Pebble.MessageKey.RequestSync || KEY_REQUEST_SYNC;
    KEY_TAKEN_TS     = Pebble.MessageKey.TakenTs     || KEY_TAKEN_TS;
  }
} catch (e) {
  console.log('Error initializing message keys: ' + e.message);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
function saveConfig(cfg) {
  try {
    if (typeof localStorage !== 'undefined' && localStorage.setItem) {
      localStorage.setItem('pebble_meds_config', JSON.stringify(cfg));
    }
  } catch (e) {
    console.log('localStorage: saveConfig failed: ' + e.message);
  }
}

function loadConfig() {
  try {
    if (typeof localStorage !== 'undefined' && localStorage.getItem) {
      var raw = localStorage.getItem('pebble_meds_config');
      if (!raw) return null;
      return JSON.parse(raw);
    }
  } catch (e) {
    console.log('localStorage: loadConfig failed: ' + e.message);
  }
  return null;
}

// Logs a dose action. Returns false for a Taken or Skipped the watch sent
// again because it missed the reply, which is already logged.
function logDoseAction(action, medIndex, ts, takenTs) {
  var key = 'pebble_meds_log';
  var log = [];
  try {
    if (typeof localStorage !== 'undefined') {
      var raw = localStorage.getItem(key);
      if (raw) { try { log = JSON.parse(raw); } catch (e) {} }
      var last = log[log.length - 1];
      if (last && last.medIndex === medIndex && last.ts === ts && last.status === action &&
          (action === 'taken' || action === 'skipped')) return false;
      var entry = { medIndex: medIndex, ts: ts, status: action };
      if (takenTs) entry.takenTs = takenTs;
      log.push(entry);
      if (log.length > 500) log = log.slice(log.length - 500);
      localStorage.setItem(key, JSON.stringify(log));
    }
  } catch (e) {
    console.log('localStorage: logDoseAction failed: ' + e.message);
  }
  return true;
}

function getConfigUrl() {
  try {
    var cfg = loadConfig();
    if (cfg) {
      return CONFIG_URL + '#' + encodeURIComponent(JSON.stringify(cfg));
    }
  } catch (e) {
    console.log('Error building config URL: ' + e.message);
  }
  return CONFIG_URL;
}

// Bumped by each config send, so a newer send stops an older one.
var sendGen = 0;

function sendConfigToWatch(cfg) {
  var gen = ++sendGen;
  try {
    var json = JSON.stringify(cfg);
    var chunks = [];
    for (var i = 0; i < json.length; i += CHUNK_SIZE) {
      chunks.push(json.slice(i, i + CHUNK_SIZE));
    }

    var total = chunks.length;
    console.log('Sending config in ' + total + ' chunk(s), total ' + json.length + ' bytes');

    var sendChunk = function(idx) {
      if (gen !== sendGen) return;
      if (idx >= total) {
        console.log('Config send complete');
        return;
      }
      var msg = {};
      msg[KEY_CONFIG_JSON] = chunks[idx];
      msg[KEY_CHUNK_INDEX] = idx;
      msg[KEY_CHUNK_TOTAL] = total;
      Pebble.sendAppMessage(
        msg,
        function () { sendChunk(idx + 1); },
        function (err) { console.log('Chunk ' + idx + ' failed: ' + JSON.stringify(err)); }
      );
    };

    sendChunk(0);
  } catch (e) {
    console.log('sendConfigToWatch failed: ' + e.message);
  }
}

// ---------------------------------------------------------------------------
// App Events
// ---------------------------------------------------------------------------
Pebble.addEventListener('ready', function () {
  console.log('PebbleMeds JS ready');
  try {
    var cfg = loadConfig();
    if (cfg) {
      sendConfigToWatch(cfg);
      var timeline = require('./timeline');
      if (timeline && timeline.pushTimelinePins) {
        timeline.pushTimelinePins(cfg);
      }
    }
  } catch (e) {
    console.log('Ready handler failed: ' + e.message);
  }
});

Pebble.addEventListener('showConfiguration', function () {
  console.log('showConfiguration event');
  try {
    var url = getConfigUrl();
    console.log('Opening config URL: ' + url);
    Pebble.openURL(url);
  } catch (e) {
    console.log('Failed to open configuration: ' + e.message);
  }
});

Pebble.addEventListener('webviewclosed', function (e) {
  console.log('webviewclosed event');
  if (!e.response || e.response === 'CANCELLED') return;

  var cfg;
  try {
    var response = e.response;
    if (typeof response === 'string' && response.indexOf('%') !== -1) {
      response = decodeURIComponent(response);
    }
    cfg = (typeof response === 'string') ? JSON.parse(response) : response;
  } catch (err) {
    console.log('Failed to parse config response: ' + err);
    return;
  }

  if (cfg) {
    saveConfig(cfg);
    sendConfigToWatch(cfg);
    try {
      var timeline = require('./timeline');
      if (timeline && timeline.pushTimelinePins) {
        timeline.pushTimelinePins(cfg);
      }
    } catch (e) {
      console.log('Timeline error: ' + e.message);
    }
  }
});

Pebble.addEventListener('appmessage', function (e) {
  console.log('appmessage event');
  try {
    var msg = e.payload;
    if (msg.hasOwnProperty(KEY_REQUEST_SYNC)) {
      var cfg = loadConfig();
      if (cfg) sendConfigToWatch(cfg);
      return;
    }

    if (msg.hasOwnProperty(KEY_ACTION)) {
      var action   = msg[KEY_ACTION];
      var medIndex = msg[KEY_MED_INDEX];
      var doseTs   = msg[KEY_DOSE_TS] || Math.floor(Date.now() / 1000);
      // When Taken was pressed. Watches without it send none, so the dose time stands in.
      var takenTs  = msg[KEY_TAKEN_TS] || 0;

      if (!logDoseAction(action, medIndex, doseTs, takenTs)) return;

      if (action === 'taken') {
        var cfg = loadConfig();
        if (cfg && cfg.meds[medIndex] && cfg.meds[medIndex].scheduleType === 'interval') {
          cfg.meds[medIndex].lastTakenTs = takenTs || doseTs;
          saveConfig(cfg);
          sendConfigToWatch(cfg);
          try {
            var timeline = require('./timeline');
            if (timeline && timeline.pushTimelinePins) {
              timeline.pushTimelinePins(cfg);
            }
          } catch (e) {}
        }
      }
    }
  } catch (e) {
    console.log('AppMessage handler failed: ' + e.message);
  }
});
