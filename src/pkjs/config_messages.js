// Splits a config into the AppMessage payloads the watch reads.
'use strict';

// The watch holds this many meds (MED_MAX in med_list.h).
var MED_MAX = 16;

// Fields the watch does not read, left out to keep each message small.
var MED_SKIP = { medId: true };
var SETTINGS_SKIP = { knownTakers: true };

function pick(obj, skip) {
  var out = {};
  Object.keys(obj || {}).forEach(function (k) {
    if (!skip[k]) out[k] = obj[k];
  });
  return out;
}

/**
 * Returns one JSON string per med, in order, then one for the settings.
 * The watch applies the list when the last one arrives.
 */
function configMessages(cfg) {
  var meds = (cfg && cfg.meds) || [];
  var parts = meds.slice(0, MED_MAX).map(function (med) {
    return JSON.stringify(pick(med, MED_SKIP));
  });
  parts.push(JSON.stringify(pick(cfg && cfg.settings, SETTINGS_SKIP)));
  return parts;
}

module.exports = { configMessages: configMessages, MED_MAX: MED_MAX };
