'use strict';

var undo = require('../src/pkjs/undo');

function entry(medIndex, status, ts) {
  return { medIndex: medIndex, status: status, ts: ts };
}

describe('removeMark', function () {
  test('removes the dose\'s Taken entry and reports it', function () {
    var log = [entry(0, 'taken', 100), entry(0, 'taken', 200), entry(1, 'taken', 200)];
    var r = undo.removeMark(log, 0, 200);
    expect(r.wasTaken).toBe(true);
    expect(r.log).toEqual([entry(0, 'taken', 100), entry(1, 'taken', 200)]);
  });

  test('removes a Skipped entry without reporting a Taken', function () {
    var log = [entry(0, 'skipped', 200)];
    var r = undo.removeMark(log, 0, 200);
    expect(r.wasTaken).toBe(false);
    expect(r.log).toEqual([]);
  });

  test('keeps snoozes for the same dose', function () {
    var log = [entry(0, 'snooze', 200), entry(0, 'taken', 200)];
    var r = undo.removeMark(log, 0, 200);
    expect(r.log).toEqual([entry(0, 'snooze', 200)]);
  });

  test('does not change the input log', function () {
    var log = [entry(0, 'taken', 200)];
    undo.removeMark(log, 0, 200);
    expect(log.length).toBe(1);
  });
});

describe('lastTaken', function () {
  test('returns the latest Taken dose time, not the latest logged', function () {
    var log = [entry(0, 'taken', 300), entry(0, 'taken', 100), entry(0, 'skipped', 400)];
    expect(undo.lastTaken(log, 0)).toBe(300);
  });

  test('ignores other meds and returns 0 with no Taken', function () {
    var log = [entry(1, 'taken', 300), entry(0, 'skipped', 400)];
    expect(undo.lastTaken(log, 0)).toBe(0);
  });

  test('after undoing the latest Taken, falls back to the one before', function () {
    var log = [entry(0, 'taken', 100), entry(0, 'taken', 200)];
    var r = undo.removeMark(log, 0, 200);
    expect(undo.lastTaken(r.log, 0)).toBe(100);
  });
});
