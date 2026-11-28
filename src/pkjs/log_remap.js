// Keeps the phone's dose log with its meds when the config page deletes,
// moves or adds meds. Mirrors med_list_match_saved() and dose_log_remap().

'use strict';

function sameMed(a, b) {
  if (a.medId && b.medId) return a.medId === b.medId;
  return a.name === b.name && a.taker === b.taker;
}

// For each old med, the index of the same med in the new list, or -1.
function matchMeds(oldMeds, newMeds) {
  var claimed = {};
  return oldMeds.map(function (old, i) {
    for (var k = 0; k < newMeds.length; k++) {
      // The same index first, so meds that look the same keep their order.
      var j = (i + k) % newMeds.length;
      if (!claimed[j] && sameMed(old, newMeds[j])) {
        claimed[j] = true;
        return j;
      }
    }
    return -1;
  });
}

// Returns the log with each entry moved to its med's new index. Entries of
// removed meds are dropped.
function remapLog(log, oldCfg, newCfg) {
  var map = matchMeds((oldCfg && oldCfg.meds) || [], (newCfg && newCfg.meds) || []);
  var out = [];
  log.forEach(function (entry) {
    var to = entry.medIndex < map.length ? map[entry.medIndex] : -1;
    if (to < 0) return;
    var copy = {};
    Object.keys(entry).forEach(function (k) { copy[k] = entry[k]; });
    copy.medIndex = to;
    out.push(copy);
  });
  return out;
}

module.exports = { matchMeds: matchMeds, remapLog: remapLog };
