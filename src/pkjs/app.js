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

var KEY_CONFIG_JSON  = 10000;
var KEY_CHUNK_INDEX  = 10001;
var KEY_CHUNK_TOTAL  = 10002;
var KEY_ACTION       = 10003;
var KEY_MED_INDEX    = 10004;
var KEY_DOSE_TS      = 10005;
var KEY_REQUEST_SYNC = 10006;
var KEY_MED_UID      = 10007;

try {
  if (typeof Pebble !== 'undefined' && Pebble.MessageKey) {
    KEY_CONFIG_JSON  = Pebble.MessageKey.ConfigJson  || KEY_CONFIG_JSON;
    KEY_CHUNK_INDEX  = Pebble.MessageKey.ChunkIndex  || KEY_CHUNK_INDEX;
    KEY_CHUNK_TOTAL  = Pebble.MessageKey.ChunkTotal  || KEY_CHUNK_TOTAL;
    KEY_ACTION       = Pebble.MessageKey.Action       || KEY_ACTION;
    KEY_MED_INDEX    = Pebble.MessageKey.MedIndex    || KEY_MED_INDEX;
    KEY_DOSE_TS      = Pebble.MessageKey.DoseTs      || KEY_DOSE_TS;
    KEY_REQUEST_SYNC = Pebble.MessageKey.RequestSync || KEY_REQUEST_SYNC;
    KEY_MED_UID      = Pebble.MessageKey.MedUid      || KEY_MED_UID;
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

function logDoseAction(action, medIndex, ts) {
  var key = 'pebble_meds_log';
  var log = [];
  try {
    if (typeof localStorage !== 'undefined') {
      var raw = localStorage.getItem(key);
      if (raw) { try { log = JSON.parse(raw); } catch (e) {} }
      log.push({ medIndex: medIndex, ts: ts, status: action });
      if (log.length > 500) log = log.slice(log.length - 500);
      localStorage.setItem(key, JSON.stringify(log));
    }
  } catch (e) {
    console.log('localStorage: logDoseAction failed: ' + e.message);
  }
}

// Moves the saved log's entries to their meds' places in the new config.
function remapSavedLog(oldCfg, newCfg) {
  try {
    var raw = localStorage.getItem('pebble_meds_log');
    if (!raw || !oldCfg) return;
    var log = require('./log_remap').remapLog(JSON.parse(raw), oldCfg, newCfg);
    localStorage.setItem('pebble_meds_log', JSON.stringify(log));
  } catch (e) {
    console.log('localStorage: remapSavedLog failed: ' + e.message);
  }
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

// Tries a failed config message this many more times.
var SEND_RETRIES = 3;

function sendConfigToWatch(cfg) {
  try {
    var parts = require('./config_messages').configMessages(cfg);
    var total = parts.length;
    console.log('Sending config in ' + total + ' message(s)');

    var sendPart = function (idx, tries) {
      if (idx >= total) {
        console.log('Config send complete');
        return;
      }
      var msg = {};
      msg[KEY_CONFIG_JSON] = parts[idx];
      msg[KEY_CHUNK_INDEX] = idx;
      msg[KEY_CHUNK_TOTAL] = total;
      Pebble.sendAppMessage(
        msg,
        function () { sendPart(idx + 1, 0); },
        function (err) {
          console.log('Config part ' + idx + ' failed: ' + JSON.stringify(err));
          if (tries < SEND_RETRIES) sendPart(idx, tries + 1);
        }
      );
    };

    sendPart(0, 0);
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
    remapSavedLog(loadConfig(), cfg);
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
      var doseTs   = msg[KEY_DOSE_TS] || Math.floor(Date.now() / 1000);
      // The watch's index is from its list, which can be older than the phone's.
      var saved    = loadConfig();
      var medIndex = require('./log_remap').actionMedIndex((saved && saved.meds) || [],
        msg[KEY_MED_INDEX], msg[KEY_MED_UID]);
      if (medIndex < 0) {
        console.log('Action for a med no longer in the list: ' + action);
        return;
      }

      logDoseAction(action, medIndex, doseTs);

      if (action === 'taken') {
        var cfg = loadConfig();
        if (cfg && cfg.meds[medIndex] && cfg.meds[medIndex].scheduleType === 'interval') {
          cfg.meds[medIndex].lastTakenTs = doseTs;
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
