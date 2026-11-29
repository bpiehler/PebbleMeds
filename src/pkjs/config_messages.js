// Splits a config into the AppMessage payloads the watch reads.
'use strict';

// The watch holds this many meds (MED_MAX in med_list.h).
var MED_MAX = 16;
var MED_MAX_APLITE = 8;

// Bytes the watch keeps of each text field, less its NUL (MedEntry in med_list.h).
var TEXT_MAX = { taker: 23, name: 31, dose: 23 };

// Fields the watch does not read, left out to keep each message small.
var MED_SKIP = { medId: true };
var SETTINGS_SKIP = { knownTakers: true };

// Cuts a string to at most max UTF-8 bytes, without splitting a character.
function clipUtf8(str, max) {
  var bytes = 0;
  for (var i = 0; i < str.length; i++) {
    var c = str.charCodeAt(i);
    var n = c < 0x80 ? 1 : c < 0x800 ? 2 : (c >= 0xd800 && c <= 0xdbff) ? 4 : 3;
    if (bytes + n > max) return str.slice(0, i);
    bytes += n;
    if (n === 4) i++;
  }
  return str;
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
 * The watch applies the list when the last one arrives. Text is cut to what
 * the watch keeps, so each message fits aplite's 512-byte inbox.
 */
function configMessages(cfg, platform) {
  var meds = (cfg && cfg.meds) || [];
  var max = platform === 'aplite' ? MED_MAX_APLITE : MED_MAX;
  var parts = meds.slice(0, max).map(function (med) {
    var out = pick(med, MED_SKIP);
    Object.keys(TEXT_MAX).forEach(function (k) {
      if (typeof out[k] === 'string') out[k] = clipUtf8(out[k], TEXT_MAX[k]);
    });
    return JSON.stringify(out);
  });
  parts.push(JSON.stringify(pick(cfg && cfg.settings, SETTINGS_SKIP)));
  return parts;
}

module.exports = {
  configMessages: configMessages,
  clipUtf8: clipUtf8,
  MED_MAX: MED_MAX,
  MED_MAX_APLITE: MED_MAX_APLITE,
};
