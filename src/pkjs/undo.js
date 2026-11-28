// Helpers for undoing a dose's Taken or Skipped mark in the phone's log.
// Mirrors dose_log_clear_mark() and dose_action_clear() in the C code.

'use strict';

// Returns the log without the dose's Taken or Skipped entries, and whether
// one of them was Taken.
function removeMark(log, medIndex, ts) {
  var wasTaken = false;
  var kept = log.filter(function (entry) {
    var hit = entry.medIndex === medIndex && entry.ts === ts &&
              (entry.status === 'taken' || entry.status === 'skipped');
    if (hit && entry.status === 'taken') wasTaken = true;
    return !hit;
  });
  return { log: kept, wasTaken: wasTaken };
}

// Latest Taken dose time for a med, or 0 when there is none.
function lastTaken(log, medIndex) {
  var last = 0;
  log.forEach(function (entry) {
    if (entry.medIndex === medIndex && entry.status === 'taken' && entry.ts > last) last = entry.ts;
  });
  return last;
}

module.exports = {
  removeMark: removeMark,
  lastTaken:  lastTaken,
};
