// Splits a config into the AppMessage payloads the watch reads.
'use strict';

// The watch holds this many meds (MED_MAX in med_list.h).
var MED_MAX = 16;

// Fields the watch does not read, left out to keep each message small.
var MED_SKIP = { medId: true };
var SETTINGS_SKIP = { knownTakers: true };

// A short id for a med, from its medId: 31 bits and never 0, so the watch can keep it.
function medUid(medId) {
  if (!medId) return 0;
  var h = 0x811c9dc5;
  for (var i = 0; i < medId.length; i++) {
    h ^= medId.charCodeAt(i);
    h = (h + (h << 1) + (h << 4) + (h << 7) + (h << 8) + (h << 24)) >>> 0;
  }
  return (h & 0x7fffffff) || 1;
}

// Each med's uid, or 0 for meds that share one, so a clash falls back to the old matching.
function medUids(meds) {
  var uids = meds.map(function (m) { return m && m.medId ? medUid(m.medId) : 0; });
  return uids.map(function (u) { return uids.indexOf(u) === uids.lastIndexOf(u) ? u : 0; });
}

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
  var uids = medUids(meds);
  var parts = meds.slice(0, MED_MAX).map(function (med, i) {
    var out = pick(med, MED_SKIP);
    if (uids[i]) out.uid = uids[i];
    return JSON.stringify(out);
  });
  parts.push(JSON.stringify(pick(cfg && cfg.settings, SETTINGS_SKIP)));
  return parts;
}

module.exports = { configMessages: configMessages, medUid: medUid, medUids: medUids, MED_MAX: MED_MAX };
