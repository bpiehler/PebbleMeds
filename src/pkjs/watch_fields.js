// Keeps what the watch changed while the config page was open.
'use strict';

// Fields the watch sets on its own: an interval med's last Taken, and a pause.
var WATCH_FIELDS = ['lastTakenTs', 'paused'];

function byId(cfg) {
  var meds = {};
  ((cfg && cfg.meds) || []).forEach(function (med) {
    if (med.medId) meds[med.medId] = med;
  });
  return meds;
}

/**
 * Returns the page's config with each watch field the page left as it was
 * taken from the saved config, now the saved config holds for that med.
 * opened is the saved config when the page opened, saved is it now.
 */
function keepWatchChanges(opened, saved, page) {
  if (!opened || !saved || !page || !page.meds) return page;
  var was = byId(opened);
  var now = byId(saved);
  page.meds.forEach(function (med) {
    var before = was[med.medId];
    var after = now[med.medId];
    if (!before || !after) return;
    WATCH_FIELDS.forEach(function (f) {
      if (med[f] !== before[f] || after[f] === before[f]) return;
      if (after[f] === undefined) delete med[f];
      else med[f] = after[f];
    });
  });
  return page;
}

module.exports = { keepWatchChanges: keepWatchChanges };
