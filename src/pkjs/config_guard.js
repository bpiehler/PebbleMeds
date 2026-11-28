'use strict';

/**
 * True if saving cfg would wipe meds the phone does not know about. This
 * happens when the phone has no saved meds, as after a reinstall or on a new
 * phone, and the page is saved with an empty list. The watch keeps its meds.
 */
function wouldWipeWatch(saved, cfg) {
  var hadMeds = !!(saved && saved.meds && saved.meds.length);
  var hasMeds = !!(cfg && cfg.meds && cfg.meds.length);
  return !hadMeds && !hasMeds;
}

module.exports = { wouldWipeWatch: wouldWipeWatch };
